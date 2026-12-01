#pragma once
#include <memory>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace sulfur {

class GCObject {
public:
    virtual ~GCObject() = default;
    virtual void mark() = 0;
    virtual void trace(std::unordered_set<GCObject*>& visited) = 0;

    // Size, in bytes, of the storage this object occupies for GC-accounting
    // purposes.  Derived types may override it to report their real payload.
    // The collector reads this once, when the object is first tracked, and
    // releases exactly that recorded amount (see GC::accounted_bytes_), so
    // bytesAllocated() can never drift between the add and the remove path even
    // if this value changes over the object's lifetime.  The default is the
    // static size of GCObject (value.hpp subclasses do not override it in the
    // current tree).
    virtual std::size_t gcObjectBytes() const noexcept { return sizeof(GCObject); }

    bool isMarked() const { return marked_; }
    void setMarked(bool m) { marked_ = m; }
    int generation() const { return generation_; }
    void setGeneration(int g) { generation_ = g; }
    int survivalCount() const { return survival_count_; }
    void incrementSurvival() { survival_count_++; }
    void resetSurvival() { survival_count_ = 0; }

protected:
    bool marked_ = false;
    int generation_ = 0;
    int survival_count_ = 0;
};

class GC {
public:
    static GC& instance() {
        static GC gc;
        return gc;
    }

    void track(std::shared_ptr<GCObject> obj);
    void collect(int generation = -1);
    void minorCollect();
    void majorCollect();

    void maybeCollect();

    std::size_t youngCount() const { return young_objects_.size(); }
    std::size_t oldCount() const { return old_objects_.size(); }
    std::size_t totalTracked() const { return young_objects_.size() + old_objects_.size(); }
    std::size_t bytesAllocated() const { return bytes_allocated_; }

    void setAllocationThreshold(std::size_t threshold) { allocation_threshold_ = threshold; }
    void setPromotionThreshold(int count) { promotion_threshold_ = count; }

    using RootTracer = std::function<void(std::unordered_set<GCObject*>&)>;
    void setRootTracer(RootTracer tracer) { root_tracer_ = std::move(tracer); }
    void clearRootTracer() { root_tracer_ = nullptr; }

private:
    GC();
    ~GC();

    // Insert into the correct generation set and account bytes.  Does NOT call
    // maybeCollect(), so it is safe to call while a collection is in progress
    // (e.g. from drainPending()).  Bytes are only added when the insert
    // actually adds a new entry, so tracking the same object twice cannot
    // inflate the counter (which would later underflow on release).
    void trackObject(const std::shared_ptr<GCObject>& obj) noexcept;

    // Release the bytes recorded for a tracked object and forget the record.
    void releaseTracked(const std::shared_ptr<GCObject>& obj) noexcept;

    void markPhase(int generation);
    void sweepPhase(int generation);
    void promoteSurvivors();

    void clearAllMarks();
    void drainPending();

    void traceRoots(std::unordered_set<GCObject*>& visited);
    void traceValue(const void* value, std::unordered_set<GCObject*>& visited);

    std::unordered_set<std::shared_ptr<GCObject>> young_objects_;
    std::unordered_set<std::shared_ptr<GCObject>> old_objects_;

    // Bytes recorded for each currently tracked object, captured at track time.
    // Keyed by raw pointer; an entry exists exactly while the object is in one
    // of the tracking sets (which are themselves an owner, so the address
    // cannot be recycled while an entry is live).
    std::unordered_map<GCObject*, std::size_t> accounted_bytes_;

    std::size_t bytes_allocated_ = 0;
    std::size_t allocation_threshold_ = 1024 * 1024;
    int promotion_threshold_ = 2;

    int collections_since_last_major_ = 0;
    int major_collection_interval_ = 10;

    // Re-entrancy guard.  True for the whole duration of collect(), including
    // mark, sweep and promotion.  While it is set, track() must not mutate the
    // tracking sets (an erase/insert during iteration would invalidate the
    // live iterators) and must not recurse into maybeCollect(); it appends to
    // pending_ instead and the collector drains that queue once it is done.
    bool collecting_ = false;
    std::vector<std::shared_ptr<GCObject>> pending_;

    RootTracer root_tracer_;
};

template<typename T>
std::shared_ptr<T> gc_make() {
    auto obj = std::make_shared<T>();
    GC::instance().track(obj);
    return obj;
}

template<typename T, typename... Args>
std::shared_ptr<T> gc_make(Args&&... args) {
    auto obj = std::make_shared<T>(std::forward<Args>(args)...);
    GC::instance().track(obj);
    return obj;
}

} // namespace sulfur
