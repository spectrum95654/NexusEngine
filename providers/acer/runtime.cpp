#include "nexus/providers/acer/runtime.hpp"
#include "nexus/providers/acer/keyboard.hpp"
#include "nexus/providers/acer/buttons.hpp"
#include "nexus/services/audio.hpp"
#include "nexus/providers/acer/touchpad.hpp"
#include "nexus/core/session.hpp"
#include "nexus/providers/acer/profiles.hpp"
#include "nexus/core/platform.hpp"
#include <dbt.h>
extern "C" {
#include <hidsdi.h>
}
#include <thread>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace nexus {
struct Runtime::Impl {
    HWND hwnd;
    UINT base;
    Controller controller;
    std::function<void(const char *)> error;
    LockKeyState locks;
    TouchpadState touch;
    std::unique_ptr<RawLockKeyMonitor> raw;
    std::unique_ptr<MicDeviceMonitor> device;
    std::unique_ptr<MicMuteMonitor> mic;
    std::unique_ptr<TouchpadMonitor> pad;
    std::unique_ptr<SessionMonitor> session;
    HDEVNOTIFY hid_notify = nullptr;
    HANDLE stop = nullptr;
    std::thread worker;
    RuntimeOptions options{};
    std::atomic<unsigned> mask{all_profiles_mask};
    bool suspended = false, restart_pending = false, stopping = false, resume_seen = false;

    Impl(HWND h, UINT b, ControllerCallbacks cb, Preferences p, std::function<void(const char *)> err)
        : hwnd(h), base(b), controller(p, std::move(cb)), error(std::move(err)) {}

    ~Impl() {
        if (hid_notify)
            UnregisterDeviceNotification(hid_notify);
        stop_sources();
    }

    void release_monitors() {
        pad.reset();
        mic.reset();
        device.reset();
        raw.reset();
        MSG msg{};
        while (PeekMessageW(&msg, hwnd, base, base + 5, PM_REMOVE)) {};
    }

    void request_stop() {
        if (stop)
            SetEvent(stop);
        release_monitors();
    }

    void finish_listener() {
        if (worker.joinable())
            worker.join();
        if (stop) {
            CloseHandle(stop);
            stop = nullptr;
        }
    }

    void stop_sources() {
        request_stop();
        finish_listener();
    }

    void begin_stop() {
        stopping = true;
        restart_pending = false;
        session.reset();
        request_stop();
    }

    void listener_finished() {
        finish_listener();
        if (restart_pending && !stopping && !suspended) {
            restart_pending = false;
            release_monitors();
            start_sources();
        }
    }

    void report(const char *s) {
        if (error)
            error(s);
    }

    void emit(const Event &e) {
        controller.handle(e);
    }

    void start_sources() {
        auto o = options;
        if (o.raw_keyboard)
            try {
                raw = std::make_unique<RawLockKeyMonitor>(hwnd);
                locks.confirm(lock_keys_for_current_thread(), {});
            } catch (...) {
                report("Raw Input registration failed");
            }
        if (o.microphone) {
            try {
                device = std::make_unique<MicDeviceMonitor>(hwnd, base + 1);
            } catch (...) {
                report("Microphone device subscription failed");
            }
            try {
                mic = std::make_unique<MicMuteMonitor>(hwnd, base);
            } catch (...) {
                report("Microphone endpoint unavailable");
            }
        }
        if (o.touchpad)
            try {
                pad = std::make_unique<TouchpadMonitor>(hwnd, base + 2);
            } catch (...) {
                report("Touchpad WMI subscription failed");
            }
        start_listener();
    }

    void start_listener() {
        if (options.profile_button && !worker.joinable() && !stopping && !suspended) {
            try {
                stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                if (!stop)
                    throw std::runtime_error("Profile stop event failed");
                worker = std::thread([this] {
                    try {
                        ProfileButtonListener listen;
                        while (listen.wait(INFINITE, stop)) {
                            if (WaitForSingleObject(stop, 0) == WAIT_OBJECT_0)
                                break;
                            try {
                                auto t = cycle_profile(mask.load());
                                if (t)
                                    PostMessageW(hwnd, base + 3, static_cast<WPARAM>(t->after), 0);
                                else
                                    PostMessageW(hwnd, base + 4, 1, 0);
                            } catch (...) {
                                PostMessageW(hwnd, base + 4, 2, 0);
                            }
                        }
                    } catch (...) {
                        PostMessageW(hwnd, base + 4, 3, 0);
                    }
                });
            } catch (...) {
                if (stop) {
                    CloseHandle(stop);
                    stop = nullptr;
                }
                report("Profile HID registration failed");
            }
        }
    }

    void start(RuntimeOptions o) {
        options = o;
        mask.store(o.profile_mask);
        if (o.session)
            session = std::make_unique<SessionMonitor>(hwnd);
        if (o.profile_button) {
            DEV_BROADCAST_DEVICEINTERFACE_W filter{};
            filter.dbcc_size = sizeof(filter);
            filter.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
            HidD_GetHidGuid(&filter.dbcc_classguid);
            hid_notify = RegisterDeviceNotificationW(hwnd, &filter, DEVICE_NOTIFY_WINDOW_HANDLE);
        }
        start_sources();
    }

    void recover_listener() {
        if (stopping || suspended || restart_pending)
            return;
        if (worker.joinable() && WaitForSingleObject(worker.native_handle(), 0) == WAIT_OBJECT_0)
            finish_listener();
        start_listener();
    }

    void session_changed(SessionChange change) {
        if (stopping)
            return;
        if (change == SessionChange::Suspend && !suspended) {
            suspended = true;
            resume_seen = false;
            restart_pending = false;
            request_stop();
            locks.invalidate();
            touch.invalidate();
        } else if (change == SessionChange::Resume && !resume_seen) {
            resume_seen = true;
            if (!suspended)
                request_stop();
            suspended = false;
            locks.invalidate();
            touch.invalidate();
            if (worker.joinable())
                restart_pending = true;
            else
                start_sources();
        } else if (change == SessionChange::Unlock) {
            locks.invalidate();
            if (raw)
                locks.confirm(lock_keys_for_current_thread(), {});
            recover_listener();
            if (!suspended && options.touchpad && !pad)
                try {
                    pad = std::make_unique<TouchpadMonitor>(hwnd, base + 2);
                } catch (...) {
                    report("Touchpad WMI rebind failed");
                }
        }
    }

    bool process(UINT m, WPARAM w, LPARAM l) {
        auto sink = [this](const Event &e) { emit(e); };
        if (m == WM_DEVICECHANGE && w == DBT_DEVICEARRIVAL && l) {
            auto hdr = reinterpret_cast<const DEV_BROADCAST_HDR *>(l);
            if (hdr->dbch_devicetype == DBT_DEVTYP_DEVICEINTERFACE)
                recover_listener();
        }
        if (m == WM_INPUT && raw) {
            auto k = RawLockKeyMonitor::special_released(l);
            if (k) {
                switch (*k) {
                case SpecialKey::Predator:
                    emit(PredatorRequested{});
                    break;
                case SpecialKey::Caps:
                case SpecialKey::Num:
                    PostMessageW(hwnd, base + 5, 0, 0);
                    break;
                case SpecialKey::Microphone:
                    break;
                }
            }
            return false;
        } // host still calls DefWindowProc
        if (m == base) {
            if (mic && w <= 1)
                emit(MicChanged{w != 0});
            return true;
        }
        if (m == base + 1) {
            if (device) {
                mic.reset();
                try {
                    mic = std::make_unique<MicMuteMonitor>(hwnd, base);
                } catch (...) {
                    report("Microphone rebind failed");
                }
            }
            return true;
        }
        if (m == base + 2) {
            if (pad && w <= 1)
                touch.confirm(w != 0, sink);
            return true;
        }
        if (m == base + 3) {
            if (!suspended && !restart_pending && !stopping && w <= 4)
                emit(ProfileChanged{static_cast<Profile>(w)});
            return true;
        }
        if (m == base + 5) {
            if (raw)
                locks.confirm(lock_keys_for_current_thread(), sink);
            return true;
        }
        if (m == base + 4) {
            report(w == 1   ? "Profile blocked by power policy"
                   : w == 2 ? "Profile transaction failed"
                            : "Profile HID listener stopped");
            return true;
        }
        if (session) {
            return session->process(m, w, l, [&](SessionChange change) {
                session_changed(change);
                emit(SessionChanged{change});
            });
        }
        return false;
    }
};

Runtime::Runtime(HWND h, UINT b, ControllerCallbacks cb, Preferences p, RuntimeOptions o,
                 std::function<void(const char *)> err) {
    if (!IsWindow(h) || b < WM_APP || b > 0xbffa)
        throw std::invalid_argument("Invalid runtime window or message range");
    impl_ = std::make_unique<Impl>(h, b, std::move(cb), p, std::move(err));
    impl_->start(o);
}

Runtime::~Runtime() = default;

bool Runtime::process(UINT m, WPARAM w, LPARAM l) {
    return impl_->process(m, w, l);
}

std::optional<bool> Runtime::touchpad_state() const noexcept {
    return impl_->touch.state();
}

HANDLE Runtime::worker_handle() noexcept {
    return impl_->worker.joinable() ? impl_->worker.native_handle() : nullptr;
}

void Runtime::worker_finished() {
    if (impl_->worker.joinable() && WaitForSingleObject(impl_->worker.native_handle(), 0) == WAIT_OBJECT_0)
        impl_->listener_finished();
}

void Runtime::begin_stop() {
    impl_->begin_stop();
}

void Runtime::preferences(Preferences p) {
    impl_->controller.preferences(p);
}

void Runtime::profile_mask(unsigned mask) noexcept {
    if (valid_profile_mask(mask))
        impl_->mask.store(mask);
}
}
