#pragma once
#include "nexus/devices/catalog.hpp"

namespace nexus::devices {
// Lee los datos SMBIOS que Windows publica en el registro (no requiere elevación).
// Los campos ausentes quedan vacíos.
Identity detect_identity();
}
