#pragma once
#include <array>
#include <optional>
#include <string_view>

namespace cpu_power_model {
constexpr std::optional<unsigned> percent_text(std::wstring_view s) noexcept {
    if (s.empty() || s.size() > 3)
        return {};
    unsigned n = 0;
    for (auto c : s) {
        if (c < L'0' || c > L'9')
            return {};
        n = n * 10 + static_cast<unsigned>(c - L'0');
    }
    if (n > 100)
        return {};
    return n;
}

// Write every min/max pair in an order that cannot transiently invert bounds.
template <class Values>
constexpr std::array<unsigned, 26> order(const Values &before, const Values &desired) {
    std::array<unsigned, 26> out{};
    unsigned n = 0;
    for (unsigned base : {0u, 12u})
        for (unsigned j = 0; j < 4; ++j) {
            auto lo = base + j, hi = lo + 4;
            if (desired[lo] > before[hi]) {
                out[n++] = hi;
                out[n++] = lo;
            } else {
                out[n++] = lo;
                out[n++] = hi;
            }
        }
    for (unsigned i = 8; i < 12; ++i)
        out[n++] = i;
    for (unsigned i = 20; i < 26; ++i)
        out[n++] = i;
    return out;
}
}
