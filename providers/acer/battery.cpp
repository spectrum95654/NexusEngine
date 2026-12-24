#include "nexus/providers/acer/battery.hpp"
#include "nexus/core/platform.hpp"
#include "nexus/providers/acer/acer.hpp"
#include <stdexcept>
#include <setupapi.h>
#include <winioctl.h>
#include <poclass.h>
#include <vector>

namespace nexus {
BatteryLimit read_battery_limit() {
    OperationLock l;
    return acer::battery_limit();
}

void set_battery_limit(bool enabled) {
    OperationLock l;
    acer::battery_set_limit(enabled);
    Sleep(100);
    if (acer::battery_limit().limited() != enabled)
        throw std::runtime_error("Battery limit readback mismatch");
}
}

namespace nexus {
void set_battery_calibration(bool enabled) {
    OperationLock l;
    const auto before = acer::battery_limit();
    if (enabled) {
        if (battery_calibration_status(before) != CalibrationStatus::Inactive)
            throw std::runtime_error("Calibration unavailable or active");
    } else if (!calibration_cancel_allowed(before))
        throw std::runtime_error("Calibration not active");
    acer::battery_set_calibration(enabled);
    Sleep(100);
    if (battery_calibration_status(acer::battery_limit()) !=
        (enabled ? CalibrationStatus::Active : CalibrationStatus::Inactive))
        throw std::runtime_error("Calibration readback mismatch");
}
}

namespace nexus {
BatteryHealth read_battery_health() {
    OperationLock l;
    BatteryHealth result;
    auto stat = wmi::query(
        wmi::Lane::Platform, wmi::Namespace::Wmi,
        L"SELECT InstanceName, DesignedCapacity FROM BatteryStaticData WHERE Active = TRUE");
    if (stat.size() != 1)
        return result;
    try {
        auto full = wmi::query(
            wmi::Lane::Platform, wmi::Namespace::Wmi,
            L"SELECT InstanceName, FullChargedCapacity FROM BatteryFullChargedCapacity WHERE Active = TRUE");
        if (full.size() != 1 ||
            stat[0].text(L"InstanceName") != full[0].text(L"InstanceName"))
            return result;
        auto d = stat[0].number(L"DesignedCapacity"),
             f = full[0].number(L"FullChargedCapacity");
        if (!d || !f || d >= 0xffffffffULL || f >= 0xffffffffULL)
            return result;
        result.designed_mwh = d;
        result.full_mwh = f;
        result.health_percent = 100.0 * static_cast<double>(f) / static_cast<double>(d);
    } catch (const std::exception &) {}
    return result;
}
}

namespace nexus {
namespace {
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

BatteryTelemetry read_native_battery_telemetry(bool include_temperature) {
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

BatteryTelemetry read_battery_telemetry(bool include_temperature) {
    OperationLock lock;
    BatteryTelemetry result = read_native_battery_telemetry(include_temperature);
    if (include_temperature && !result.temperature_c) {
        try {
            result.temperature_c = acer::battery_temperature();
        } catch (const std::exception &) { /* Optional telemetry; preserve native cycles. */
        }
    }
    return result;
}
}
