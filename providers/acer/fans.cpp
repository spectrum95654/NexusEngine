#include "nexus/providers/acer/fans.hpp"
#include "nexus/providers/acer/acer.hpp"
#include "nexus/core/platform.hpp"
#include <stdexcept>

namespace nexus {
namespace {
uint64_t call(const wchar_t *m, uint64_t v, bool wr = false) {
    return acer::gaming(wmi::Lane::Cooling, m, v, wr);
}

uint16_t behavior() {
    return static_cast<uint16_t>(call(L"GetGamingFanBehavior", 9) >> 8);
}

uint16_t speed(unsigned channel) {
    return static_cast<uint16_t>(call(L"GetGamingFanSpeed", channel) >> 8);
}

bool manual(uint16_t b) {
    return b == 0x43 || b == 0xc1 || b == 0xc3;
}

FansState read(uint16_t b) {
    FansState state{b, 0xffff, 0xffff};
    if (manual(b)) {
        state.cpu_percent = speed(1);
        state.gpu_percent = speed(4);
    }
    return state;
}
}

FansState read_fans() {
    OperationLock lock;
    return read(behavior());
}

FansState configure_fans(uint16_t expected, unsigned mask, bool maximum, unsigned c, unsigned g,
                         int channel) {
    if (mask > 3 || c > 100 || g > 100 || channel < -1 || channel > 1 || (maximum && mask) ||
        (channel >= 0 && !(mask & (1u << channel))))
        throw std::invalid_argument("Fan request");
    OperationLock lock;
    const auto f = mask == 1 ? ManualFan::Cpu : mask == 2 ? ManualFan::Gpu : ManualFan::Both;
    const auto target = static_cast<uint16_t>(mask ? fan_manual_expected(f) : maximum ? 0x82 : 0x41);
    // One mode read protects against a change since the GUI was opened.
    uint16_t b = static_cast<uint16_t>(expected);
    bool attempted = false;
    auto mode = [&](uint64_t cmd, uint16_t wanted) {
        attempted = true;
        call(L"SetGamingFanBehavior", cmd, true);
        b = wanted;
    };
    auto set = [&](ManualFan fan, unsigned v) {
        attempted = true;
        call(L"SetGamingFanSpeed", fan_speed_command(fan, v), true);
    };
    try {
        if (!mask) {
            if (b != target) {
                if (target == 0x41)
                    mode(0x410009, 0x41);
                else {
                    if (b != 0x41) {
                        mode(0x410009, 0x41);
                        Sleep(100);
                    }
                    mode(0x820009, 0x82);
                }
            }
            return {b, 0xffff, 0xffff};
        }
        if (channel >= 0) {
            set(channel == 0 ? ManualFan::Cpu : ManualFan::Gpu, channel == 0 ? c : g);
        } else if (b != target) {
            if (b != 0x41) {
                mode(0x410009, 0x41);
                Sleep(100);
            }
            if (mask & 1u)
                set(ManualFan::Cpu, c);
            if (mask & 2u)
                set(ManualFan::Gpu, g);
            mode(fan_manual_command(f), target);
        }
        // WMI validates return status. Values are accepted requests, not RPM proof.
        return {b, static_cast<uint16_t>(c), static_cast<uint16_t>(g)};
    } catch (...) {
        if (attempted) {
            try {
                call(L"SetGamingFanBehavior", 0x410009, true);
            } catch (...) {
                throw std::runtime_error(
                    "Fan transaction failed; AUTO recovery not confirmed; restore AUTO immediately");
            }
        }
        throw;
    }
}
}
