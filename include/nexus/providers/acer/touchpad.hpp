#pragma once
#include "nexus/providers/acer/events.hpp"
#include <optional>
#include "nexus/providers/acer/input_protocol.hpp"

namespace nexus {
// Historical registry value did not follow actual touchpad toggles. Reference only.
std::optional<bool> touchpad_registry_reference();

// Combine independently observed software and firmware states, never infer a successful
// physical unlock from a software-only write.
inline std::optional<bool> effective_touchpad(std::optional<bool> windows,
                                              std::optional<bool> physical) noexcept {
    if (windows && !*windows)
        return false;
    return physical ? physical : windows;
}

// Accepts only an independently confirmed physical state, never toggles on a guess.
class TouchpadState {
    std::optional<bool> state_;

public:
    void invalidate() noexcept {
        state_.reset();
    }

    std::optional<bool> state() const noexcept {
        return state_;
    }

    bool confirm(bool enabled, const EventSink &sink) {
        auto before = state_;
        state_ = enabled;
        if ((before && *before == enabled) || !sink)
            return false;
        sink(TouchpadChanged{enabled});
        return true;
    }
};
}

#ifdef _WIN32
#include <windows.h>
#include <memory>

namespace nexus {
// Native Windows Precision Touchpad switch. The physical APGeEvent remains separate.
std::optional<bool> windows_touchpad_enabled() noexcept;

// Asynchronous WMI subscription; sends confirmed ON/OFF as wParam, no polling.
class TouchpadMonitor {
    struct Impl;
    std::unique_ptr<Impl> impl_;

public:
    TouchpadMonitor(HWND receiver, UINT message);
    ~TouchpadMonitor();
    TouchpadMonitor(const TouchpadMonitor &) = delete;
    TouchpadMonitor &operator=(const TouchpadMonitor &) = delete;
};
}
#endif
