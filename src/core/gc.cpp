#include "gc.hpp"
#include "value.hpp"
#include "environment.hpp"
#include <algorithm>
#include <limits>
#include <iostream>

namespace sulfur {

GC::GC() {
}

GC::~GC() {
    // Best-effort final collection.  At static-destruction time the interpreter
    // has usually already cleared its root tracer, so this behaves as "no roots
    // -> everything unreachable -> release what we hold".  Objects that are
    // still owned by a live shared_ptr elsewhere simply survive (refcount
    // model), and reference cycles are NOT broken here (see sweepPhase()).
    collect();
}

// ---------------------------------------------------------------------------
// Accounting / tracking
// ---------------------------------------------------------------------------

void GC::trackObject(const std::shared_ptr<GCObject>& obj) noexcept {
    if (!obj) return;
    bool inserted;
    if (obj->generation() == 0) {
        inserted = young_objects_.insert(obj).second;
    } else {
        inserted = old_objects_.insert(obj).second;
    }
    // Only count bytes for a genuinely new tracking entry.  If the object was
    // already tracked, adding bytes again would later underflow the counter
    // when the single surviving entry is released.  The byte count is captured
    // HERE, once, and released verbatim, so add/remove can never drift.
    if (inserted) {
        const std::size_t size = obj->gcObjectBytes();
        bytes_allocated_ += size;
        accounted_bytes_[obj.get()] = size;
    }
}

void GC::releaseTracked(const std::shared_ptr<GCObject>& obj) noexcept {
    if (!obj) return;
    auto it = accounted_bytes_.find(obj.get());
    if (it != accounted_bytes_.end()) {
        const std::size_t size = it->second;
        // Underflow guard: never let the counter wrap.
        bytes_allocated_ = (bytes_allocated_ >= size) ? bytes_allocated_ - size : 0;
        accounted_bytes_.erase(it);
    }
}

void GC::track(std::shared_ptr<GCObject> obj) {
    if (!obj) return;

    // (6) Re-entrancy: a collection is running (possibly invoked from a root
    // tracer, or from maybeCollect() below).  Do not mutate the sets we are
    // iterating and do not recurse into maybeCollect(); hand the object to the
    // collector, which drains it after the current cycle completes.  The object
    // is therefore never observed half-inserted.
    if (collecting_) {
        pending_.push_back(std::move(obj));
        return;
    }

    // Fully track (bytes + set insertion) before considering collection, so a
    // collection triggered from here can never observe a half-inserted object.
    trackObject(obj);
    maybeCollect();
}

void GC::maybeCollect() {
    if (collecting_) return;
    if (bytes_allocated_ > allocation_threshold_) {
        minorCollect();
        // (4) Grow the threshold after an automatic collection.  Without this,
        // an allocation pattern that keeps the live set above the threshold
        // would trigger a collection on every single track() call.  Overflow
        // safe: clamp to SIZE_MAX when doubling would wrap.
        std::size_t grown;
        if (bytes_allocated_ > std::numeric_limits<std::size_t>::max() / 2) {
            grown = std::numeric_limits<std::size_t>::max();
        } else {
            grown = bytes_allocated_ * 2;
        }
        allocation_threshold_ = std::max(grown, allocation_threshold_);
    }
}

// ---------------------------------------------------------------------------
// Collection driver
// ---------------------------------------------------------------------------

// Generation contract:
//   collect(0)      -> young only        ("minor")
//   collect(<0)     -> young + old       ("major")
//   collect(>=1)    -> old only
void GC::collect(int generation) {
    collecting_ = true;

    // (7) Start every cycle from a clean mark state so a mark leaked by a
    // previous cycle can never hide an object from this one.
    clearAllMarks();

    markPhase(generation);
    sweepPhase(generation);
    if (generation <= 0) {
        // Promotion only makes sense when the young generation was swept.
        promoteSurvivors();
    }

    // Leave all marks clean on every exit path as well.
    clearAllMarks();

    collecting_ = false;
    drainPending();
}

void GC::minorCollect() {
    // A major collection also sweeps the young generation and promotes its
    // survivors, so on the major interval run a single major cycle instead of
    // a minor immediately followed by a major: that would increment the
    // survival counter twice for the same young object within one call to
    // minorCollect() (defect 3: no double counting inside one collection).
    collections_since_last_major_++;
    if (collections_since_last_major_ >= major_collection_interval_) {
        majorCollect();
        collections_since_last_major_ = 0;
    } else {
        collect(0);
    }
}

void GC::majorCollect() {
    collections_since_last_major_ = 0;
    collect(-1);
}

// ---------------------------------------------------------------------------
// Mark
// ---------------------------------------------------------------------------

void GC::markPhase(int /*generation*/) {
    // Marking is global: reachability can cross generations (young -> old ->
    // young), so a minor collection must still walk through old objects to find
    // young ones they keep alive.  The generation argument only affects which
    // sets are swept, never which objects are considered reachable.
    std::unordered_set<sulfur::GCObject*> visited;

    // (1) Roots come ONLY from the tracer installed by the interpreter.  If no
    // tracer is installed there are no roots, so nothing is reachable and a
    // collection frees everything it holds.  We never treat tracked objects
    // themselves as implicit roots.
    if (root_tracer_) {
        root_tracer_(visited);
    } else {
        traceRoots(visited);
    }

    // (2) Bounded fixpoint over newly marked objects.  `visited` is the set of
    // objects the collector has already expanded (traced).  An object is
    // reachable if it is marked OR already expanded; if it is reachable but not
    // yet expanded we mark it and trace its children.  Iterating to a fixpoint
    // guarantees the whole reachable graph is walked even when a trace()
    // implementation only marks a child without recursing into it.  The bound
    // (number of tracked objects + 1) makes the loop provably terminating even
    // if a trace() implementation misbehaves.
    const std::size_t bound = young_objects_.size() + old_objects_.size() + 1;
    std::size_t iter = 0;
    bool progress = true;
    while (progress && iter++ < bound) {
        progress = false;
        for (auto& obj : young_objects_) {
            if (!obj) continue;
            GCObject* p = obj.get();
            if (p->isMarked() || visited.count(p)) {
                p->setMarked(true);
                if (!visited.count(p)) {
                    p->trace(visited);   // inserts p into visited, marks children
                    progress = true;
                }
            }
        }
        for (auto& obj : old_objects_) {
            if (!obj) continue;
            GCObject* p = obj.get();
            if (p->isMarked() || visited.count(p)) {
                p->setMarked(true);
                if (!visited.count(p)) {
                    p->trace(visited);
                    progress = true;
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Sweep
// ---------------------------------------------------------------------------

void GC::sweepPhase(int generation) {
    const bool youngSweep = (generation <= 0);
    const bool oldSweep   = (generation != 0);

    // Ownership note (5): the tracking sets hold a shared_ptr.  Erasing an entry
    // releases exactly one owner; if that was the last owner the object is
    // destroyed here.  If the object is still referenced by a live shared_ptr
    // elsewhere (an interpreter stack frame, a C++ local, or another object's
    // field) it survives and simply stops being tracked.  A refcount collector
    // CANNOT reclaim a reference cycle made of shared_ptr edges: dropping the
    // tracking entries of an unreachable cycle does not free its memory,
    // because the objects keep each other alive.  That is the documented limit
    // of this design (docs/MEMORY_SAFETY_SPEC.md §306).
    if (youngSweep) {
        auto it = young_objects_.begin();
        while (it != young_objects_.end()) {
            const auto& sp = *it;
            if (!sp || !sp->isMarked()) {
                releaseTracked(sp);
                it = young_objects_.erase(it);
            } else {
                // (3) This object was actually reachable and kept: it has
                // survived exactly one collection.  Count it here (once), not
                // in promoteSurvivors(), so newly-allocated / never-swept
                // objects are never counted.
                sp->setMarked(false);
                sp->incrementSurvival();
                ++it;
            }
        }
    }

    if (oldSweep) {
        auto it = old_objects_.begin();
        while (it != old_objects_.end()) {
            const auto& sp = *it;
            if (!sp || !sp->isMarked()) {
                releaseTracked(sp);
                it = old_objects_.erase(it);
            } else {
                sp->setMarked(false);
                ++it;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Promotion
// ---------------------------------------------------------------------------

void GC::promoteSurvivors() {
    // Collect first so we never mutate young_objects_ while iterating it.
    std::vector<std::shared_ptr<GCObject>> toPromote;
    for (const auto& obj : young_objects_) {
        if (obj && obj->survivalCount() >= promotion_threshold_) {
            toPromote.push_back(obj);
        }
    }
    for (auto& obj : toPromote) {
        obj->setGeneration(1);
        obj->resetSurvival();
        young_objects_.erase(obj);
        old_objects_.insert(obj);   // already tracked: no byte-accounting change
    }
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void GC::clearAllMarks() {
    for (auto& obj : young_objects_) if (obj) obj->setMarked(false);
    for (auto& obj : old_objects_)   if (obj) obj->setMarked(false);
}

void GC::drainPending() {
    if (pending_.empty()) return;
    std::vector<std::shared_ptr<GCObject>> pending;
    pending.swap(pending_);
    for (auto& obj : pending) {
        trackObject(obj);   // no maybeCollect(): may not recurse from here
    }
}

void GC::traceRoots(std::unordered_set<sulfur::GCObject*>& /*visited*/) {
    // Fallback used only when no tracer is installed (e.g. the interpreter has
    // been destroyed).  With no roots, nothing is reachable and collect() frees
    // everything the collector still holds.  The real root set is supplied by
    // Interpreter::traceRoots (src/core/interpreter.cpp) via setRootTracer().
}

void GC::traceValue(const void* value, std::unordered_set<sulfur::GCObject*>& visited) {
    const ValuePtr* val = static_cast<const ValuePtr*>(value);
    if (val) {
        traceValueImpl(*val, visited);
    }
}

} // namespace sulfur
