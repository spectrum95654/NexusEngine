#include "nexus/providers/hp/fn_model.hpp"
#include "nexus/services/power_source.hpp"

using nexus::hp::decode_fn;
using nexus::hp::FnKey;
static_assert(decode_fn(0x01, 0xff, 2) == FnKey::Open);
static_assert(decode_fn(0x6e, 0xff, 2) == FnKey::Projection);
static_assert(decode_fn(0x09, 0xff, 2) == FnKey::Battery);
static_assert(decode_fn(0x12, 0xff, 2) == FnKey::BrightnessDown);
static_assert(decode_fn(0x17, 0xff, 2) == FnKey::BrightnessUp);
static_assert(decode_fn(0x33, 0xff, 2) == FnKey::Als);
static_assert(!decode_fn(0x33, 0x41, 2));
static_assert(!decode_fn(0x33, 0xff, 0));
static_assert(nexus::hp::next_brightness(99, 2) == 100);
static_assert(nexus::hp::next_brightness(1, -2) == 0);

constexpr bool transitions() {
    nexus::power::PowerSourceTracker t;
    if (t.observe(255, 50) || t.observe(1, 50) || t.observe(1, 51))
        return false; // unknown, baseline, percentage only
    const auto off = t.observe(0, 51);
    if (!off || off->connected || off->percent != 51 || t.observe(0, 50))
        return false;
    const auto on = t.observe(1, 50);
    return on && on->connected && !t.observe(0, 255);
}
static_assert(transitions());

int main() {}
