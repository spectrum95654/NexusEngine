#include "nexus/providers/acer/controller.hpp"
#include <type_traits>
#include <utility>

namespace nexus {
Controller::Controller(Preferences p, ControllerCallbacks c) : prefs_(p), callbacks_(std::move(c)) {}

bool Controller::handle(const Event &e) const {
    return std::visit(
        [&](const auto &v) -> bool {
            using T = std::decay_t<decltype(v)>;
            if constexpr (std::is_same_v<T, PredatorRequested>) {
                if (!callbacks_.activate)
                    return false;
                callbacks_.activate();
                return true;
            } else if constexpr (std::is_same_v<T, SessionChanged>) {
                if (!callbacks_.session)
                    return false;
                callbacks_.session(v.change);
                return true;
            } else {
                if (!prefs_.osd_enabled || !callbacks_.show_osd)
                    return false;
                if constexpr (std::is_same_v<T, CapsChanged>) {
                    if (!prefs_.osd_locks)
                        return false;
                    callbacks_.show_osd(caps_osd(v.enabled));
                } else if constexpr (std::is_same_v<T, NumChanged>) {
                    if (!prefs_.osd_locks)
                        return false;
                    callbacks_.show_osd(num_osd(v.enabled));
                } else if constexpr (std::is_same_v<T, MicChanged>) {
                    if (!prefs_.osd_mic)
                        return false;
                    callbacks_.show_osd(microphone_osd(v.muted));
                } else if constexpr (std::is_same_v<T, TouchpadChanged>) {
                    if (!prefs_.osd_touchpad)
                        return false;
                    callbacks_.show_osd(touchpad_osd(v.enabled));
                } else if constexpr (std::is_same_v<T, ProfileChanged>) {
                    if (!prefs_.osd_profiles)
                        return false;
                    callbacks_.show_osd(profile_osd(v.profile));
                }
                return true;
            }
        },
        e);
}
}
