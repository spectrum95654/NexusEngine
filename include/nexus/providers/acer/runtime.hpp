#pragma once
#include "nexus/providers/acer/controller.hpp"
#include <windows.h>
#include <memory>
#include <optional>

namespace nexus {
struct RuntimeOptions {
    bool profile_button =
        false; // opt-in: physical press writes an allowed profile for recognized power source
    bool raw_keyboard = true, microphone = true, touchpad = true, session = true;
    unsigned profile_mask = 0x1f;
};

// Host supplies an existing HWND, COM session and message pump. No GUI or service created.
// Must be destroyed on its owner thread before the HWND. WM_APP range is reserved for this runtime.
class Runtime {
    struct Impl;
    std::unique_ptr<Impl> impl_;

public:
    Runtime(HWND receiver, UINT message_base, ControllerCallbacks callbacks, Preferences preferences = {},
            RuntimeOptions options = {}, std::function<void(const char *)> error = {});
    ~Runtime();
    Runtime(const Runtime &) = delete;
    Runtime &operator=(const Runtime &) = delete;
    bool process(UINT message, WPARAM w, LPARAM l);
    std::optional<bool> touchpad_state() const noexcept;
    // Owner waits on this handle alongside its messages; reap only after it signals.
    HANDLE worker_handle() noexcept;
    void worker_finished();
    void begin_stop();
    void preferences(Preferences p);
    void profile_mask(unsigned mask) noexcept;
};
}
