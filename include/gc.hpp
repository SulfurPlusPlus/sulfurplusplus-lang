#pragma once
#include <memory>
#include <vector>
#include <unordered_set>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace sulfur {

class GCObject {
public:
    virtual ~GCObject() = default;
    virtual void mark() = 0;
    virtual void trace(std::unordered_set<GCObject*>& visited) = 0;
    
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
    
    size_t youngCount() const { return young_objects_.size(); }
    size_t oldCount() const { return old_objects_.size(); }
    size_t totalTracked() const { return young_objects_.size() + old_objects_.size(); }
    size_t bytesAllocated() const { return bytes_allocated_; }
    
    void setAllocationThreshold(size_t threshold) { allocation_threshold_ = threshold; }
    void setPromotionThreshold(int count) { promotion_threshold_ = count; }
    
    using RootTracer = std::function<void(std::unordered_set<GCObject*>&)>;
    void setRootTracer(RootTracer tracer) { root_tracer_ = std::move(tracer); }
    void clearRootTracer() { root_tracer_ = nullptr; }
    
private:
    GC();
    ~GC();
    
    void markPhase(int generation);
    void sweepPhase(int generation);
    void promoteSurvivors();
    
    void traceRoots(std::unordered_set<GCObject*>& visited);
    void traceValue(const void* value, std::unordered_set<GCObject*>& visited);
    
    std::unordered_set<std::shared_ptr<GCObject>> young_objects_;
    std::unordered_set<std::shared_ptr<GCObject>> old_objects_;
    
    size_t bytes_allocated_ = 0;
    size_t allocation_threshold_ = 1024 * 1024;
    int promotion_threshold_ = 2;
    
    int collections_since_last_major_ = 0;
    int major_collection_interval_ = 10;
    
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