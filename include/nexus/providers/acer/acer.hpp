#pragma once
// Acer APGe device protocol on top of the WMI Core. Contains no COM code.
#include "nexus/devices/protocols.hpp"
#include "nexus/providers/acer/battery.hpp"
#include "nexus/core/wmi.hpp"

namespace nexus::acer {
uint64_t call(wmi::Lane lane, const wchar_t *cls, const wchar_t *method, uint64_t value, bool write = false,
              const wchar_t *output = L"gmOutput");

inline uint64_t gaming(wmi::Lane lane, const wchar_t *method, uint64_t value, bool write = false) {
    return call(lane, nexus::devices::acer_gaming_class, method, value, write);
}

BatteryLimit battery_limit();
std::optional<double> battery_temperature();
void battery_set_limit(bool enabled);
void battery_set_calibration(bool enabled);
}
