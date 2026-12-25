#pragma once
#include <string>
#include <vector>

// Internal panel brightness through WmiMonitorBrightness (driver dependent).
// Shared by the Controls slider (Acer) and Fn+F9/F10 (HP).
namespace nexus::brightness {
struct BrightnessTarget {
    std::wstring instance, path;
    std::vector<unsigned> levels;
    int current = -1;
};

BrightnessTarget discover_brightness();
// Returns the applied level, or -1. Snaps to the nearest supported level.
int write_brightness(const BrightnessTarget &target, unsigned requested);
// Adds delta percentage points and returns the applied level, or -1. Always
// advances in the requested direction on panels with coarse level tables.
int step_brightness(int delta);
// Reuse the panel and last applied level only during one held key.
int step_brightness(BrightnessTarget &target, int delta);
}
