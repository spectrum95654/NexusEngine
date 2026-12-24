#include "nexus/providers/acer/protocol.hpp"
#include <stdexcept>

namespace nexus {
Report profile_read() {
    Report r{};
    r[0] = 0xa0;
    r[2] = 0xa0;
    r[3] = 1;
    r[5] = 2;
    return r;
}

Report profile_write(Profile p) {
    if (static_cast<unsigned>(p) > 4)
        throw std::invalid_argument("profile");
    auto r = profile_read();
    r[5] = 1;
    r[6] = static_cast<uint8_t>(p);
    return r;
}

std::optional<Profile> parse_profile(const Report &r) {
    if (r[0] != 0xa0 || r[1] != 0 || r[2] != 0xe0 || r[3] != 1 || r[4] != 0 || r[5] > 4)
        return {};
    return static_cast<Profile>(r[5]);
}

const wchar_t *profile_name(Profile p) {
    static const wchar_t *n[] = {L"Turbo", L"Rendimiento", L"Equilibrado", L"Silencioso", L"Eco"};
    auto i = static_cast<unsigned>(p);
    return i < 5 ? n[i] : L"N/D";
}

std::optional<uint16_t> sensor_value(uint64_t raw, bool temp) {
    if (raw & 255)
        return {};
    auto v = static_cast<uint16_t>((raw >> 8) & 65535);
    if (temp && v == 0)
        return {};
    return v;
}
}
