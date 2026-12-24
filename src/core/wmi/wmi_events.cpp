#include "internal.hpp"
#include <algorithm>

namespace nexus::wmi::detail {
namespace {
constexpr unsigned max_attempts = 5;

class Sink final : public IWbemObjectSink {
    std::atomic<ULONG> refs_{1};
    std::shared_ptr<Channel> channel_;

public:
    explicit Sink(std::shared_ptr<Channel> channel) : channel_(std::move(channel)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == IID_IWbemObjectSink) {
            *out = static_cast<IWbemObjectSink *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const auto n = --refs_;
        if (!n)
            delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE Indicate(LONG count, IWbemClassObject **objects) override {
        for (LONG i = 0; objects && i < count; ++i)
            try {
                if (!objects[i])
                    continue;
                const auto object = snapshot(objects[i]);
                std::lock_guard<std::mutex> lock(channel_->gate);
                if (channel_->active && channel_->handler)
                    channel_->handler(object);
            } catch (...) {}
        return WBEM_S_NO_ERROR;
    }

    HRESULT STDMETHODCALLTYPE SetStatus(LONG flags, HRESULT hr, BSTR, IWbemClassObject *) override {
        if (flags == WBEM_STATUS_COMPLETE && FAILED(hr) && hr != WBEM_E_CALL_CANCELLED) {
            channel_->broken = true;
            wake_events();
        }
        return WBEM_S_NO_ERROR;
    }
};
}

void Session::subscribe(Event &event) {
    event.services = connect(event.ns);
    event.sink.Attach(new Sink(event.channel));
    check(event.services->ExecNotificationQueryAsync(Bstr(L"WQL"), Bstr(event.wql.c_str()), 0, nullptr,
                                                     event.sink.Get()),
          "WMI subscription");
    ++counters().subscriptions;
    try {
        events.push_back(event);
    } catch (...) {
        event.services->CancelAsyncCall(event.sink.Get());
        throw;
    }
}

void Session::unsubscribe(const std::shared_ptr<Channel> &channel) noexcept {
    for (auto it = events.begin(); it != events.end(); ++it)
        if (it->channel == channel) {
            if (it->sink)
                it->services->CancelAsyncCall(it->sink.Get());
            events.erase(it);
            return;
        }
}

// Controlled reconnection: exponential backoff, at most max_attempts in a row.
DWORD Session::maintain() noexcept {
    DWORD next = INFINITE;
    const auto now = GetTickCount64();
    for (auto &e : events) {
        if (e.channel->broken.exchange(false)) {
            if (e.sink)
                e.services->CancelAsyncCall(e.sink.Get());
            e.sink.Reset();
            e.services.Reset();
            e.retry_at = now + 1000;
        }
        if (e.sink || e.attempts >= max_attempts)
            continue;
        if (now >= e.retry_at) {
            try {
                auto services = connect(e.ns);
                ComPtr<IWbemObjectSink> sink;
                sink.Attach(new Sink(e.channel));
                check(services->ExecNotificationQueryAsync(Bstr(L"WQL"), Bstr(e.wql.c_str()), 0, nullptr,
                                                           sink.Get()),
                      "WMI resubscription");
                e.services = std::move(services);
                e.sink = std::move(sink);
                ++counters().resubscriptions;
                // attempts is cumulative so a flapping provider cannot loop forever.
                ++e.attempts;
                continue;
            } catch (...) {
                ++e.attempts;
                e.retry_at = now + (1000ULL << e.attempts);
                if (e.attempts >= max_attempts) {
                    log("subscription abandoned after repeated failures");
                    continue;
                }
            }
        }
        next = (std::min)(next, static_cast<DWORD>(e.retry_at - now));
    }
    return next;
}
}
