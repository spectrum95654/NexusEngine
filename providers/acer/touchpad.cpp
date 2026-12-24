#include "nexus/providers/acer/touchpad.hpp"
#include <windows.h>

namespace nexus {
std::optional<bool> windows_touchpad_enabled() noexcept {
    // Win11 24H2 SPI_GETTOUCHPADPARAMETERS, documented V1 layout (11 DWORDs).
    // Using the explicit fixed-width ABI keeps older SDKs compatible.
    struct Parameters {
        DWORD version, contacts, legacy, system_flags, settings_flags, sensitivity, speed, feedback, force,
            right_width, right_height;
    };

    static_assert(sizeof(Parameters) == 44);
    Parameters p{};
    p.version = 1;
    if (!SystemParametersInfoW(0x00AE, sizeof(p), &p, 0) || !(p.system_flags & 1u))
        return {};
    return (p.system_flags & 8u) != 0;
}

std::optional<bool> touchpad_registry_reference() {
    DWORD value = 0, n = sizeof(value);
    auto e = RegGetValueW(HKEY_CURRENT_USER,
                          L"Software\\Microsoft\\Windows\\CurrentVersion\\PrecisionTouchPad\\Status",
                          L"Enabled", RRF_RT_REG_DWORD, nullptr, &value, &n);
    if (e != ERROR_SUCCESS || value > 1)
        return {};
    return value == 1;
}
}

#include "nexus/core/wmi.hpp"
#include <algorithm>
#include <stdexcept>

namespace nexus {
struct TouchpadMonitor::Impl {
    wmi::Subscription subscription;
};

TouchpadMonitor::TouchpadMonitor(HWND h, UINT msg) {
    if (!IsWindow(h) || msg < WM_APP || msg > 0xbfff)
        throw std::invalid_argument("Invalid touchpad receiver");
    impl_ = std::make_unique<Impl>();
    impl_->subscription =
        wmi::subscribe(wmi::Namespace::Wmi, L"SELECT * FROM APGeEvent", [h, msg](const wmi::Object &event) {
            const auto instance = event.text(L"InstanceName");
            const auto *detail = event.bytes(L"EventDetail");
            if (!detail || detail->size() != 8)
                return;
            uint8_t b[8]{};
            std::copy(detail->begin(), detail->end(), b);
            if (const auto state = decode_touchpad_event(instance, b, 8))
                PostMessageW(h, msg, *state ? 1 : 0, 0);
        });
}

TouchpadMonitor::~TouchpadMonitor() = default;
}
