#pragma once
#include <windows.h>

namespace nexus::power {
inline constexpr GUID acdc_power_source = {
    0x5d3e9a59, 0xe9D5, 0x4b00, {0xa6, 0xbd, 0xff, 0x34, 0xff, 0x51, 0x65, 0x48}};
inline constexpr GUID battery_percentage_remaining = {
    0xa7ad8041, 0xb45a, 0x4cae, {0x87, 0xa3, 0xee, 0xcb, 0xb4, 0x68, 0xa9, 0xe1}};

// One registration of both settings for a host window.
class PowerNotifications {
    HPOWERNOTIFY source_{}, percent_{};

public:
    PowerNotifications() = default;
    PowerNotifications(const PowerNotifications &) = delete;
    PowerNotifications &operator=(const PowerNotifications &) = delete;

    ~PowerNotifications() {
        reset();
    }

    void start(HWND window) noexcept {
        if (!source_)
            source_ = RegisterPowerSettingNotification(window, &acdc_power_source, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (!percent_)
            percent_ = RegisterPowerSettingNotification(window, &battery_percentage_remaining,
                                                        DEVICE_NOTIFY_WINDOW_HANDLE);
    }

    void reset() noexcept {
        if (source_)
            UnregisterPowerSettingNotification(source_);
        if (percent_)
            UnregisterPowerSettingNotification(percent_);
        source_ = percent_ = nullptr;
    }
};

// True for WM_POWERBROADCAST payloads about power source or charge.
inline bool is_power_change(WPARAM w, LPARAM l) noexcept {
    if (w == PBT_APMPOWERSTATUSCHANGE)
        return true;
    if (w != PBT_POWERSETTINGCHANGE || !l)
        return false;
    const auto *data = reinterpret_cast<const POWERBROADCAST_SETTING *>(l);
    return IsEqualGUID(data->PowerSetting, acdc_power_source) ||
           IsEqualGUID(data->PowerSetting, battery_percentage_remaining);
}
}
