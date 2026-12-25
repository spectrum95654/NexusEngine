#pragma once
#include "spatial_audio.hpp"
#include "audio_display_model.hpp"
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <wrl/client.h>
#include <shellapi.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <memory>
#include <map>
#include <vector>
#include <cmath>
#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
#include <cwchar>
namespace advanced_audio {
using Microsoft::WRL::ComPtr;

struct Value {
    std::wstring id, name, path, stable;
    int volume = -1;
    bool muted = false, stale = false;
};

struct Snapshot {
    std::vector<Value> sessions;
    int microphone = -1;
    bool error = false;
    spatial_audio::View spatial;
    unsigned spatial_completed = 0;
    std::wstring spatial_error, visual_endpoint;
};

struct Command {
    std::wstring id;
    int value;
    bool mute = false;
    unsigned spatial_request = 0;
    spatial_audio::GuidBytes target{};
}; // empty id = input endpoint volume

inline constexpr UINT update_message = WM_APP + 195;

struct Signal {
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr),
           wake = CreateEventW(nullptr, FALSE, FALSE, nullptr),
           ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::mutex mutex;
    std::vector<Command> commands;
    std::vector<ComPtr<IAudioSessionControl>> incoming;
    Snapshot current;
    std::atomic<bool> rebind{false}, session_rebind{false}, posted{false}, spatial_dirty{true};
    std::atomic<unsigned> epoch{0};
    std::atomic<HWND> receiver{nullptr};

    ~Signal() {
        if (stop)
            CloseHandle(stop);
        if (wake)
            CloseHandle(wake);
        if (ready)
            CloseHandle(ready);
    }

    bool valid() const noexcept {
        return stop && wake && ready;
    }

    void notify() noexcept {
        if (wake)
            SetEvent(wake);
    }

    void publish(Snapshot s) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            current = std::move(s);
        }
        SetEvent(ready);
        auto h = receiver.load();
        if (h && !posted.exchange(true) && !PostMessageW(h, update_message, 0, 0))
            posted = false;
    }

    Snapshot snapshot() {
        posted = false;
        std::lock_guard<std::mutex> lock(mutex);
        return current;
    }

    void command(Command c) {
        std::lock_guard<std::mutex> lock(
            mutex); // coalesce adjacent writes to the same field without delaying drag
        if (!c.spatial_request && !commands.empty() && !commands.back().spatial_request &&
            commands.back().id == c.id && commands.back().mute == c.mute)
            commands.back() = std::move(c);
        else
            commands.push_back(std::move(c));
        notify();
    }
};

class Callback final : public IAudioSessionNotification,
                       public IAudioSessionEvents,
                       public IAudioEndpointVolumeCallback,
                       public IMMNotificationClient {
    std::atomic<ULONG> refs{1};
    std::shared_ptr<Signal> sig;
    unsigned epoch = 0;

    bool current() const noexcept {
        return !epoch || sig->epoch.load() == epoch;
    }

    HRESULT changed() noexcept {
        if (current())
            sig->notify();
        return S_OK;
    }

    HRESULT device() noexcept {
        sig->rebind = true;
        return changed();
    }

public:
    explicit Callback(std::shared_ptr<Signal> s, unsigned e = 0) : sig(std::move(s)), epoch(e) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **p) override {
        if (!p)
            return E_POINTER;
        *p = nullptr;
        if (iid == IID_IUnknown || iid == __uuidof(IAudioSessionNotification))
            *p = static_cast<IAudioSessionNotification *>(this);
        else if (iid == __uuidof(IAudioSessionEvents))
            *p = static_cast<IAudioSessionEvents *>(this);
        else if (iid == __uuidof(IAudioEndpointVolumeCallback))
            *p = static_cast<IAudioEndpointVolumeCallback *>(this);
        else if (iid == __uuidof(IMMNotificationClient))
            *p = static_cast<IMMNotificationClient *>(this);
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

    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl *s) override {
        if (!s)
            return E_POINTER;
        try {
            std::lock_guard<std::mutex> lock(sig->mutex);
            if (current())
                sig->incoming.emplace_back(s);
        } catch (...) {
            return E_OUTOFMEMORY;
        }
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR, LPCGUID) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR, LPCGUID) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float, BOOL, LPCGUID) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD, float[], DWORD, LPCGUID) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID, LPCGUID) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason reason) override {
        if (current() &&
            (reason == DisconnectReasonFormatChanged || reason == DisconnectReasonDeviceRemoval ||
             reason == DisconnectReasonServerShutdown))
            sig->session_rebind = true;
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA) override {
        return changed();
    }

    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override {
        return device();
    }

    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
        return device();
    }

    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {
        return device();
    }

    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override {
        return device();
    }

    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override {
        sig->spatial_dirty = true;
        return changed();
    }
};

inline std::wstring string_take(LPWSTR p) {
    struct Guard {
        LPWSTR p;

        ~Guard() {
            CoTaskMemFree(p);
        }
    } guard{p};

    return p ? p : L"";
}

inline std::wstring process_path(DWORD pid) {
    if (!pid)
        return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h)
        return {};
    wchar_t b[32768]{};
    DWORD n = 32768;
    BOOL ok = QueryFullProcessImageNameW(h, 0, b, &n);
    CloseHandle(h);
    return ok ? std::wstring(b, n) : L"";
}

inline int percent(float f) noexcept {
    return static_cast<int>(std::lround((std::clamp)(f, 0.f, 1.f) * 100));
}

struct Entry {
    ComPtr<IAudioSessionControl2> control;
    ComPtr<ISimpleAudioVolume> volume;
    bool registered = false;
    std::wstring path, stable;
};

class Worker {
    std::shared_ptr<Signal> sig_;
    std::thread thread_;

    struct Context {
        std::shared_ptr<Signal> sig;
        ComPtr<IMMDeviceEnumerator> enumerator;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioEndpointVolume> input;
        ComPtr<Callback> cb, session_cb;
        std::map<std::wstring, Entry> entries;
        spatial_audio::Controller spatial;
        spatial_audio::View spatial_view;
        unsigned spatial_completed = 0;
        std::wstring render_endpoint, spatial_error;
        std::vector<Value> displayed;
        ULONGLONG recover_until = 0;
        bool device_notify = false, session_notify = false, input_notify = false;

        explicit Context(std::shared_ptr<Signal> s) : sig(std::move(s)) {}

        void clear_endpoints() {
            ++sig->epoch; // invalidate callbacks from the old session manager before unregistering
            if (manager && session_notify)
                manager->UnregisterSessionNotification(session_cb.Get());
            if (input && input_notify)
                input->UnregisterControlChangeNotify(cb.Get());
            session_notify = input_notify = false;
            for (auto &a : entries)
                if (a.second.registered)
                    a.second.control->UnregisterAudioSessionNotification(session_cb.Get());
            entries.clear();
            manager.Reset();
            session_cb.Reset();
            input.Reset();
        }

        ~Context() {
            clear_endpoints();
            if (enumerator && device_notify)
                enumerator->UnregisterEndpointNotificationCallback(cb.Get());
            std::lock_guard<std::mutex> lock(sig->mutex);
            sig->incoming.clear();
        }

        void add(IAudioSessionControl *control) {
            if (!control)
                return;
            Entry e;
            if (FAILED(control->QueryInterface(IID_PPV_ARGS(e.control.GetAddressOf()))) ||
                FAILED(control->QueryInterface(IID_PPV_ARGS(e.volume.GetAddressOf()))))
                return;
            LPWSTR raw = nullptr;
            if (FAILED(e.control->GetSessionInstanceIdentifier(&raw)))
                return;
            auto id = string_take(raw);
            if (id.empty() || entries.count(id))
                return;
            AudioSessionState state{};
            if (FAILED(e.control->GetState(&state)) || state == AudioSessionStateExpired)
                return;
            DWORD pid = 0;
            if (SUCCEEDED(e.control->GetProcessId(&pid)))
                e.path = process_path(pid);
            raw = nullptr;
            if (SUCCEEDED(e.control->GetSessionIdentifier(&raw)))
                e.stable = string_take(raw);
            e.registered = SUCCEEDED(e.control->RegisterAudioSessionNotification(session_cb.Get()));
            try {
                entries.emplace(std::move(id), std::move(e));
            } catch (...) {
                if (e.registered && e.control)
                    e.control->UnregisterAudioSessionNotification(session_cb.Get());
                throw;
            }
        }

        void bind(bool recover = false) {
            clear_endpoints();
            {
                std::lock_guard<std::mutex> lock(sig->mutex);
                sig->incoming.clear();
            }
            ComPtr<IMMDevice> dev;
            if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, dev.GetAddressOf())) &&
                SUCCEEDED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_INPROC_SERVER, nullptr,
                                        reinterpret_cast<void **>(input.GetAddressOf()))))
                input_notify = SUCCEEDED(input->RegisterControlChangeNotify(cb.Get()));
            dev.Reset();
            std::wstring endpoint;
            if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.GetAddressOf())) &&
                dev) {
                LPWSTR raw = nullptr;
                if (SUCCEEDED(dev->GetId(&raw)))
                    endpoint = string_take(raw);
            }
            if (recover && !recover_until && !render_endpoint.empty())
                recover_until = GetTickCount64() + 3000;
            // A temporary missing endpoint during a pipeline reset is not a device switch.
            if (endpoint != render_endpoint && (!endpoint.empty() || !recover_until)) {
                displayed.clear();
                recover_until = 0;
                render_endpoint = endpoint;
            }
            spatial.bind(std::move(endpoint));
            sig->spatial_dirty = true;
            if (!dev || FAILED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                             reinterpret_cast<void **>(manager.GetAddressOf()))))
                return;
            // Register before enumeration; GetCount enables delivery of session creation notifications.
            session_cb.Attach(new Callback(sig, sig->epoch.load()));
            session_notify = SUCCEEDED(manager->RegisterSessionNotification(session_cb.Get()));
            enumerate_sessions();
        }

        void prune_sessions() {
            for (auto i = entries.begin(); i != entries.end();) {
                AudioSessionState state{};
                float f = 0;
                BOOL muted = FALSE;
                auto &e = i->second;
                if (FAILED(e.control->GetState(&state)) || state == AudioSessionStateExpired ||
                    FAILED(e.volume->GetMasterVolume(&f)) || FAILED(e.volume->GetMute(&muted))) {
                    if (e.registered)
                        e.control->UnregisterAudioSessionNotification(session_cb.Get());
                    i = entries.erase(i);
                } else
                    ++i;
            }
        }

        void enumerate_sessions() {
            if (!manager)
                return;
            ComPtr<IAudioSessionEnumerator> list;
            int n = 0;
            if (SUCCEEDED(manager->GetSessionEnumerator(list.GetAddressOf())) &&
                SUCCEEDED(list->GetCount(&n)))
                for (int i = 0; i < n; ++i) {
                    ComPtr<IAudioSessionControl> c;
                    if (SUCCEEDED(list->GetSession(i, c.GetAddressOf())))
                        add(c.Get());
                }
        }

        void apply(const Command &c) {
            if (c.spatial_request) {
                ComPtr<IMMDevice> dev;
                LPWSTR raw = nullptr;
                std::wstring current;
                if (SUCCEEDED(
                        enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, dev.GetAddressOf())) &&
                    dev && SUCCEEDED(dev->GetId(&raw)))
                    current = string_take(raw);
                spatial.bind(std::move(current));
                spatial.select(c.id, c.target);
                spatial_completed = c.spatial_request;
                spatial_view = spatial.refresh();
                spatial_error = spatial_view.status;
                // Recreate the session manager after Windows rebuilds the audio pipeline.
                // Keep prior rows only for this endpoint and a bounded recovery window.
                if (render_endpoint == c.id)
                    recover_until = GetTickCount64() + 3000;
                sig->session_rebind.exchange(false);
                bind(true);
                return;
            }
            if (c.id.empty()) {
                if (input && !c.mute)
                    input->SetMasterVolumeLevelScalar((std::clamp)(c.value, 0, 100) / 100.f, nullptr);
                return;
            }
            auto i = entries.find(c.id);
            if (i == entries.end())
                return;
            if (c.mute)
                i->second.volume->SetMute(c.value != 0, nullptr);
            else
                i->second.volume->SetMasterVolume((std::clamp)(c.value, 0, 100) / 100.f, nullptr);
        }

        void publish() {
            Snapshot s;
            if (sig->spatial_dirty.exchange(false))
                spatial_view = spatial.refresh();
            s.spatial = spatial_view;
            s.spatial_completed = spatial_completed;
            s.spatial_error = spatial_error;
            s.visual_endpoint = render_endpoint;
            float f = 0;
            if (input && SUCCEEDED(input->GetMasterVolumeLevelScalar(&f)))
                s.microphone = percent(f);
            s.error = !manager && !input;
            for (auto i = entries.begin(); i != entries.end();) {
                auto &e = i->second;
                AudioSessionState state{};
                if (FAILED(e.control->GetState(&state)) || state == AudioSessionStateExpired) {
                    if (e.registered)
                        e.control->UnregisterAudioSessionNotification(session_cb.Get());
                    i = entries.erase(i);
                    continue;
                }
                Value v;
                v.id = i->first;
                v.path = e.path;
                v.stable = e.stable;
                LPWSTR raw = nullptr;
                if (e.control->IsSystemSoundsSession() == S_OK) {
                    v.name = L"Sonidos del sistema";
                    v.path.clear();
                } else {
                    if (SUCCEEDED(e.control->GetDisplayName(&raw)))
                        v.name = string_take(raw);
                    if (v.name.empty() || v.name.front() == L'@') {
                        auto n = v.path.find_last_of(L"\\/");
                        v.name = v.path.empty() ? L"Aplicación de audio"
                                                : v.path.substr(n == std::wstring::npos ? 0 : n + 1);
                    }
                }
                BOOL muted = FALSE;
                if (FAILED(e.volume->GetMasterVolume(&f)) || FAILED(e.volume->GetMute(&muted))) {
                    if (e.registered)
                        e.control->UnregisterAudioSessionNotification(session_cb.Get());
                    i = entries.erase(i);
                    continue;
                }
                v.volume = percent(f);
                v.muted = muted != FALSE;
                s.sessions.push_back(std::move(v));
                ++i;
            }
            std::sort(s.sessions.begin(), s.sessions.end(), [](const Value &a, const Value &b) {
                return a.name < b.name || (a.name == b.name && a.id < b.id);
            });
            s.sessions = audio_display::reconcile(displayed, std::move(s.sessions), recover_until != 0);
            displayed = s.sessions;
            sig->publish(std::move(s));
        }

        void run() {
            cb.Attach(new Callback(sig));
            if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(enumerator.GetAddressOf()))))
                throw std::runtime_error("MMDeviceEnumerator");
            device_notify = SUCCEEDED(enumerator->RegisterEndpointNotificationCallback(cb.Get()));
            bind();
            publish();
            HANDLE events[] = {sig->stop, sig->wake};
            for (;;) {
                auto now = GetTickCount64();
                DWORD timeout = recover_until
                                    ? static_cast<DWORD>(recover_until > now ? recover_until - now : 0)
                                    : INFINITE;
                auto wait = WaitForMultipleObjects(2, events, FALSE, timeout);
                if (wait != WAIT_OBJECT_0 && wait != WAIT_OBJECT_0 + 1 && wait != WAIT_TIMEOUT)
                    break;
                const bool stopping = wait == WAIT_OBJECT_0;
                if (!stopping) {
                    bool devices = sig->rebind.exchange(false),
                         sessions = sig->session_rebind.exchange(false);
                    if (devices || sessions)
                        bind(sessions);
                    if (recover_until && GetTickCount64() >= recover_until) {
                        recover_until = 0;
                        if (manager) {
                            prune_sessions();
                            enumerate_sessions();
                        } else
                            bind();
                    }
                }
                std::vector<Command> commands;
                std::vector<ComPtr<IAudioSessionControl>> incoming;
                {
                    std::lock_guard<std::mutex> lock(sig->mutex);
                    commands.swap(sig->commands);
                    incoming.swap(sig->incoming);
                }
                if (!stopping)
                    for (auto &c : incoming)
                        add(c.Get());
                for (auto &c : commands)
                    apply(c);
                if (stopping)
                    break;
                publish();
            }
        }
    };

    static void run(std::shared_ptr<Signal> s) noexcept {
        auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(hr)) {
            try {
                s->publish({{}, -1, true});
            } catch (...) {
                SetEvent(s->ready);
            }
            return;
        }
        try {
            Context c(s);
            c.run();
        } catch (...) {
            try {
                s->publish({{}, -1, true});
            } catch (...) {
                SetEvent(s->ready);
            }
        }
        CoUninitialize();
    }

public:
    Worker() : sig_(std::make_shared<Signal>()) {
        if (!sig_->valid())
            throw std::runtime_error("Audio event");
        thread_ = std::thread(run, sig_);
    }

    ~Worker() {
        sig_->receiver = nullptr;
        SetEvent(sig_->stop);
        if (thread_.joinable())
            thread_.join();
    }

    Worker(const Worker &) = delete;
    Worker &operator=(const Worker &) = delete;

    void attach(HWND h) {
        sig_->receiver = h;
        sig_->posted = false;
    }

    void detach() {
        sig_->receiver = nullptr;
    }

    Snapshot snapshot() {
        return sig_->snapshot();
    }

    void command(Command c) {
        sig_->command(std::move(c));
    }

    // A bounded initial wait solely to size the popup; all further updates use events.
    void initial() {
        WaitForSingleObject(sig_->ready, 250);
    }
};


struct Provider {using Worker=::advanced_audio::Worker;using Snapshot=::advanced_audio::Snapshot;using Value=::advanced_audio::Value;};
}
