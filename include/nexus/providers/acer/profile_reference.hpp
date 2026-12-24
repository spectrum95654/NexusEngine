#pragma once
#include "nexus/providers/acer/protocol.hpp"

namespace nexus {
// Experimental references only: PHN16-73 V1.28, conventional AC, AUTO, idle.
// CPU: HWiNFO V3/V4/V5. GPU: nvidia-smi V3/V4, not actual consumption.
struct ProfileReference {
    Profile profile;
    unsigned pl1_static_w, pl1_dynamic_w, pl2_static_w, pl2_dynamic_w;
    std::array<double, 4> gpu_current_limit_w;
    unsigned gpu_sample_count;

    constexpr double gpu_min_w() const noexcept {
        double v = gpu_current_limit_w[0];
        for (unsigned i = 1; i < gpu_sample_count; ++i)
            if (gpu_current_limit_w[i] < v)
                v = gpu_current_limit_w[i];
        return v;
    }

    constexpr double gpu_max_w() const noexcept {
        double v = gpu_current_limit_w[0];
        for (unsigned i = 1; i < gpu_sample_count; ++i)
            if (gpu_current_limit_w[i] > v)
                v = gpu_current_limit_w[i];
        return v;
    }
};

inline constexpr std::array<ProfileReference, 5> profile_references{
    {{Profile::Turbo, 130, 130, 160, 160, {140, 140, 0, 0}, 2},
     {Profile::Performance, 130, 105, 160, 160, {130, 130, 0, 0}, 2},
     {Profile::Balanced, 130, 80, 160, 160, {107.25, 107.81, 107.61, 106.49}, 4},
     {Profile::Quiet, 130, 55, 160, 160, {97.73, 93.61, 0, 0}, 2},
     {Profile::Eco, 130, 45, 160, 50, {90, 90, 0, 0}, 2}}};

constexpr const ProfileReference *profile_reference(Profile p) noexcept {
    auto i = static_cast<unsigned>(p);
    return i < profile_references.size() ? &profile_references[i] : nullptr;
}
}
