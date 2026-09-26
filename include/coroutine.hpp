#pragma once
// Stackful coroutine runtime for Sulfur++ (cooperative, single-thread).
// Uses POSIX ucontext for stack switching. No JS-style promises/callbacks.
// A coroutine runs on its own stack; `await` suspends it and the scheduler
// resumes another runnable coroutine. Designed to be parallelized later via
// a worker pool without changing the suspend/resume contract.

#include <ucontext.h>
#include <memory>
#include <vector>
#include <functional>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <string>
#include <iostream>

// Forward declaration to avoid circular includes.
class Interpreter;

// A Future is the result of an async computation. It is NOT a JS promise:
// it has no .then() and no callbacks. A coroutine `await`s it, which suspends
// the coroutine until the future is resolved.
struct Future {
    enum class State { Pending, Resolved, Rejected };
    State state = State::Pending;
    // The coroutine that is suspended waiting for this future, if any.
    struct Coroutine* waiter = nullptr;
    // The producing coroutine (the async fn computing this future).
    struct Coroutine* producer = nullptr;
    // Result value (valid when Resolved) or error message (when Rejected).
    std::shared_ptr<struct Value> result;
    std::string error;

    bool ready() const { return state != State::Pending; }
};
using FuturePtr = std::shared_ptr<Future>;

struct Coroutine {
    enum class State { Ready, Running, Suspended, Done };

    State state = State::Ready;
    ucontext_t ctx;
    std::vector<char> stack;          // coroutine's own C++ stack
    std::function<void()> entry;       // top-level coroutine body
    FuturePtr future;                  // the future this coroutine produces
    Interpreter* interp = nullptr;     // owning interpreter
    std::string error;

    // Per-coroutine execution context (snapshot of interpreter state so that
    // multiple coroutines can interleave without clobbering each other's
    // currentEnv_ / defer / file stacks). Swapped on suspend/resume.
    std::shared_ptr<struct Environment> savedEnv;
    std::vector<std::vector<struct Stmt*>> savedDefer;
    std::vector<std::string> savedFiles;

    // Unique ID for debugging
    int debug_id = 0;
    static std::atomic<int> next_debug_id;

    ~Coroutine() {
        // std::cerr << "[coro] destructor " << this << " id=" << debug_id << " stack_ptr=" << static_cast<void*>(stack.empty() ? nullptr : stack.data()) << "\n";
    }

    // Suspends the currently-running coroutine and yields to the scheduler.
    // The coroutine will be resumed when its awaited future becomes ready.
    void suspend();

    // Resumes a suspended/ready coroutine on the current (scheduler) stack.
    // Switches into the coroutine's stack; returns when it suspends or done.
    void resume();

    // Marks the coroutine finished and resolves/rejects its future.
    void finish(std::shared_ptr<struct Value> value);
    void fail(const std::string& msg);
};

// Cooperative scheduler: owns the runnable queue and drives coroutines until
// all spawned work completes. Single-threaded for now; the suspend/resume
// contract is identical when migrated to a worker pool.
class Scheduler {
public:
    // Spawns a new coroutine that will run `body` and produce `future`.
    // The `initialEnv` is used to initialize the coroutine's savedEnv so that
    // the first loadContext() restores the correct environment.
    static void spawn(Interpreter* interp, std::function<void()> body, FuturePtr future,
                      std::shared_ptr<struct Environment> initialEnv = nullptr);

    // Runs the scheduler loop until all coroutines have completed.
    static void runAll();

    // Called by a coroutine when it `await`s a not-yet-ready future:
    // records the waiter and returns control to the scheduler.
    static void yieldToScheduler();

    // Wakes the coroutine waiting on `f` (called when f becomes ready).
    static void notify(FuturePtr f);

    // Returns the coroutine currently executing on this thread.
    static Coroutine* current();

    // Internal access for Coroutine implementation
    static Coroutine*& currentRef() { return current_; }
    static std::vector<Coroutine*>& runnableRef() { return runnable_; }
    static std::mutex& mutexRef() { return mtx_; }

private:
    static Coroutine* current_;
    static std::vector<Coroutine*> runnable_;
    static std::mutex mtx_;
};
