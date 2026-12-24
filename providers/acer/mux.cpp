#include "nexus/providers/acer/mux.hpp"
#include "nexus/providers/acer/graphics.hpp"
#include "nexus/core/platform.hpp"
#include "nexus/providers/acer/acer.hpp"
#include <stdexcept>

namespace nexus {
namespace {
MuxState read() {
    auto c = acer::gaming(wmi::Lane::Platform, L"GetGamingMiscSetting", 9);
    auto m = acer::gaming(wmi::Lane::Platform, L"GetGamingMiscSetting", 2);
    return {decode_mux(m), static_cast<unsigned>((c >> 8) & 255)};
}
}

MuxState read_mux() {
    OperationLock l;
    return read();
}

void set_mux(MuxMode m) {
    auto cmd = mux_command(m);
    OperationLock l;
    auto s = read();
    if (s.capabilities != 7)
        throw std::runtime_error("Unexpected MUX capabilities");
    if (s.configured == m)
        return;
    if (m == MuxMode::Nvidia && !nvidia_available_for_mux())
        throw std::runtime_error("NVIDIA unavailable");
    acer::gaming(wmi::Lane::Platform, L"SetGamingMiscSetting", cmd, true);
    Sleep(100);
    if (decode_mux(acer::gaming(wmi::Lane::Platform, L"GetGamingMiscSetting", 2)) != m)
        throw std::runtime_error("MUX readback mismatch; inspect before reboot");
}
}
