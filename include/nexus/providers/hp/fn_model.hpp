#pragma once
#include <optional>

// Decodificación de las teclas Fn del HP EliteBook 8460p (sin dependencias de Windows).
namespace nexus::hp {
enum class FnKey { Open, Projection, Battery, BrightnessDown, BrightnessUp, Als };

// Raw Input: las teclas Fn llegan con VKey 0xFF y la bandera E0 (bit 1).
// Los MakeCode son los del 8460p; no son universales.
constexpr std::optional<FnKey> decode_fn(unsigned make_code, unsigned vkey, unsigned flags) noexcept {
    if (vkey != 0xff || !(flags & 2u))
        return std::nullopt;
    switch (make_code) {
    case 0x01:
        return FnKey::Open; // Fn + Esc
    case 0x6e:
        return FnKey::Projection; // Fn + F4
    case 0x09:
        return FnKey::Battery; // Fn + F8
    case 0x12:
        return FnKey::BrightnessDown; // Fn + F9
    case 0x17:
        return FnKey::BrightnessUp; // Fn + F10
    case 0x33:
        return FnKey::Als; // Fn + F11
    default:
        return std::nullopt;
    }
}

constexpr int next_brightness(int level, int delta) noexcept {
    const int target = level + delta;
    return target < 0 ? 0 : target > 100 ? 100 : target;
}
} // namespace nexus::hp
