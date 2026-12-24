#include "nexus/providers/acer/sensors.hpp"
#include "nexus/providers/acer/protocol.hpp"
#include "nexus/core/platform.hpp"
#include "nexus/providers/acer/acer.hpp"

namespace nexus {
std::optional<uint16_t> read_sensor(SensorChannel channel, const std::atomic<bool> *active) {
    if (!sensor_read_allowed(active))
        return {};
    OperationLock lock;
    if (!sensor_read_allowed(active))
        return {};
    uint32_t selector = 0;
    bool temperature = false;
    switch (channel) {
    case SensorChannel::CpuTemperature:
        selector = 0x0101;
        temperature = true;
        break;
    case SensorChannel::CpuRpm:
        selector = 0x0201;
        break;
    case SensorChannel::GpuTemperature:
        selector = 0x0a01;
        temperature = true;
        break;
    case SensorChannel::GpuRpm:
        selector = 0x0601;
        break;
    case SensorChannel::SystemTemperature:
        selector = 0x0301;
        temperature = true;
        break;
    default:
        return {};
    }
    if (!sensor_read_allowed(active))
        return {};
    return sensor_value(acer::gaming(wmi::Lane::Sensors, L"GetGamingSysInfo", selector), temperature);
}

// Shared temperature-only batch for visible Performance; one reused WMI lane,
// no fan reads; GPU temperature comes from Acer WMI.
Sensors read_temperatures(bool gpu, const std::atomic<bool> *active) {
    Sensors out;
    if (!sensor_read_allowed(active))
        return out;
    OperationLock lock;
    if (!sensor_read_allowed(active))
        return out;
    auto get = [&](uint32_t selector) -> std::optional<uint16_t> {
        if (!sensor_read_allowed(active))
            return {};
        try {
            return sensor_value(acer::gaming(wmi::Lane::Sensors, L"GetGamingSysInfo", selector), true);
        } catch (...) {
            return {};
        }
    };
    out.cpu_c = get(0x0101);
    out.auxiliary_c = get(0x0301);
    if (gpu)
        out.gpu_c = get(0x0a01);
    return out;
}

Sensors read_sensors(bool gpu, bool aux, const std::atomic<bool> *active) {
    if (!sensor_read_allowed(active))
        return {};
    OperationLock lock;
    if (!sensor_read_allowed(active))
        return {};
    auto get = [&](uint32_t s, bool t) -> std::optional<uint16_t> {
        if (!sensor_read_allowed(active))
            return {};
        return sensor_value(acer::gaming(wmi::Lane::Sensors, L"GetGamingSysInfo", s), t);
    };
    Sensors out;
    out.cpu_c = get(0x0101, true);
    out.cpu_rpm = get(0x0201, false);
    out.gpu_rpm = get(0x0601, false);
    if (aux)
        out.auxiliary_c = get(0x0301, true);
    if (gpu)
        out.gpu_c = get(0x0a01, true);
    return out;
}
}
