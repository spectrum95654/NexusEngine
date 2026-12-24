#include "nexus/services/audio.hpp"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>
#include <atomic>
#include <stdexcept>

namespace nexus {
namespace {
using Microsoft::WRL::ComPtr;

void checked(HRESULT h) {
    if (FAILED(h))
        throw std::runtime_error("Core Audio operation failed");
}

ComPtr<IAudioEndpointVolume> endpoint() {
    ComPtr<IMMDeviceEnumerator> en;
    checked(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(en.GetAddressOf())));
    ComPtr<IMMDevice> dev;
    checked(en->GetDefaultAudioEndpoint(eCapture, eConsole, dev.GetAddressOf()));
    ComPtr<IAudioEndpointVolume> v;
    checked(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                          reinterpret_cast<void **>(v.GetAddressOf())));
    return v;
}

class Callback final : public IAudioEndpointVolumeCallback {
    std::atomic<ULONG> refs_{1};
    std::atomic<HWND> receiver_;
    const UINT message_;
    std::atomic<int> last_;

public:
    Callback(HWND h, UINT m, bool initial) : receiver_(h), message_(m), last_(initial ? 1 : 0) {}

    void disable() {
        receiver_.store(nullptr);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IAudioEndpointVolumeCallback)) {
            *out = static_cast<IAudioEndpointVolumeCallback *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs_;
        if (!n)
            delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        if (!data)
            return E_POINTER;
        int mute = data->bMuted ? 1 : 0;
        if (last_.exchange(mute) != mute) {
            auto h = receiver_.load();
            if (h)
                PostMessageW(h, message_, static_cast<WPARAM>(mute), 0);
        }
        return S_OK;
    }
};
}

bool default_microphone_muted() {
    BOOL muted = FALSE;
    checked(endpoint()->GetMute(&muted));
    return muted != FALSE;
}

bool set_default_microphone_muted(bool muted) {
    auto v = endpoint();
    BOOL observed = FALSE;
    checked(v->GetMute(&observed));
    if ((observed != FALSE) != muted) {
        checked(v->SetMute(muted ? TRUE : FALSE, nullptr));
        checked(v->GetMute(&observed));
    }
    return (observed != FALSE) == muted;
}

struct MicMuteMonitor::Impl {
    ComPtr<IAudioEndpointVolume> volume;
    ComPtr<Callback> callback;
    bool registered = false;

    ~Impl() {
        if (callback)
            callback->disable();
        if (registered)
            volume->UnregisterControlChangeNotify(callback.Get());
    }
};

MicMuteMonitor::MicMuteMonitor(HWND receiver, UINT message) : impl_(std::make_unique<Impl>()) {
    if (!IsWindow(receiver) || message < WM_APP || message > 0xbfff)
        throw std::invalid_argument("Invalid receiver or private message");
    impl_->volume = endpoint();
    BOOL initial = FALSE;
    checked(impl_->volume->GetMute(&initial));
    impl_->callback.Attach(new Callback(receiver, message, initial != FALSE));
    checked(impl_->volume->RegisterControlChangeNotify(impl_->callback.Get()));
    impl_->registered = true;
}

MicMuteMonitor::~MicMuteMonitor() = default;
}

namespace nexus {
namespace {
class DeviceCallback final : public IMMNotificationClient {
    std::atomic<ULONG> refs_{1};
    std::atomic<HWND> receiver_;
    UINT message_;

public:
    DeviceCallback(HWND h, UINT m) : receiver_(h), message_(m) {}

    void disable() {
        receiver_.store(nullptr);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IMMNotificationClient)) {
            *out = static_cast<IMMNotificationClient *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs_;
        if (!n)
            delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eCapture && role == eConsole) {
            auto h = receiver_.load();
            if (h)
                PostMessageW(h, message_, 0, 0);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override {
        return S_OK;
    }
};
}

struct MicDeviceMonitor::Impl {
    ComPtr<IMMDeviceEnumerator> en;
    ComPtr<DeviceCallback> cb;
    bool registered = false;

    ~Impl() {
        if (cb)
            cb->disable();
        if (registered)
            en->UnregisterEndpointNotificationCallback(cb.Get());
    }
};

MicDeviceMonitor::MicDeviceMonitor(HWND h, UINT msg) : impl_(std::make_unique<Impl>()) {
    if (!IsWindow(h) || msg < WM_APP || msg > 0xbfff)
        throw std::invalid_argument("Invalid receiver or private message");
    checked(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(impl_->en.GetAddressOf())));
    impl_->cb.Attach(new DeviceCallback(h, msg));
    checked(impl_->en->RegisterEndpointNotificationCallback(impl_->cb.Get()));
    impl_->registered = true;
}

MicDeviceMonitor::~MicDeviceMonitor() = default;
}
