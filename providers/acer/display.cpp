#include "nexus/providers/acer/display.hpp"
#include "nexus/providers/acer/config_protocol.hpp"
#include "nexus/providers/acer/acer.hpp"
#include "nexus/core/platform.hpp"
#include <stdexcept>

namespace nexus {
namespace {
bool read_post() {
    return decode_post_animation(acer::gaming(wmi::Lane::Platform, L"GetGamingMiscSetting", 0x06));
}

bool read() {
    return decode_overdrive(acer::gaming(wmi::Lane::Platform, L"GetGamingProfile", 0));
}
}

unsigned long long read_display_profile_raw() {
    OperationLock l;
    return acer::gaming(wmi::Lane::Platform, L"GetGamingProfile", 0);
}

bool read_windows_lock() {
    return decode_windows_lock(read_display_profile_raw());
}

unsigned long long set_windows_lock(bool blocked) {
    OperationLock l;
    auto read = [&] { return acer::gaming(wmi::Lane::Platform, L"GetGamingProfile", 0); };
    acer::gaming(wmi::Lane::Platform, L"SetGamingProfile", windows_lock_command(blocked), true);
    auto raw = read();
    if (decode_windows_lock(raw) != blocked)
        throw std::runtime_error("Windows key lock readback mismatch");
    return raw;
}

bool read_overdrive() {
    OperationLock l;
    return read();
}

void set_overdrive(bool b) {
    OperationLock l;
    acer::gaming(wmi::Lane::Platform, L"SetGamingProfile", overdrive_command(b), true);
    Sleep(100);
    if (read() != b)
        throw std::runtime_error("Overdrive readback mismatch");
}

bool read_post_animation() {
    OperationLock l;
    return read_post();
}

void set_post_animation(bool enabled) {
    OperationLock l;
    acer::gaming(wmi::Lane::Platform, L"SetGamingMiscSetting", post_animation_command(enabled), true);
    if (read_post() != enabled)
        throw std::runtime_error("POST animation readback mismatch");
}
}
