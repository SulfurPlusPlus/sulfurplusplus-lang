#include "gc.hpp"
#include "value.hpp"
#include "environment.hpp"
#include <algorithm>
#include <iostream>

namespace sulfur {

GC::GC() {
}

GC::~GC() {
    collect();
}

void GC::track(std::shared_ptr<GCObject> obj) {
    if (!obj) return;
    
    size_t size = sizeof(*obj);
    bytes_allocated_ += size;
    
    if (obj->generation() == 0) {
        young_objects_.insert(obj);
    } else {
        old_objects_.insert(obj);
    }
    
    maybeCollect();
}

void GC::maybeCollect() {
    if (bytes_allocated_ > allocation_threshold_) {
        minorCollect();
    }
}

void GC::minorCollect() {
    collect(0);
    collections_since_last_major_++;
    
    if (collections_since_last_major_ >= major_collection_interval_) {
        majorCollect();
        collections_since_last_major_ = 0;
    }
}

void GC::majorCollect() {
    collect(-1);
}

void GC::collect(int generation) {
    markPhase(generation);
    sweepPhase(generation);
    
    if (generation <= 0) {
        promoteSurvivors();
    }
}

void GC::markPhase(int generation) {
    std::unordered_set<sulfur::GCObject*> visited;
    
    if (root_tracer_) {
        root_tracer_(visited);
    } else {
        traceRoots(visited);
    }
    
    if (generation <= 0) {
        for (auto& obj : young_objects_) {
            if (obj && !obj->isMarked()) {
                obj->mark();
                obj->trace(visited);
            }
        }
    }
    
    if (generation < 0 || generation >= 1) {
        for (auto& obj : old_objects_) {
            if (obj && !obj->isMarked()) {
                obj->mark();
                obj->trace(visited);
            }
        }
    }
}

void GC::sweepPhase(int generation) {
    if (generation <= 0) {
        auto it = young_objects_.begin();
        while (it != young_objects_.end()) {
            if (!(*it)->isMarked()) {
                bytes_allocated_ -= sizeof(**it);
                it = young_objects_.erase(it);
            } else {
                (*it)->setMarked(false);
                ++it;
            }
        }
    }
    
    if (generation < 0 || generation >= 1) {
        auto it = old_objects_.begin();
        while (it != old_objects_.end()) {
            if (!(*it)->isMarked()) {
                bytes_allocated_ -= sizeof(**it);
                it = old_objects_.erase(it);
            } else {
                (*it)->setMarked(false);
                ++it;
            }
        }
    }
}

void GC::promoteSurvivors() {
    auto it = young_objects_.begin();
    while (it != young_objects_.end()) {
        auto obj = *it;
        if (obj->survivalCount() >= promotion_threshold_) {
            obj->setGeneration(1);
            obj->resetSurvival();
            old_objects_.insert(obj);
            it = young_objects_.erase(it);
        } else {
            obj->incrementSurvival();
            ++it;
        }
    }
}

void GC::traceRoots(std::unordered_set<sulfur::GCObject*>& visited) {
}

void GC::traceValue(const void* value, std::unordered_set<sulfur::GCObject*>& visited) {
    const ValuePtr* val = static_cast<const ValuePtr*>(value);
    if (val) {
        traceValueImpl(*val, visited);
    }
}

} // namespace sulfur