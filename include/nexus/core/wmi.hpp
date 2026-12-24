#pragma once
// NexusEngine Unified WMI Core: the single public WMI/COM-apartment API.
// No WMI COM interface is exposed. Every IWbem* object lives on, and is only
// used by, the Core worker thread that created it.
#include <windows.h>
#include <ole2.h>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace nexus::wmi {
// Independent synchronous lanes: one thread, one apartment, one cache each.
// Code running on a lane must not take OperationLock (callers take it first).
enum class Lane : unsigned { Cooling, Sensors, Platform, Display, System };
// Queues for asynchronous consumer jobs. Kept apart from Lane so that a job
// waiting for OperationLock can never block the lane its lock owner needs.
enum class TaskQueue : unsigned { Telemetry, Brightness };
enum class Namespace : unsigned { Wmi, Cimv2 };
// Only Read operations may be retried after a lost connection.
enum class Access { Read, Write };

struct Unsupported {};
struct Object;
// An embedded WMI object is a detached snapshot too. As an input argument it
// must carry its class name in the "__CLASS" string property.
using Value = std::variant<std::monostate, bool, uint64_t, std::wstring, std::vector<uint8_t>, Unsupported,
                           std::shared_ptr<const Object>>;

class Error : public std::runtime_error {
    HRESULT code_;

public:
    Error(const std::string &message, HRESULT code) : std::runtime_error(message), code_(code) {}

    HRESULT code() const noexcept {
        return code_;
    }
};

struct LessNoCase {
    bool operator()(const std::wstring &a, const std::wstring &b) const noexcept;
};

// Detached snapshot of a WMI object: safe to move between threads.
struct Object {
    std::map<std::wstring, Value, LessNoCase> properties;

    const Value *find(const wchar_t *name) const;
    std::wstring text(const wchar_t *name) const;
    uint64_t number(const wchar_t *name) const;
    const std::vector<uint8_t> *bytes(const wchar_t *name) const;
    const Object *object(const wchar_t *name) const;
};

enum class Type { Boolean, UInt8, UInt32, UInt64, UInt8Array, Object, Other };

struct Parameter {
    std::wstring name;
    Type type;
};

struct Argument {
    std::wstring name;
    Value value;
};

struct Metrics {
    uint64_t queries, invocations, failures, queue_timeouts, reconnects, connections, subscriptions,
        resubscriptions;
};

// COM apartment for NON-WMI consumers (Core Audio, Task Scheduler).
// WMI callers never need it: the Core owns the apartments of its own threads.
class ComApartment {
public:
    ComApartment();
    ~ComApartment();
    ComApartment(const ComApartment &) = delete;
    ComApartment &operator=(const ComApartment &) = delete;
};

namespace detail {
struct Job;
struct Channel;
void execute(Lane lane, const std::function<void()> &work);
}

// Runs work on a lane, synchronously. Nested calls run inline on the current
// Core thread, so a lane never waits for another lane.
template <class F> auto run(Lane lane, F &&work) -> std::invoke_result_t<F &> {
    using Result = std::invoke_result_t<F &>;
    if constexpr (std::is_void_v<Result>) {
        detail::execute(lane, [&] { work(); });
    } else {
        std::optional<Result> result;
        detail::execute(lane, [&] { result.emplace(work()); });
        return std::move(*result);
    }
}

// Handle to an asynchronous job. Destroying it does not wait; owners whose job
// captures them must call join().
class Task {
    std::shared_ptr<detail::Job> job_;

public:
    Task() = default;
    explicit Task(std::shared_ptr<detail::Job> job) : job_(std::move(job)) {}

    bool joinable() const noexcept {
        return job_ != nullptr;
    }

    bool done() const noexcept;
    void join() noexcept;
};

Task post(TaskQueue queue, std::function<void()> work);

std::vector<Object> query(Lane lane, Namespace ns, const std::wstring &wql);
// __PATH of the single active instance with this InstanceName (cached).
std::wstring instance_path(Lane lane, Namespace ns, const wchar_t *cls, const wchar_t *instance);
std::vector<Parameter> input_parameters(Lane lane, Namespace ns, const wchar_t *cls, const wchar_t *method);
// Empty result means the provider returned no output object.
std::optional<Object> invoke(Lane lane, Namespace ns, const wchar_t *cls, const std::wstring &path,
                             const wchar_t *method, const std::vector<Argument> &arguments, Access access);
// Drops the cached metadata of one class, or every connection of a lane.
void invalidate(Lane lane, Namespace ns, const wchar_t *cls);
void reset(Lane lane);

// Event subscription. The handler runs on a WMI callback thread: it must be
// short (PostMessage) and must not destroy its own Subscription. After reset()
// or destruction returns, the handler is never running and never runs again.
class Subscription {
    std::shared_ptr<detail::Channel> channel_;

public:
    Subscription() = default;
    explicit Subscription(std::shared_ptr<detail::Channel> channel) : channel_(std::move(channel)) {}
    Subscription(Subscription &&) noexcept = default;
    Subscription &operator=(Subscription &&other) noexcept;
    ~Subscription();
    void reset() noexcept;
};

Subscription subscribe(Namespace ns, const std::wstring &wql, std::function<void(const Object &)> handler);

Metrics metrics() noexcept;
// Drains queued jobs, cancels subscriptions and joins every Core thread.
void shutdown() noexcept;

struct ShutdownGuard {
    ShutdownGuard() = default;
    ShutdownGuard(const ShutdownGuard &) = delete;

    ~ShutdownGuard() {
        shutdown();
    }
};
}
