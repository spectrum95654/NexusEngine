#include "nexus/providers/acer/lighting_protocol.hpp"
#include <stdexcept>

namespace nexus {
static unsigned allowed(LedTarget t) {
    switch (t) {
    case LedTarget::Keyboard:
        return 15;
    case LedTarget::Button:
    case LedTarget::Lid:
        return 1;
    }
    throw std::invalid_argument("Invalid LED target");
}

LedReport led_select(LedTarget t) {
    allowed(t);
    return {0xa2, static_cast<std::uint8_t>(t)};
}

unsigned led_target_mask(const LedReport &r) {
    if (r[0] != 0xa1 || r[1] < 1 || r[1] > 3)
        throw std::runtime_error("Unexpected A1 target list");
    unsigned seen = 0;
    for (unsigned i = 2; i < 2u + r[1]; ++i) {
        unsigned bit = r[i] == 0x21 ? 1 : r[i] == 0x65 ? 2 : r[i] == 0x83 ? 4 : 0;
        if (!bit || (seen & bit))
            throw std::runtime_error("Unexpected or duplicate target");
        seen |= bit;
    }
    return seen;
}

unsigned led_target_bit(LedTarget t) {
    switch (t) {
    case LedTarget::Keyboard:
        return 1;
    case LedTarget::Button:
        return 2;
    case LedTarget::Lid:
        return 4;
    }
    throw std::invalid_argument("Invalid LED target");
}

bool led_target_available(unsigned mask, LedTarget t) {
    if (!mask || (mask & ~7u))
        throw std::invalid_argument("Invalid LED availability mask");
    return (mask & led_target_bit(t)) != 0;
}

LedCaps parse_led_caps(const LedReport &r, LedTarget t) {
    unsigned n = allowed(t) == 15 ? 4 : 1;
    if (r[0] != 0xa3 || r[1] != static_cast<std::uint8_t>(t) || r[4] != n)
        throw std::runtime_error("Unexpected A3 capabilities");
    std::uint32_t modes = 0;
    for (unsigned i = 0; i < 4; ++i)
        modes |= std::uint32_t(r[5 + i]) << (8 * i);
    return {t, n, modes};
}

bool led_supports(const LedCaps &c, LedEffect e) noexcept {
    unsigned n = e == LedEffect::Direct ? 2u : static_cast<unsigned>(e);
    return n >= 2 && n <= 11 && n != 3 && n != 6 && (c.target == LedTarget::Keyboard || n < 7) &&
           (c.modes & (1u << (n - 1))) != 0;
}

LedReport led_effect(const LedSettings &s) {
    const unsigned a = allowed(s.target), n = static_cast<unsigned>(s.effect);
    const bool direct = s.effect == LedEffect::Direct, stat = s.effect == LedEffect::Static;
    if (!s.mask || (s.mask & ~a) || s.brightness > 100 || s.direction > 1 ||
        (!direct && (n < 2 || n > 11 || n == 3 || n == 6)))
        throw std::invalid_argument("Invalid LED parameters");
    // Experimental: keyboard Static keeps its captured direction byte 02 but may address one zone.
    const bool static_zone =
        stat && s.target == LedTarget::Keyboard && (s.mask == 1 || s.mask == 2 || s.mask == 4 || s.mask == 8);
    if (!direct && !static_zone && s.mask != a)
        throw std::invalid_argument("Global effect requires entire target");
    if (s.target != LedTarget::Keyboard && !direct && n >= 7)
        throw std::invalid_argument("Effect not supported by single-zone target");
    if (direct || stat) {
        if (s.speed || s.direction)
            throw std::invalid_argument("Direct/Static require speed/direction zero");
    } else if (s.speed < 1 || s.speed > (s.target == LedTarget::Keyboard ? 9u : 5u))
        throw std::invalid_argument("Invalid effect speed");
    if (s.effect != LedEffect::Wave && s.direction)
        throw std::invalid_argument("Direction only supported by Wave");
    const auto direction =
        s.target == LedTarget::Keyboard && !direct && s.effect != LedEffect::Wave
            ? ((stat || s.effect == LedEffect::Breathing || s.effect == LedEffect::Neon) ? 2u : 0u)
            : s.direction;
    const auto mask = s.target == LedTarget::Keyboard || direct ? s.mask : 0u;
    // For the five unrecaptured keyboard effects, retain the previous RGB parameter.
    const bool colored = direct || stat ||
                         (s.target == LedTarget::Button && s.effect == LedEffect::Breathing) ||
                         (!direct && n >= 7);
    const auto color = colored ? s.color : LedColor{0, 0, 0};
    return {0xa4,
            static_cast<uint8_t>(s.target),
            static_cast<uint8_t>(direct ? 2 : n),
            static_cast<uint8_t>(s.brightness),
            static_cast<uint8_t>(s.speed),
            static_cast<uint8_t>(direction),
            color.r,
            color.g,
            color.b,
            static_cast<uint8_t>(mask),
            0};
}

LedReport led_wire_effect(const LedSettings &s, const LedCaps &caps) {
    auto r = led_effect(s);
    if (caps.target != s.target || caps.zones != (s.target == LedTarget::Keyboard ? 4u : 1u) ||
        !led_supports(caps, s.effect))
        throw std::runtime_error("Effect not advertised by firmware");
    if ((s.effect == LedEffect::Static || s.effect == LedEffect::Direct) && s.brightness == 0) {
        // Preserve established explicit-off behavior for the mode button, and never use off on individual keyboard zones.
        r[6] = r[7] = r[8] = 0;
        if (s.target == LedTarget::Button && (caps.modes & 1u)) {
            r[2] = 1;
            r[9] = 1;
        }
    }
    return r;
}
}
