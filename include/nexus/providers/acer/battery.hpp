#pragma once
#include <array>
#include <cstdint>

namespace nexus {
struct BatteryLimit {
    unsigned functions;
    std::array<uint8_t, 5> status;

    bool limited() const {
        return status[0] == 1;
    }
};

BatteryLimit read_battery_limit();
void set_battery_limit(bool enabled);
}

#include <optional>
#include <string>
#include <string_view>
#include <limits>

namespace nexus {
struct BatteryHealth {
    std::optional<uint64_t> designed_mwh, full_mwh;
    std::optional<double> health_percent;
};

BatteryHealth read_battery_health();
}

namespace nexus {
// The firmware advertises functions by bit and returns one status byte per bit.
// Unknown status values must never be interpreted as inactive.
enum class CalibrationStatus { Unknown, Unsupported, Inactive, Active };

constexpr CalibrationStatus battery_calibration_status(const BatteryLimit &b) noexcept {
    if (!(b.functions & 2u))
        return CalibrationStatus::Unsupported;
    return b.status[1] == 0   ? CalibrationStatus::Inactive
           : b.status[1] == 1 ? CalibrationStatus::Active
                              : CalibrationStatus::Unknown;
}

constexpr bool calibration_start_allowed(const BatteryLimit &b, bool ac, unsigned percent) noexcept {
    (void)ac;
    (void)percent;
    return battery_calibration_status(b) == CalibrationStatus::Inactive;
}

constexpr bool calibration_cancel_allowed(const BatteryLimit &b) noexcept {
    return battery_calibration_status(b) == CalibrationStatus::Active;
}

void set_battery_calibration(bool enabled);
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

BatteryTelemetry read_battery_telemetry(bool include_temperature = true);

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

inline std::optional<double> acer_battery_temperature_c(std::optional<bool> success, uint64_t raw) noexcept {
    // Some COM/DCOM WMI providers omit ReturnValue after a successful ExecMethod.
    if (success.has_value() && !*success)
        return std::nullopt;
    return battery_temperature_c(raw);
}
}
