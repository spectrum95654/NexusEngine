#pragma once
#include <array>
#include <cstdint>

namespace nexus {
using LedReport = std::array<std::uint8_t, 11>;
enum class LedTarget : std::uint8_t { Keyboard = 0x21, Button = 0x65, Lid = 0x83 };

struct LedColor {
    std::uint8_t r, g, b;
};

struct LedCaps {
    LedTarget target;
    unsigned zones;
    std::uint32_t modes;
};

LedReport led_select(LedTarget target);
LedCaps parse_led_caps(const LedReport &, LedTarget);
unsigned led_target_mask(const LedReport &);
unsigned led_target_bit(LedTarget);
bool led_target_available(unsigned mask, LedTarget);
// Logical modes. Direct is a software-only ID; both Direct and Static use wire ID 0x02.
// 0x06 (Operating Mode) is historical and deliberately not writable.
enum class LedEffect : std::uint8_t {
    Static = 2,
    Breathing = 4,
    Neon = 5,
    OperatingMode = 6,
    Wave = 7,
    Shifting = 8,
    Zoom = 9,
    Meteor = 10,
    Twinkling = 11,
    Direct = 12
};

struct LedSettings {
    LedTarget target;
    unsigned mask;
    LedEffect effect;
    unsigned brightness, speed, direction;
    LedColor color;
};

bool led_supports(const LedCaps &, LedEffect) noexcept;
LedReport led_effect(const LedSettings &);
// Encode actual hardware transmission, preserving saved static color when brightness is zero.
LedReport led_wire_effect(const LedSettings &, const LedCaps &);
}
