#include "nexus/devices/protocols.hpp"
#include "nexus/providers/acer/input_protocol.hpp"

namespace nexus {
namespace {
bool prefix(std::wstring_view s, std::wstring_view p) noexcept {
    if (s.size() < p.size())
        return false;
    for (size_t i = 0; i < p.size(); ++i) {
        auto c = s[i];
        if (c >= L'a' && c <= L'z')
            c -= 32;
        if (c != p[i])
            return false;
    }
    return true;
}
}

std::optional<SpecialKey> decode_special_key(std::wstring_view device, unsigned scan, unsigned vk,
                                             unsigned flags) noexcept {
    if (!prefix(device, L"\\\\?\\ACPI#10251749#") || !(flags & 1) || (flags & ~3u))
        return {};
    if (flags == 1) {
        if (scan == 0x3a && vk == 0x14)
            return SpecialKey::Caps;
        if (scan == 0x45 && vk == 0x90)
            return SpecialKey::Num;
        if (scan == 0x66 && vk == 0x7e)
            return SpecialKey::Microphone;
    }
    if (flags == 3 && scan == 0x75 && vk == 0xff)
        return SpecialKey::Predator;
    return {};
}

std::optional<bool> decode_touchpad_event(std::wstring_view instance, const uint8_t *b, size_t n) noexcept {
    if (instance != nexus::devices::acer_touchpad || !b || n != 8 || b[0] != 1 || b[1] != 0x82 ||
        (b[2] != 0 && b[2] != 2))
        return {};
    for (size_t i = 3; i < 8; ++i)
        if (b[i])
            return {};
    return b[2] == 2;
}
}
