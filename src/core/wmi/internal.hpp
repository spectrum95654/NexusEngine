#pragma once
// Private to the WMI Core. No module outside src/wmi may include this file.
#include "nexus/core/wmi.hpp"
#include <wbemidl.h>
#include <wrl/client.h>
#include <atomic>
#include <mutex>
#include <tuple>

namespace nexus::wmi::detail {
using Microsoft::WRL::ComPtr;

void check(HRESULT hr, const char *operation);
void log(const char *message) noexcept;

struct Counters {
    std::atomic<uint64_t> queries{0}, invocations{0}, failures{0}, queue_timeouts{0}, reconnects{0},
        connections{0}, subscriptions{0}, resubscriptions{0};
};

Counters &counters() noexcept;

struct Bstr {
    BSTR v;

    explicit Bstr(const wchar_t *s) : v(SysAllocString(s)) {
        if (!v)
            throw std::bad_alloc();
    }

    ~Bstr() {
        SysFreeString(v);
    }

    operator BSTR() const {
        return v;
    }

    Bstr(const Bstr &) = delete;
    Bstr &operator=(const Bstr &) = delete;
};

struct Var {
    VARIANT v;

    Var() {
        VariantInit(&v);
    }

    ~Var() {
        VariantClear(&v);
    }

    Var(const Var &) = delete;
    Var &operator=(const Var &) = delete;
};

// State shared by a Subscription and its (possibly replaced) sinks.
struct Channel {
    std::mutex gate;
    std::function<void(const Object &)> handler;
    bool active = true;
    std::atomic<bool> broken{false};
};

Object snapshot(IWbemClassObject *object);
ComPtr<IWbemServices> connect(Namespace ns);

struct Method {
    ComPtr<IWbemClassObject> input;
    std::vector<Parameter> parameters;
};

struct Event {
    std::shared_ptr<Channel> channel;
    Namespace ns;
    std::wstring wql;
    ComPtr<IWbemServices> services;
    ComPtr<IWbemObjectSink> sink;
    unsigned attempts = 0;
    ULONGLONG retry_at = 0;
};

// Everything COM owned by one worker thread. Never shared between threads.
class Session {
    std::map<Namespace, ComPtr<IWbemServices>> services_;
    std::map<std::pair<Namespace, std::wstring>, ComPtr<IWbemClassObject>> classes_;
    std::map<std::tuple<Namespace, std::wstring, std::wstring>, Method> methods_;
    std::map<std::tuple<Namespace, std::wstring, std::wstring>, std::wstring> paths_;

    IWbemServices *services(Namespace ns);
    const Method &method(Namespace ns, const wchar_t *cls, const wchar_t *name);
    IWbemClassObject *class_definition(Namespace ns, const std::wstring &cls);
    void put_embedded(Namespace ns, IWbemClassObject *target, const Parameter &p, const Object &value);
    void transport_failure(Namespace ns, HRESULT hr) noexcept;

public:
    std::vector<Event> events;

    ~Session();
    std::vector<Object> query(Namespace ns, const std::wstring &wql);
    std::wstring instance_path(Namespace ns, const wchar_t *cls, const wchar_t *instance);
    std::vector<Parameter> input_parameters(Namespace ns, const wchar_t *cls, const wchar_t *name);
    std::optional<Object> invoke(Namespace ns, const wchar_t *cls, const std::wstring &path,
                                 const wchar_t *name, const std::vector<Argument> &arguments, Access access);
    void invalidate(Namespace ns, const wchar_t *cls) noexcept;
    void reset() noexcept;
    void subscribe(Event &event);
    void unsubscribe(const std::shared_ptr<Channel> &channel) noexcept;
    // Reconnects broken subscriptions; returns ms until the next attempt.
    DWORD maintain() noexcept;
};

Session &current_session();
// Called by sinks to make the events thread look at broken subscriptions.
void wake_events() noexcept;
}
