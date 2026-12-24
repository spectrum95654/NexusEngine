#pragma once
#include "nexus/providers/acer/protocol.hpp"

namespace nexus {
enum class PowerSource { AC, Battery, UsbPd };
Report ac_status_request();
std::optional<uint8_t> parse_ac_status(const Report &);

// Windows offline is battery. Only corroborated EC 01 grants AC privileges.
// Online with EC 00 is PD without EC recognition; other invalid combinations
// are communication errors, not a fourth power source.
constexpr std::optional<PowerSource> confirmed_power_source(uint8_t hid_ac, uint8_t windows_ac) noexcept {
    if (windows_ac == 0 && (hid_ac == 0 || hid_ac == 1 || hid_ac == 4))
        return PowerSource::Battery;
    if (windows_ac == 1) {
        if (hid_ac == 1)
            return PowerSource::AC;
        if (hid_ac == 0 || hid_ac == 4)
            return PowerSource::UsbPd;
    }
    return {};
}

const wchar_t *power_source_name(PowerSource);
}
