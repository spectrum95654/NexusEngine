#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <string_view>

namespace spatial_audio {
// Exact byte layouts observed in the x64 continuity record; never cast unaligned descriptors.
using GuidBytes = std::array<std::uint8_t, 16>;
using Settings = std::array<std::uint8_t, 72>;
using Descriptor = std::array<std::uint8_t, 834>;
static_assert(sizeof(Settings) == 72 && sizeof(Descriptor) == 834);
inline constexpr GuidBytes none{};
// GUID b53d940c-b846-4831-9f76-d102b9b725a0 in Windows memory order.
inline constexpr GuidBytes sonic{0x0c, 0x94, 0x3d, 0xb5, 0x46, 0xb8, 0x31, 0x48,
                                 0x9f, 0x76, 0xd1, 0x02, 0xb9, 0xb7, 0x25, 0xa0};

template <class B> inline std::uint32_t word(const B &b, std::size_t offset) noexcept {
    std::uint32_t n{};
    std::memcpy(&n, b.data() + offset, 4);
    return n;
}

template <class B> inline GuidBytes guid(const B &b, std::size_t offset) noexcept {
    GuidBytes g{};
    std::memcpy(g.data(), b.data() + offset, 16);
    return g;
}

inline void put(Settings &b, std::size_t offset, std::uint32_t n) noexcept {
    std::memcpy(b.data() + offset, &n, 4);
}

inline void put(Settings &b, std::size_t offset, const GuidBytes &g) noexcept {
    std::memcpy(b.data() + offset, g.data(), 16);
}

inline bool eligible(const Descriptor &d) noexcept {
    return word(d, 0x310) == 1 && word(d, 0x314) != 0 && guid(d, 0x300) != none;
}

inline bool simple_active(const Settings &s, const GuidBytes &selected) noexcept {
    return word(s, 0) == 1 && word(s, 64) == 0 && selected != none && guid(s, 12) == selected &&
           guid(s, 28) == selected;
}

inline bool simple_off(const Settings &s, const GuidBytes &selected) noexcept {
    return word(s, 0) == 0 && word(s, 64) == 0 && selected == none && guid(s, 12) == none &&
           guid(s, 28) == none;
}

// Compare dynamic endpoint identities, not a machine-specific whitelist.
inline bool same_endpoint(std::wstring_view bound, std::wstring_view captured) noexcept {
    return !bound.empty() && bound == captured;
}

inline bool writable_state(const Settings &s, const GuidBytes &selected, bool selected_eligible,
                           bool has_eligible_format) noexcept {
    return has_eligible_format &&
           ((simple_active(s, selected) && selected_eligible) || simple_off(s, selected));
}

inline Settings activate(Settings s, const Descriptor &d) noexcept {
    put(s, 0, 1);
    put(s, 4, word(d, 0x314));
    put(s, 8, 1);
    put(s, 12, guid(d, 0x300));
    put(s, 28, guid(d, 0x300));
    put(s, 60, 1);
    put(s, 68, word(d, 0x318) != 0 ? 1u : 0u);
    return s;
}

inline Settings deactivate(Settings s) noexcept {
    put(s, 0, 0);
    put(s, 12, none);
    put(s, 68, 0);
    return s;
}

// A transition always starts from fresh settings, including the normalized OFF state.
// The descriptor must come from the current endpoint, not a hard-coded GUID list.
inline bool plan_transition(const Settings &before, const GuidBytes &selected, const GuidBytes &target,
                            const Descriptor *descriptor, Settings &desired) noexcept {
    if (target == selected || (!simple_active(before, selected) && !simple_off(before, selected)))
        return false;
    if (target == none) {
        if (!simple_active(before, selected))
            return false;
        desired = deactivate(before);
        return true;
    }
    if (!descriptor || !eligible(*descriptor) || guid(*descriptor, 0x300) != target)
        return false;
    desired = activate(before, *descriptor);
    return true;
}
}
