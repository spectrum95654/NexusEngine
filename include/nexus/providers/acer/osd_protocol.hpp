#pragma once
#include "nexus/providers/acer/protocol.hpp"

namespace nexus {
enum class OsdState {
    Turbo,
    Performance,
    Balanced,
    Quiet,
    Eco,
    CapsOn,
    CapsOff,
    NumOn,
    NumOff,
    MicMuted,
    MicActive,
    TouchpadOff,
    TouchpadOn
};
OsdState profile_osd(Profile);

// State is supplied by the host after the change is confirmed; never toggles hardware.
constexpr OsdState caps_osd(bool enabled) noexcept {
    return enabled ? OsdState::CapsOn : OsdState::CapsOff;
}

constexpr OsdState num_osd(bool enabled) noexcept {
    return enabled ? OsdState::NumOn : OsdState::NumOff;
}

constexpr OsdState microphone_osd(bool muted) noexcept {
    return muted ? OsdState::MicMuted : OsdState::MicActive;
}

constexpr OsdState touchpad_osd(bool enabled) noexcept {
    return enabled ? OsdState::TouchpadOn : OsdState::TouchpadOff;
}

// Prior conversation reference: 1 s and top 2%. Raw measurement not recovered.
inline constexpr unsigned osd_reference_duration_ms = 1000;
inline constexpr unsigned osd_proportional_margin = 0xffffffffu;

struct OsdPosition {
    int x, y;
};

constexpr OsdPosition osd_position(int left, int top, int width, int height, int image_width,
                                   unsigned margin = osd_proportional_margin) noexcept {
    return {left + (width - image_width) / 2,
            top + (margin == osd_proportional_margin ? height / 50 : static_cast<int>(margin))};
}
}
