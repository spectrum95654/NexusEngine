#pragma once
#include "nexus/providers/acer/events.hpp"
#include "nexus/providers/acer/osd_protocol.hpp"
#include "nexus/providers/acer/config.hpp"

namespace nexus {
struct ControllerCallbacks {
    std::function<void(OsdState)> show_osd;
    std::function<void()> activate;
    std::function<void(SessionChange)> session;
};

// Call from host event loop with confirmed states. Never writes hardware.
class Controller {
    Preferences prefs_;
    ControllerCallbacks callbacks_;

public:
    explicit Controller(Preferences = {}, ControllerCallbacks = {});

    void preferences(Preferences p) noexcept {
        prefs_ = p;
    }

    bool handle(const Event &) const;
};
}
