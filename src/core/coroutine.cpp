#include "coroutine.hpp"
#include "interpreter.hpp"
#include "error.hpp"
#include <cstring>
#include <iostream>
#include <atomic>

std::atomic<int> Coroutine::next_debug_id{0};

// ---- Scheduler statics ----
Coroutine* Scheduler::current_ = nullptr;
std::vector<Coroutine*> Scheduler::runnable_;
std::mutex Scheduler::mtx_;

// Scheduler's own context (the stack we return to when a coroutine suspends).
static ucontext_t g_scheduler_ctx;
static bool g_scheduler_ctx_inited = false;

static void ensureSchedulerContext() {
    if (g_scheduler_ctx_inited) return;
    getcontext(&g_scheduler_ctx);
    g_scheduler_ctx_inited = true;
}

// Trampoline: ucontext requires a plain C-style entry. It runs the coroutine
// body, then marks the coroutine done and returns to the scheduler.
static void coroutineTrampoline(uint32_t hi, uint32_t lo) {
    Coroutine* co = Scheduler::current();
    if (!co) return;
    auto result = std::make_shared<Value>();
    try {
        if (co->entry) co->entry();
    } catch (ReturnSignal& ret) {
        result = std::make_shared<Value>(ret.value);
    } catch (SulfurError& err) {
        co->fail(err.what());
        co->state = Coroutine::State::Done;
        swapcontext(&co->ctx, &g_scheduler_ctx);
        return;
    } catch (std::exception& ex) {
        co->fail(ex.what());
        co->state = Coroutine::State::Done;
        swapcontext(&co->ctx, &g_scheduler_ctx);
        return;
    } catch (...) {
        co->fail("unknown exception");
        co->state = Coroutine::State::Done;
        swapcontext(&co->ctx, &g_scheduler_ctx);
        return;
    }
    co->finish(result);
    co->state = Coroutine::State::Done;
    if (co->future) {
        co->future->state = Future::State::Resolved;
    }
    swapcontext(&co->ctx, &g_scheduler_ctx);
}

Coroutine* Scheduler::current() { return current_; }

void Scheduler::spawn(Interpreter* interp, std::function<void()> body, FuturePtr future,
                      std::shared_ptr<struct Environment> initialEnv) {
    ensureSchedulerContext();
    auto co = new Coroutine();
    co->interp = interp;
    co->entry = std::move(body);
    co->future = future;
    future->producer = co;
    if (initialEnv) co->savedEnv = initialEnv;
    co->stack.resize(256 * 1024);

    getcontext(&co->ctx);
    co->ctx.uc_stack.ss_sp = co->stack.data();
    co->ctx.uc_stack.ss_size = co->stack.size();
    co->ctx.uc_link = &g_scheduler_ctx;
    uintptr_t p = reinterpret_cast<uintptr_t>(co);
    makecontext(&co->ctx, reinterpret_cast<void (*)()>(coroutineTrampoline),
                2, static_cast<uint32_t>(p >> 32),
                static_cast<uint32_t>(p & 0xffffffff));

    co->state = Coroutine::State::Ready;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        runnable_.push_back(co);
    }
}

void Coroutine::suspend() {
    if (interp) interp->saveContext(*this);
    state = State::Suspended;
    swapcontext(&ctx, &g_scheduler_ctx);
    if (interp && savedEnv) interp->loadContext(*this);
    state = State::Running;
}

void Coroutine::resume() {
    state = State::Running;
    Coroutine* prev = Scheduler::currentRef();
    Scheduler::currentRef() = this;
    if (prev) prev->interp->saveContext(*prev);
    if (interp && savedEnv) interp->loadContext(*this);
    swapcontext(&g_scheduler_ctx, &ctx);
    Scheduler::currentRef() = prev;
}

void Scheduler::yieldToScheduler() {
    Coroutine* co = Scheduler::currentRef();
    if (co) co->suspend();
}

void Scheduler::notify(FuturePtr f) {
    if (f && f->waiter) {
        std::lock_guard<std::mutex> lk(Scheduler::mutexRef());
        Scheduler::runnableRef().push_back(f->waiter);
        f->waiter = nullptr;
    }
}

void Coroutine::finish(std::shared_ptr<Value> value) {
    if (future) {
        future->state = Future::State::Resolved;
        future->result = value;
        Scheduler::notify(future);
    }
}

void Coroutine::fail(const std::string& msg) {
    error = msg;
    if (future) {
        future->state = Future::State::Rejected;
        future->error = msg;
        Scheduler::notify(future);
    }
}

void Scheduler::runAll() {
    for (;;) {
        Coroutine* co = nullptr;
        {
            std::lock_guard<std::mutex> lk(Scheduler::mutexRef());
            if (Scheduler::runnableRef().empty()) break;
            co = Scheduler::runnableRef().back();
            Scheduler::runnableRef().pop_back();
        }
        co->resume();
        if (co->state == Coroutine::State::Done) {
            delete co;
        }
    }
}