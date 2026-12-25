#pragma once
#include <windows.h>
#include <setupapi.h>
#include <winioctl.h>
#include <poclass.h>
#include <vector>
#include <optional>
#include <string>
#include <limits>
#include <cstdint>
namespace nexus::battery {
enum class BatteryFlow { Idle, Charging, Discharging };

struct BatteryTelemetry {
    std::optional<uint32_t> cycles;
    std::optional<double> temperature_c;
    std::optional<uint32_t> designed_mwh, full_mwh, remaining_mwh, voltage_mv;
    std::optional<int32_t> rate_mw;
    std::optional<BatteryFlow> flow;
    std::optional<bool> ac_online;
    std::wstring manufacturer;
};

inline std::optional<uint32_t> battery_capacity(uint32_t raw, bool absolute) noexcept {
    if (!absolute || raw == 0xffffffffu)
        return std::nullopt;
    return raw;
}

inline std::optional<uint32_t> battery_voltage(uint32_t raw) noexcept {
    if (!raw || raw == 0xffffffffu)
        return std::nullopt;
    return raw;
}

inline std::optional<int32_t> battery_rate(int32_t raw, bool absolute) noexcept {
    if (!absolute || raw == (std::numeric_limits<int32_t>::min)())
        return std::nullopt;
    return raw;
}

inline std::optional<double> battery_current_a(const BatteryTelemetry &b) noexcept {
    if (!b.rate_mw || !b.voltage_mv || !*b.voltage_mv)
        return std::nullopt;
    return static_cast<double>(*b.rate_mw) / static_cast<double>(*b.voltage_mv);
}

inline std::optional<double> battery_charge_percent(const BatteryTelemetry &b) noexcept {
    if (!b.remaining_mwh || !b.full_mwh || !*b.full_mwh || *b.remaining_mwh > *b.full_mwh)
        return std::nullopt;
    return 100.0 * static_cast<double>(*b.remaining_mwh) / static_cast<double>(*b.full_mwh);
}

inline std::optional<uint32_t> battery_cycle_count(uint32_t raw) noexcept {
    if (raw == 0 || raw == 0xffffffffu)
        return std::nullopt;
    return raw;
}

inline std::optional<double> battery_temperature_c(uint64_t raw) noexcept {
    if (raw < 1732u || raw > 3732u)
        return std::nullopt;
    return static_cast<double>(raw) / 10.0 - 273.15;
}

constexpr GUID battery_interface = {
    0x72631e54, 0x78a4, 0x11d0, {0xbc, 0xf7, 0x00, 0xaa, 0x00, 0xb7, 0xb3, 0x2a}};

struct BatteryDevices {
    HDEVINFO h;

    ~BatteryDevices() {
        if (h != INVALID_HANDLE_VALUE)
            SetupDiDestroyDeviceInfoList(h);
    }
};

struct BatteryHandle {
    HANDLE h;

    ~BatteryHandle() {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
};

template <class Input, class Output> bool battery_query(HANDLE h, DWORD code, Input &in, Output &out) {
    DWORD bytes = 0;
    return DeviceIoControl(h, code, &in, static_cast<DWORD>(sizeof(in)), &out,
                           static_cast<DWORD>(sizeof(out)), &bytes, nullptr) &&
           bytes == sizeof(out);
}

inline BatteryTelemetry read_native_battery_telemetry(bool include_temperature) {
    BatteryTelemetry result;
    unsigned internal = 0;
    BatteryDevices dev{
        SetupDiGetClassDevsW(&battery_interface, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)};
    if (dev.h == INVALID_HANDLE_VALUE)
        return result;
    for (DWORD i = 0;; ++i) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        if (!SetupDiEnumDeviceInterfaces(dev.h, nullptr, &battery_interface, i, &iface)) {
            if (GetLastError() != ERROR_NO_MORE_ITEMS)
                return {};
            break;
        }
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(dev.h, &iface, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W) || size > 65536)
            return {};
        std::vector<unsigned char> storage(size);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(storage.data());
        detail->cbSize = sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(dev.h, &iface, detail, size, nullptr, nullptr))
            return {};
        BatteryHandle handle{CreateFileW(detail->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (handle.h == INVALID_HANDLE_VALUE)
            continue;
        ULONG wait = 0, tag = 0;
        if (!battery_query(handle.h, IOCTL_BATTERY_QUERY_TAG, wait, tag) || !tag)
            continue;
        BATTERY_QUERY_INFORMATION query{};
        query.BatteryTag = tag;
        query.InformationLevel = BatteryInformation;
        BATTERY_INFORMATION info{};
        if (!battery_query(handle.h, IOCTL_BATTERY_QUERY_INFORMATION, query, info))
            continue;
        if (!(info.Capabilities & BATTERY_SYSTEM_BATTERY) || (info.Capabilities & BATTERY_IS_SHORT_TERM))
            continue;
        if (++internal != 1)
            return {};
        result.cycles = battery_cycle_count(info.CycleCount);
        const bool absolute = (info.Capabilities & BATTERY_CAPACITY_RELATIVE) == 0;
        result.designed_mwh = battery_capacity(info.DesignedCapacity, absolute);
        result.full_mwh = battery_capacity(info.FullChargedCapacity, absolute);
        BATTERY_WAIT_STATUS wait_status{};
        wait_status.BatteryTag = tag;
        wait_status.Timeout = 0;
        BATTERY_STATUS status{};
        if (battery_query(handle.h, IOCTL_BATTERY_QUERY_STATUS, wait_status, status)) {
            result.remaining_mwh = battery_capacity(status.Capacity, absolute);
            result.voltage_mv = battery_voltage(status.Voltage);
            result.rate_mw = battery_rate(status.Rate, absolute);
            result.ac_online = (status.PowerState & BATTERY_POWER_ON_LINE) != 0;
            const bool charge = (status.PowerState & BATTERY_CHARGING) != 0,
                       discharge = (status.PowerState & BATTERY_DISCHARGING) != 0;
            if (!(charge && discharge))
                result.flow = charge      ? BatteryFlow::Charging
                              : discharge ? BatteryFlow::Discharging
                                          : BatteryFlow::Idle;
        }
        query.InformationLevel = BatteryManufactureName;
        wchar_t maker[128]{};
        DWORD written = 0;
        if (DeviceIoControl(handle.h, IOCTL_BATTERY_QUERY_INFORMATION, &query, sizeof(query), maker,
                            sizeof(maker), &written, nullptr) &&
            written >= sizeof(wchar_t) && written <= sizeof(maker) && written % sizeof(wchar_t) == 0 &&
            maker[written / sizeof(wchar_t) - 1] == L'\0')
            result.manufacturer = maker;
        if (include_temperature) {
            query.InformationLevel = BatteryTemperature;
            ULONG raw = 0;
            if (battery_query(handle.h, IOCTL_BATTERY_QUERY_INFORMATION, query, raw))
                result.temperature_c = battery_temperature_c(raw);
        }
    }
    return result;
}
}
