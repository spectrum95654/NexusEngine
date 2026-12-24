#pragma once
#include "nexus/providers/acer/protocol.hpp"
#include "nexus/providers/acer/profile_reference.hpp"
#include "nexus/providers/acer/profile_cycle.hpp"
#include <windows.h>

namespace nexus {
Profile get_profile();
bool set_profile(Profile p);

// Unified cycle for recognized sources. Returns no transition if no alternative is allowed.
struct ProfileStatus {
    Profile current;
    unsigned available;
    PowerSource source;
    uint8_t battery = 0xff;
};

ProfileStatus profile_status();
std::optional<ProfileTransition> apply_automatic_profile(unsigned threshold);
std::optional<ProfileTransition> cycle_profile(unsigned mask = all_profiles_mask);
}
