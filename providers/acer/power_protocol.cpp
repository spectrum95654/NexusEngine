#include "nexus/providers/acer/power_protocol.hpp"

namespace nexus {
Report ac_status_request() {
    Report r{};
    r[0] = 0xa0;
    r[2] = 0xa0;
    r[5] = 3;
    return r;
}

std::optional<uint8_t> parse_ac_status(const Report &r) {
    if (r[0] != 0xa0 || r[1] != 0 || r[2] != 0xe0 || r[3] != 0 || r[4] != 0 || r[5] != 3 || r[6] != 0xff)
        return {};
    return r[7];
}

const wchar_t *power_source_name(PowerSource v) {
    switch (v) {
    case PowerSource::AC:
        return L"Cargador CA";
    case PowerSource::Battery:
        return L"Batería";
    case PowerSource::UsbPd:
        return L"USB-C PD";
    }
    return L"—";
}
}
