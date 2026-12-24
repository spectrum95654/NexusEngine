#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string_view>

namespace nexus {
enum class SpecialKey { Caps, Num, Microphone, Predator };
// Raw Input flags: BREAK=1, E0=2, E1=4. Filter by the internal ACPI keyboard.
std::optional<SpecialKey> decode_special_key(std::wstring_view device, unsigned scan, unsigned vk,
                                             unsigned flags) noexcept;
std::optional<bool> decode_touchpad_event(std::wstring_view instance, const uint8_t *bytes,
                                          size_t size) noexcept;
}
