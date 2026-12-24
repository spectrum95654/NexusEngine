#pragma once
#include "nexus/providers/hp/fn_model.hpp"
#include <optional>

// Eventos de teclas independientes del fabricante.
namespace nexus::input {
enum class HardwareKey {
    OpenApplication, BrightnessUp, BrightnessDown, VolumeUp, VolumeDown, TouchpadToggle,
    AirplaneModeToggle, Projection, KeyboardBacklight, BatteryMode, AmbientLightToggle
};

// Decodificador del HP EliteBook 8460p; no aplicar a otros modelos.
constexpr std::optional<HardwareKey> decode_hp_8460p(unsigned make, unsigned vkey, unsigned flags) noexcept {
    const auto key = nexus::hp::decode_fn(make, vkey, flags);
    if (!key)
        return std::nullopt;
    switch (*key) {
    case nexus::hp::FnKey::Open:
        return HardwareKey::OpenApplication;
    case nexus::hp::FnKey::Projection:
        return HardwareKey::Projection;
    case nexus::hp::FnKey::Battery:
        return HardwareKey::BatteryMode;
    case nexus::hp::FnKey::BrightnessDown:
        return HardwareKey::BrightnessDown;
    case nexus::hp::FnKey::BrightnessUp:
        return HardwareKey::BrightnessUp;
    case nexus::hp::FnKey::Als:
        return HardwareKey::AmbientLightToggle;
    }
    return std::nullopt;
}
}
