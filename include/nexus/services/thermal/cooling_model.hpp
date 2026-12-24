#pragma once
#include <optional>

namespace nexus::cooling {
enum class Mode { Auto, Maximum, Manual };

inline constexpr std::optional<Mode> mode(unsigned b) noexcept {
    switch (b) {
    case 0x41:
        return Mode::Auto;
    case 0x82:
        return Mode::Maximum;
    case 0x43:
    case 0xc1:
    case 0xc3:
        return Mode::Manual;
    default:
        return {};
    }
}

inline constexpr bool recognized(unsigned b) noexcept {
    return mode(b).has_value() || b == 0x42 || b == 0x81;
}

inline constexpr unsigned manual_mask(unsigned b) noexcept {
    return b == 0x43 ? 1 : b == 0xc1 ? 2 : b == 0xc3 ? 3 : 0;
}

inline constexpr bool percent(unsigned v) noexcept {
    return v <= 100;
}

struct Preferences {
    unsigned cpu = 100, gpu = 100, mask = 3;
};

constexpr bool valid(Preferences p) noexcept {
    return percent(p.cpu) && percent(p.gpu) && p.mask >= 1 && p.mask <= 3;
}

constexpr bool operator==(Preferences a, Preferences b) noexcept {
    return a.cpu == b.cpu && a.gpu == b.gpu && a.mask == b.mask;
}

struct Request {
    Mode mode;
    unsigned cpu = 100, gpu = 100;
    int channel = -1;
    unsigned mask = 3, expected = 0;
};

inline constexpr bool valid(Request r) noexcept {
    if (r.expected && !recognized(r.expected))
        return false;
    if (r.mode == Mode::Auto || r.mode == Mode::Maximum)
        return r.channel == -1;
    if (r.mode != Mode::Manual || !percent(r.cpu) || !percent(r.gpu) || r.mask < 1 || r.mask > 3 ||
        r.channel < -1 || r.channel > 1)
        return false;
    return r.channel < 0 ||
           ((r.mask & (1u << r.channel)) != 0 && (!r.expected || manual_mask(r.expected) == r.mask));
}

// Called only after the firmware has accepted an explicit manual edit.
constexpr Preferences remember(Preferences p, Request r) noexcept {
    if (r.mode != Mode::Manual || !valid(r))
        return p;
    if (r.mask & 1)
        p.cpu = r.cpu;
    if (r.mask & 2)
        p.gpu = r.gpu;
    p.mask = r.mask;
    return p;
}

inline constexpr bool dismiss_on_blur(bool cooling_selected, bool enabled) noexcept {
    return !cooling_selected || enabled;
}

inline constexpr bool monitor(bool selected, bool thermal_view, bool thermal_owned, bool minimized,
                              bool closing) noexcept {
    return selected && !thermal_view && !thermal_owned && !minimized && !closing;
}

inline constexpr bool thermal_exit_confirmed(bool running, unsigned status) noexcept {
    return !running && status == 0;
}
}
