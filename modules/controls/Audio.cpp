#include "Audio.h"
#include "nexus/services/audio.hpp"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <propsys.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <atomic>
#include <cmath>
#include <new>
#include <mmreg.h>
using Microsoft::WRL::ComPtr;

namespace Audio {
namespace {
// Private Windows policy interface. Only the SetDefaultEndpoint slot is invoked.
// The documented MMDevice and EndpointVolume APIs handle enumeration and volume.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) PolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Slot0() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot1() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot2() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot3() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot4() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot5() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot6() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot8() = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot9() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE Slot11() = 0;
};

constexpr PROPERTYKEY friendlyName = {
    {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
constexpr PROPERTYKEY deviceFormat = {
    {0xf19f064d, 0x082c, 0x4e27, {0xbc, 0x73, 0x68, 0x82, 0xa1, 0xbb, 0x8e, 0x4c}},
    0}; // PKEY_AudioEngine_DeviceFormat
constexpr GUID policyClass = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};

class Callback final : public IAudioEndpointVolumeCallback, public IMMNotificationClient {
    std::atomic<ULONG> refs{1};
    HWND target;
    UINT message;
    WPARAM serial;

    HRESULT Send(LPARAM kind) noexcept {
        PostMessageW(target, message, serial, kind);
        return S_OK;
    }

public:
    Callback(HWND h, UINT m, WPARAM s) : target(h), message(m), serial(s) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IAudioEndpointVolumeCallback))
            *out = static_cast<IAudioEndpointVolumeCallback *>(this);
        else if (iid == __uuidof(IMMNotificationClient))
            *out = static_cast<IMMNotificationClient *>(this);
        else
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }

    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
        return Send(0);
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
        return Send(1);
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
        return Send(1);
    }

    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {
        return Send(1);
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override {
        return Send(1);
    }

    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY key) override {
        return Send(key.pid == deviceFormat.pid && IsEqualGUID(key.fmtid, deviceFormat.fmtid) ? 2 : 1);
    }
};

std::wstring Id(IMMDevice *dev) {
    LPWSTR value = nullptr;
    std::wstring out;
    if (SUCCEEDED(dev->GetId(&value)) && value) {
        try {
            out = value;
        } catch (...) {
            CoTaskMemFree(value);
            throw;
        }
    }
    CoTaskMemFree(value);
    return out;
}

std::wstring Name(IMMDevice *dev) {
    ComPtr<IPropertyStore> store;
    PROPVARIANT value;
    PropVariantInit(&value);
    std::wstring out;
    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, store.GetAddressOf())) &&
        SUCCEEDED(store->GetValue(friendlyName, &value)) && value.vt == VT_LPWSTR && value.pwszVal) {
        try {
            out = value.pwszVal;
        } catch (...) {
            PropVariantClear(&value);
            throw;
        }
    }
    PropVariantClear(&value);
    return out;
}
}

struct Session::Impl {
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IAudioEndpointVolume> output, input;
    Callback *callback = nullptr;
    bool deviceNotify = false, outputNotify = false, inputNotify = false, com = false;
    audio_display::Format format{};
    std::vector<Device> devices, inputs;
    int selected = -1, selectedInput = -1;

    void Unbind() {
        if (output && outputNotify)
            output->UnregisterControlChangeNotify(callback);
        if (input && inputNotify)
            input->UnregisterControlChangeNotify(callback);
        outputNotify = inputNotify = false;
        output.Reset();
        input.Reset();
    }

    ~Impl() {
        Unbind();
        if (enumerator && deviceNotify)
            enumerator->UnregisterEndpointNotificationCallback(callback);
        enumerator.Reset();
        if (callback)
            callback->Release();
        if (com)
            CoUninitialize();
    }

    bool Bind(EDataFlow flow, ComPtr<IAudioEndpointVolume> &target, bool &notify,
              std::wstring *id = nullptr) {
        ComPtr<IMMDevice> dev;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(flow, flow == eCapture ? eConsole : eMultimedia,
                                                       dev.GetAddressOf())))
            return false;
        if (id)
            *id = Id(dev.Get());
        if (FAILED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                 reinterpret_cast<void **>(target.GetAddressOf()))))
            return false; // The resident PredatorNative Runtime owns the microphone mute subscription.
        notify = flow == eRender && SUCCEEDED(target->RegisterControlChangeNotify(callback));
        return true;
    }
};

Session::Session() = default;
Session::~Session() = default;

bool Session::Open(HWND h, UINT message, WPARAM serial) {
    Close();
    try {
        auto next = std::make_unique<Impl>();
        HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(init) && init != RPC_E_CHANGED_MODE) return false;
        next->com = SUCCEEDED(init);
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(next->enumerator.GetAddressOf()))))
            return false;
        next->callback = new (std::nothrow) Callback(h, message, serial);
        if (!next->callback)
            return false;
        next->deviceNotify =
            SUCCEEDED(next->enumerator->RegisterEndpointNotificationCallback(next->callback));
        p = std::move(next);
        return RefreshDevices();
    } catch (...) {
        Close();
        return false;
    }
}

void Session::Close() {
    p.reset();
}

bool Session::RefreshDevices() {
    if (!p)
        return false;
    try {
        p->format = {};
        p->Unbind();
        auto enumerate = [&](EDataFlow flow, auto &endpoint, bool &notify, auto &devices, int &selected) {
            devices.clear();
            selected = -1;
            std::wstring current;
            p->Bind(flow, endpoint, notify, &current);
            ComPtr<IMMDeviceCollection> list;
            if (FAILED(p->enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, list.GetAddressOf())))
                return false;
            UINT count = 0;
            if (FAILED(list->GetCount(&count)))
                return false;
            for (UINT i = 0; i < count; ++i) {
                ComPtr<IMMDevice> dev;
                if (FAILED(list->Item(i, dev.GetAddressOf())))
                    continue;
                auto id = Id(dev.Get());
                if (id.empty())
                    continue;
                auto name = Name(dev.Get());
                if (name.empty())
                    name = L"Dispositivo de audio";
                if (id == current)
                    selected = static_cast<int>(devices.size());
                devices.push_back({std::move(id), std::move(name)});
            }
            return true;
        };
        bool render = enumerate(eRender, p->output, p->outputNotify, p->devices, p->selected);
        bool capture = enumerate(eCapture, p->input, p->inputNotify, p->inputs, p->selectedInput);
        RefreshFormat();
        return render || capture;
    } catch (...) {
        return false;
    }
}

void Session::RefreshFormat() {
    if (!p)
        return;
    p->format = {};
    ComPtr<IMMDevice> dev;
    ComPtr<IPropertyStore> store;
    if (FAILED(p->enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.GetAddressOf())) ||
        FAILED(dev->OpenPropertyStore(STGM_READ, store.GetAddressOf())))
        return;
    PROPVARIANT value;
    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(deviceFormat, &value)) && value.vt == VT_BLOB)
        p->format = audio_display::parse(value.blob.pBlobData, value.blob.cbSize);
    PropVariantClear(&value);
}

audio_display::Format Session::Format() const {
    return p ? p->format : audio_display::Format{};
}

Values Session::Read() const {
    Values v;
    if (!p)
        return v;
    float f = 0;
    BOOL muted = FALSE;
    if (p->output && SUCCEEDED(p->output->GetMasterVolumeLevelScalar(&f)) &&
        SUCCEEDED(p->output->GetMute(&muted))) {
        v.volume = static_cast<int>(std::lround(f * 100));
        v.muted = muted != FALSE;
    }
    if (p->input && SUCCEEDED(p->input->GetMute(&muted)))
        v.mic = muted ? 0 : 1;
    return v;
}

const std::vector<Device> &Session::Devices() const {
    static const std::vector<Device> empty;
    return p ? p->devices : empty;
}

int Session::Selected() const {
    return p ? p->selected : -1;
}

HRESULT Session::Volume(int n) {
    if (!p || !p->output || n < 0 || n > 100)
        return E_INVALIDARG;
    auto hr = p->output->SetMasterVolumeLevelScalar(static_cast<float>(n) / 100, nullptr);
    if (SUCCEEDED(hr))
        hr = p->output->SetMute(FALSE, nullptr);
    return hr;
}

HRESULT Session::Mute(bool n) {
    return p && p->output ? p->output->SetMute(n, nullptr) : E_FAIL;
}

HRESULT Session::Mic(bool n) {
    if (!p || !p->input)
        return E_FAIL;
    try {
        return nexus::set_default_microphone_muted(!n) ? S_OK : E_FAIL;
    } catch (...) {
        return E_FAIL;
    }
}

HRESULT Session::Select(int i) {
    if (!p || i < 0 || static_cast<size_t>(i) >= p->devices.size())
        return E_INVALIDARG;
    ComPtr<PolicyConfig> policy;
    auto hr =
        CoCreateInstance(policyClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(policy.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    auto id = p->devices[static_cast<size_t>(i)].id;
    hr = policy->SetDefaultEndpoint(id.c_str(), eMultimedia);
    if (SUCCEEDED(hr))
        hr = policy->SetDefaultEndpoint(id.c_str(), eConsole);
    return hr;
}

const std::vector<Device> &Session::Inputs() const {
    static const std::vector<Device> empty;
    return p ? p->inputs : empty;
}

int Session::SelectedInput() const {
    return p ? p->selectedInput : -1;
}

HRESULT Session::SelectInput(int i) {
    if (!p || i < 0 || static_cast<size_t>(i) >= p->inputs.size())
        return E_INVALIDARG;
    ComPtr<PolicyConfig> policy;
    auto hr =
        CoCreateInstance(policyClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(policy.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    auto id = p->inputs[static_cast<size_t>(i)].id;
    hr = policy->SetDefaultEndpoint(id.c_str(), eMultimedia);
    if (SUCCEEDED(hr))
        hr = policy->SetDefaultEndpoint(id.c_str(), eConsole);
    if (SUCCEEDED(hr))
        hr = policy->SetDefaultEndpoint(id.c_str(), eCommunications);
    return hr;
}
}
