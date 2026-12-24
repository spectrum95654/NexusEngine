#include "Radio.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Radios.h>
#include <roapi.h>
#include <vector>

namespace Radios {
// The Windows SDK also declares ::Windows (roapi.h). Import only the
// projected C++/WinRT types to avoid ambiguous namespace resolution.
namespace RadioApi = ::winrt::Windows::Devices::Radios;
namespace Foundation = ::winrt::Windows::Foundation;
using RadioApi::Radio;
using RadioApi::RadioAccessStatus;
using RadioApi::RadioKind;
using RadioApi::RadioState;
using ::winrt::event_token;
using ::winrt::fire_and_forget;
using ::winrt::to_hresult;

namespace {
bool initialized = false;
}

struct State {
    struct Entry {
        Radio radio;
        event_token token;
    };

    HWND receiver{};
    UINT message{};
    WPARAM serial{};
    bool busy = true;
    HRESULT error = S_OK;
    std::vector<Entry> entries;
    Foundation::IAsyncInfo pending{nullptr};

    ~State() {
        if (pending) {
            try {
                pending.Cancel();
            } catch (...) {}
        }
        for (auto &e : entries) {
            try {
                e.radio.StateChanged(e.token);
            } catch (...) {}
        }
    }

    void Notify() const noexcept {
        PostMessageW(receiver, message, serial, 0);
    }

    int Read(bool bluetooth) const {
        bool off = false;
        try {
            for (auto &e : entries) {
                if (e.radio.Kind() != (bluetooth ? RadioKind::Bluetooth : RadioKind::WiFi))
                    continue;
                auto s = e.radio.State();
                if (s == RadioState::On)
                    return 1;
                if (s == RadioState::Off)
                    off = true;
            }
        } catch (...) {
            return -1;
        }
        return off ? 0 : -1;
    }
};

namespace {
fire_and_forget Enumerate(std::weak_ptr<State> weak) {
    try {
        auto operation = Radio::GetRadiosAsync();
        if (auto current = weak.lock())
            current->pending = operation.as<Foundation::IAsyncInfo>();
        auto radios = co_await operation;
        auto s = weak.lock();
        if (!s)
            co_return;
        s->pending = nullptr;
        for (auto radio : radios) {
            auto kind = radio.Kind();
            if (kind != RadioKind::WiFi && kind != RadioKind::Bluetooth)
                continue;
            auto token = radio.StateChanged([h = s->receiver, m = s->message,
                                             g = s->serial](const Radio &, const Foundation::IInspectable &) {
                PostMessageW(h, m, g, 0);
            });
            try {
                s->entries.push_back({radio, token});
            } catch (...) {
                radio.StateChanged(token);
                throw;
            }
        }
        s->busy = false;
        s->Notify();
    } catch (...) {
        if (auto s = weak.lock()) {
            s->pending = nullptr;
            s->error = static_cast<HRESULT>(to_hresult());
            s->busy = false;
            s->Notify();
        }
    }
}

fire_and_forget Change(std::weak_ptr<State> weak, bool bluetooth, bool enable) {
    try {
        auto request = Radio::RequestAccessAsync();
        if (auto current = weak.lock())
            current->pending = request.as<Foundation::IAsyncInfo>();
        auto access = co_await request;
        auto s = weak.lock();
        if (!s)
            co_return;
        s->pending = nullptr;
        if (access != RadioAccessStatus::Allowed) {
            s->error = E_ACCESSDENIED;
            s->busy = false;
            s->Notify();
            co_return;
        }
        std::vector<Radio> list;
        for (auto &e : s->entries)
            if (e.radio.Kind() == (bluetooth ? RadioKind::Bluetooth : RadioKind::WiFi))
                list.push_back(e.radio);
        s.reset();
        HRESULT hr = S_OK;
        for (auto &r : list) {
            if (weak.expired())
                co_return;
            auto operation = r.SetStateAsync(enable ? RadioState::On : RadioState::Off);
            if (auto current = weak.lock())
                current->pending = operation.as<Foundation::IAsyncInfo>();
            auto result = co_await operation;
            if (auto current = weak.lock())
                current->pending = nullptr;
            if (result != RadioAccessStatus::Allowed)
                hr = E_ACCESSDENIED;
        }
        if (auto current = weak.lock()) {
            current->error = SUCCEEDED(hr) && current->Read(bluetooth) != (enable ? 1 : 0) ? E_FAIL : hr;
            current->busy = false;
            current->Notify();
        }
    } catch (...) {
        if (auto s = weak.lock()) {
            s->pending = nullptr;
            s->error = static_cast<HRESULT>(to_hresult());
            s->busy = false;
            s->Notify();
        }
    }
}
}

Session::~Session() {
    Close();
}

void Session::Open(HWND h, UINT message, WPARAM serial) {
    Close();
    try {
        p = std::make_shared<State>();
        p->receiver = h;
        p->message = message;
        p->serial = serial;
        if (!initialized) {
            const HRESULT hr = RoInitialize(RO_INIT_SINGLETHREADED);
            if (FAILED(hr)) {
                p->error = hr;
                p->busy = false;
                return;
            }
            initialized = true;
        }
        Enumerate(p);
    } catch (...) {
        if (p) {
            p->error = static_cast<HRESULT>(to_hresult());
            p->busy = false;
        }
    }
}

void Session::Close() {
    p.reset();
}

int Session::Read(bool bluetooth) const {
    return p ? p->Read(bluetooth) : -1;
}

bool Session::Busy() const {
    return p && p->busy;
}

HRESULT Session::Error() const {
    return p ? p->error : E_FAIL;
}

void Session::Toggle(bool bluetooth) {
    if (!p || p->busy)
        return;
    int state = p->Read(bluetooth);
    if (state < 0)
        return;
    p->busy = true;
    p->error = S_OK;
    Change(p, bluetooth, state == 0);
}

void Shutdown() {
    if (initialized) {
        RoUninitialize();
        initialized = false;
    }
}
}
