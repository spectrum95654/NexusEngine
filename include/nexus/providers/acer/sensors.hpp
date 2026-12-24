#pragma once
#include <optional>
#include <atomic>
#include <cstdint>

namespace nexus {
struct Sensors {
    std::optional<uint16_t> cpu_c, gpu_c, cpu_rpm, gpu_rpm, auxiliary_c;
}; // A cancelled monitoring pass must not issue additional sensor requests.

inline bool sensor_read_allowed(const std::atomic<bool> *active = nullptr) noexcept {
    return !active || active->load(std::memory_order_acquire);
}
enum class SensorChannel : unsigned { CpuTemperature, CpuRpm, GpuTemperature, GpuRpm, SystemTemperature };

inline constexpr SensorChannel next_sensor(SensorChannel s) noexcept {
    return static_cast<SensorChannel>((static_cast<unsigned>(s) + 1) % 5);
}

inline void update_sensor(Sensors &out, SensorChannel s, std::optional<uint16_t> value) noexcept {
    switch (s) {
    case SensorChannel::CpuTemperature:
        out.cpu_c = value;
        break;
    case SensorChannel::CpuRpm:
        out.cpu_rpm = value;
        break;
    case SensorChannel::GpuTemperature:
        out.gpu_c = value;
        break;
    case SensorChannel::GpuRpm:
        out.gpu_rpm = value;
        break;
    case SensorChannel::SystemTemperature:
        out.auxiliary_c = value;
        break;
    }
}

std::optional<uint16_t> read_sensor(SensorChannel channel, const std::atomic<bool> *active = nullptr);
Sensors read_temperatures(bool include_gpu, const std::atomic<bool> *active = nullptr);
Sensors read_sensors(bool include_gpu_temperature = false, bool include_auxiliary = false,
                     const std::atomic<bool> *active = nullptr);
}
