#include "nexus/providers/acer/battery.hpp"
#include "nexus/core/platform.hpp"
#include "nexus/providers/acer/acer.hpp"
#include <stdexcept>
#include <nexus/services/windows_battery.hpp>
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
BatteryTelemetry read_battery_telemetry(bool include_temperature) {
    OperationLock lock;
    auto native=battery::read_native_battery_telemetry(include_temperature);
    BatteryTelemetry result{};
    result.cycles=native.cycles;
    result.temperature_c=native.temperature_c;
    result.designed_mwh=native.designed_mwh;
    result.full_mwh=native.full_mwh;
    result.remaining_mwh=native.remaining_mwh;
    result.voltage_mv=native.voltage_mv;
    result.rate_mw=native.rate_mw;
    result.ac_online=native.ac_online;
    result.manufacturer=std::move(native.manufacturer);
    if(native.flow)result.flow=static_cast<BatteryFlow>(*native.flow);
    if (include_temperature && !result.temperature_c) {
        try {
            result.temperature_c = acer::battery_temperature();
        } catch (const std::exception &) { /* Optional telemetry; preserve native cycles. */
        }
    }
    return result;
}
}
