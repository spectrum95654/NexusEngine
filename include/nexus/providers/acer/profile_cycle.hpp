#pragma once
#include "nexus/providers/acer/power_protocol.hpp"

namespace nexus {
// Profile order observed on AC.
struct ProfileTransition {
    Profile before, after;
};

constexpr std::optional<Profile> next_ac_profile(Profile current) noexcept {
    switch (current) {
    case Profile::Balanced:
        return Profile::Performance;
    case Profile::Performance:
        return Profile::Turbo;
    case Profile::Turbo:
        return Profile::Eco;
    case Profile::Eco:
        return Profile::Quiet;
    case Profile::Quiet:
        return Profile::Balanced;
    }
    return std::nullopt;
}

// Single policy for all callers; no minimum battery percentage.
constexpr bool profile_available(Profile p, PowerSource source) noexcept {
    return static_cast<unsigned>(p) < 5 &&
           (source == PowerSource::AC || p == Profile::Eco || p == Profile::Balanced);
}

constexpr unsigned all_profiles_mask = 0x1f;

constexpr unsigned profile_bit(Profile p) noexcept {
    return static_cast<unsigned>(p) < 5 ? 1u << static_cast<unsigned>(p) : 0u;
}

constexpr bool valid_profile_mask(unsigned mask) noexcept {
    return mask != 0 && (mask & ~all_profiles_mask) == 0;
}

constexpr unsigned available_profiles(PowerSource source) noexcept {
    return source == PowerSource::AC ? all_profiles_mask
                                     : profile_bit(Profile::Eco) | profile_bit(Profile::Balanced);
}

constexpr unsigned default_eco_threshold = 60;

constexpr bool valid_eco_threshold(unsigned n) noexcept {
    return n <= 100;
}

// Zero disables automatic Eco; an unavailable profile still falls back to Balanced.
// Do not restore Balanced automatically above the threshold or when AC returns.
constexpr std::optional<Profile> automatic_profile(Profile current, PowerSource source, unsigned battery,
                                                   unsigned threshold) noexcept {
    if (source == PowerSource::AC)
        return {};
    const auto target = (battery <= 100 && battery < threshold) ? Profile::Eco
                        : profile_available(current, source)    ? current
                                                                : Profile::Balanced;
    return target == current ? std::nullopt : std::optional<Profile>{target};
}

constexpr std::optional<Profile> next_available_profile(Profile current, PowerSource source,
                                                        unsigned mask = all_profiles_mask) noexcept {
    if (!valid_profile_mask(mask))
        return {};
    auto candidate = next_ac_profile(current);
    for (unsigned n = 0; n < 4 && candidate; ++n) {
        if (*candidate == current)
            return {};
        if ((mask & profile_bit(*candidate)) && profile_available(*candidate, source))
            return candidate;
        candidate = next_ac_profile(*candidate);
    }
    return {};
}
}
