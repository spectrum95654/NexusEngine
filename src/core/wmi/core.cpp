#include "internal.hpp"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <deque>
#include <sstream>
#include <thread>

namespace nexus::wmi {
namespace detail {
// Win32 event completion, so waiting needs no extra synchronization object.
struct Job {
    enum State { Queued, Running, Abandoned };

    std::function<void()> work;
    std::atomic<int> state{Queued};
    std::exception_ptr error;
    HANDLE started = nullptr, done = nullptr;

    explicit Job(std::function<void()> w) : work(std::move(w)) {
        started = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!started || !done) {
            close();
            throw std::runtime_error("WMI job event");
        }
    }

    ~Job() {
        close();
    }

    Job(const Job &) = delete;

    void close() noexcept {
        if (started)
            CloseHandle(started);
        if (done)
            CloseHandle(done);
    }

    // Completes the job exactly once on a worker thread.
    void execute(std::exception_ptr failure) noexcept {
        int expected = Queued;
        if (state.compare_exchange_strong(expected, Running)) {
            SetEvent(started);
            try {
                if (failure)
                    std::rethrow_exception(failure);
                work();
            } catch (...) {
                error = std::current_exception();
                ++counters().failures;
            }
        }
        work = nullptr; // release captures on the owning apartment
        SetEvent(done);
    }
};

namespace {
constexpr unsigned lane_count = 5, queue_count = 2;
constexpr unsigned events_slot = lane_count, task_slot = lane_count + 1,
                   slot_count = task_slot + queue_count;
constexpr DWORD idle_ms = 30000, queue_wait_ms = 15000;

struct Worker {
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<std::shared_ptr<Job>> jobs;
    std::thread thread;
    bool running = false, signaled = false;
};

struct Core {
    Worker workers[slot_count];
    std::atomic<bool> stopping{false};
    Counters counters;
};

// Intentionally never destroyed: Subscriptions held by static objects may be
// released after main(). Threads are joined explicitly by shutdown().
Core &core() {
    static Core *instance = new Core;
    return *instance;
}

thread_local Session *t_session = nullptr;

void worker_main(unsigned slot) noexcept {
    auto &w = core().workers[slot];
    std::optional<ComApartment> apartment;
    std::exception_ptr failure;
    try {
        apartment.emplace();
    } catch (...) {
        failure = std::current_exception();
    }
    Session session; // destroyed before the apartment
    t_session = &session;
    DWORD maintenance = INFINITE;
    for (;;) {
        std::shared_ptr<Job> job;
        {
            std::unique_lock<std::mutex> lock(w.mutex);
            auto pending = [&] { return !w.jobs.empty() || w.signaled || core().stopping.load(); };
            if (!pending()) {
                if (!session.events.empty()) {
                    if (maintenance == INFINITE)
                        w.ready.wait(lock, pending);
                    else
                        w.ready.wait_for(lock, std::chrono::milliseconds(maintenance), pending);
                } else if (!w.ready.wait_for(lock, std::chrono::milliseconds(idle_ms), pending)) {
                    w.running = false; // idle: release connections and the thread
                    break;
                }
            }
            w.signaled = false;
            if (!w.jobs.empty()) {
                job = std::move(w.jobs.front());
                w.jobs.pop_front();
            } else if (core().stopping) {
                w.running = false;
                break;
            }
        }
        if (job)
            job->execute(failure);
        if (slot == events_slot)
            maintenance = session.maintain();
    }
    t_session = nullptr;
}

std::shared_ptr<Job> submit(unsigned slot, std::function<void()> work) {
    auto job = std::make_shared<Job>(std::move(work));
    auto &w = core().workers[slot];
    std::lock_guard<std::mutex> lock(w.mutex);
    if (core().stopping)
        throw std::runtime_error("WMI Core is shut down");
    w.jobs.push_back(job);
    if (!w.running) {
        try {
            if (w.thread.joinable())
                w.thread.join(); // the old thread no longer takes this mutex
            w.thread = std::thread(worker_main, slot);
            w.running = true;
        } catch (...) {
            w.jobs.pop_back();
            throw;
        }
    }
    w.ready.notify_one();
    return job;
}

// A job that has not started in time is abandoned, so a stale write can never
// run after its caller released OperationLock. A started job is always awaited.
void dispatch(unsigned slot, const std::function<void()> &work) {
    auto job = submit(slot, work);
    if (WaitForSingleObject(job->started, queue_wait_ms) != WAIT_OBJECT_0) {
        int expected = Job::Queued;
        if (job->state.compare_exchange_strong(expected, Job::Abandoned)) {
            ++core().counters.queue_timeouts;
            throw Error("WMI lane busy: queue timeout", WBEM_E_TIMED_OUT);
        }
    }
    WaitForSingleObject(job->done, INFINITE);
    if (job->error)
        std::rethrow_exception(job->error);
}
}

Counters &counters() noexcept {
    return core().counters;
}

void log(const char *message) noexcept {
    OutputDebugStringA("NexusEngine WMI: ");
    OutputDebugStringA(message);
    OutputDebugStringA("\n");
}

void check(HRESULT hr, const char *operation) {
    if (FAILED(hr)) {
        std::ostringstream s;
        s << operation << ": HRESULT 0x" << std::hex << static_cast<unsigned long>(hr);
        log(s.str().c_str());
        throw Error(s.str(), hr);
    }
}

void execute(Lane lane, const std::function<void()> &work) {
    if (t_session)
        work();
    else
        dispatch(static_cast<unsigned>(lane), work);
}

Session &current_session() {
    if (!t_session)
        throw std::logic_error("Not a WMI Core thread");
    return *t_session;
}

void wake_events() noexcept {
    auto &w = core().workers[events_slot];
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        w.signaled = true;
    }
    w.ready.notify_one();
}
}

ComApartment::ComApartment() {
    detail::check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx");
    // Process-wide: the first caller decides; RPC_E_TOO_LATE is expected.
    const auto r = CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT,
                                        RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
    if (FAILED(r) && r != RPC_E_TOO_LATE) {
        CoUninitialize();
        detail::check(r, "CoInitializeSecurity");
    }
}

ComApartment::~ComApartment() {
    CoUninitialize();
}

bool LessNoCase::operator()(const std::wstring &a, const std::wstring &b) const noexcept {
    return _wcsicmp(a.c_str(), b.c_str()) < 0;
}

const Value *Object::find(const wchar_t *name) const {
    const auto it = properties.find(name);
    return it == properties.end() ? nullptr : &it->second;
}

std::wstring Object::text(const wchar_t *name) const {
    const auto *v = find(name);
    if (const auto *s = v ? std::get_if<std::wstring>(v) : nullptr)
        return *s;
    throw std::runtime_error("Expected WMI string");
}

uint64_t Object::number(const wchar_t *name) const {
    const auto *v = find(name);
    if (!v)
        throw std::runtime_error("WMI numeric property missing");
    if (const auto *n = std::get_if<uint64_t>(v))
        return *n;
    if (const auto *s = std::get_if<std::wstring>(v)) {
        if (!s->empty() && s->find_first_not_of(L"0123456789") == std::wstring::npos)
            return std::stoull(*s);
    }
    throw std::runtime_error("Unexpected WMI number");
}

const std::vector<uint8_t> *Object::bytes(const wchar_t *name) const {
    const auto *v = find(name);
    return v ? std::get_if<std::vector<uint8_t>>(v) : nullptr;
}

const Object *Object::object(const wchar_t *name) const {
    const auto *v = find(name);
    const auto *p = v ? std::get_if<std::shared_ptr<const Object>>(v) : nullptr;
    return p ? p->get() : nullptr;
}

bool Task::done() const noexcept {
    return !job_ || WaitForSingleObject(job_->done, 0) == WAIT_OBJECT_0;
}

void Task::join() noexcept {
    if (job_) {
        WaitForSingleObject(job_->done, INFINITE);
        job_.reset();
    }
}

Task post(TaskQueue queue, std::function<void()> work) {
    return Task(detail::submit(detail::task_slot + static_cast<unsigned>(queue), std::move(work)));
}

std::vector<Object> query(Lane lane, Namespace ns, const std::wstring &wql) {
    return run(lane, [&] { return detail::current_session().query(ns, wql); });
}

std::wstring instance_path(Lane lane, Namespace ns, const wchar_t *cls, const wchar_t *instance) {
    return run(lane, [&] { return detail::current_session().instance_path(ns, cls, instance); });
}

std::vector<Parameter> input_parameters(Lane lane, Namespace ns, const wchar_t *cls, const wchar_t *method) {
    return run(lane, [&] { return detail::current_session().input_parameters(ns, cls, method); });
}

std::optional<Object> invoke(Lane lane, Namespace ns, const wchar_t *cls, const std::wstring &path,
                             const wchar_t *method, const std::vector<Argument> &arguments, Access access) {
    return run(lane, [&] {
        return detail::current_session().invoke(ns, cls, path, method, arguments, access);
    });
}

void invalidate(Lane lane, Namespace ns, const wchar_t *cls) {
    run(lane, [&] { detail::current_session().invalidate(ns, cls); });
}

void reset(Lane lane) {
    run(lane, [] { detail::current_session().reset(); });
}

Subscription subscribe(Namespace ns, const std::wstring &wql, std::function<void(const Object &)> handler) {
    auto channel = std::make_shared<detail::Channel>();
    channel->handler = std::move(handler);
    detail::dispatch(detail::events_slot, [&] {
        detail::Event event;
        event.channel = channel;
        event.ns = ns;
        event.wql = wql;
        detail::current_session().subscribe(event);
    });
    return Subscription(std::move(channel));
}

Subscription &Subscription::operator=(Subscription &&other) noexcept {
    if (this != &other) {
        reset();
        channel_ = std::move(other.channel_);
    }
    return *this;
}

Subscription::~Subscription() {
    reset();
}

void Subscription::reset() noexcept {
    if (!channel_)
        return;
    {
        std::lock_guard<std::mutex> lock(channel_->gate);
        channel_->active = false;
        channel_->handler = nullptr;
    }
    // Callbacks are already blocked; provider cancellation need not be awaited.
    try {
        auto channel = std::move(channel_);
        detail::submit(detail::events_slot,
                       [channel] { detail::current_session().unsubscribe(channel); });
    } catch (...) {}
    channel_.reset();
}

Metrics metrics() noexcept {
    const auto &c = detail::counters();
    return {c.queries,       c.invocations, c.failures,      c.queue_timeouts,
            c.reconnects,    c.connections, c.subscriptions, c.resubscriptions};
}

void shutdown() noexcept {
    auto &core = detail::core();
    core.stopping = true;
    // Consumer task queues first, then events and lanes.
    for (unsigned i = detail::slot_count; i-- > 0;) {
        auto &w = core.workers[i];
        std::thread thread;
        {
            std::lock_guard<std::mutex> lock(w.mutex);
            thread = std::move(w.thread);
        }
        w.ready.notify_all();
        if (thread.joinable() && thread.get_id() != std::this_thread::get_id())
            thread.join();
    }
}
}
