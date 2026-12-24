#pragma once
#include <cstdint>

namespace energy_saver_model {
constexpr int preference(std::uint32_t v) noexcept {
    return v == 1 ? 1 : v == 2 ? 0 : -1;
}

constexpr std::uint32_t request(int s) noexcept {
    return s == 1 ? 1u : s == 0 ? 2u : 0u;
}

constexpr int next(int s) noexcept {
    return s == 0 ? 1 : s == 1 ? 0 : -1;
}

constexpr bool confirmed(int expected, int actual) noexcept {
    return expected >= 0 && expected <= 1 && expected == actual;
}

constexpr bool supported_build(std::uint32_t build) noexcept {
    return build >= 26100;
}

constexpr std::uint64_t wnf_name = 0x41C6013DA3BC3075ULL;
}
