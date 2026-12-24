#pragma once

namespace nexus {
// Explicit one-shot MUX safety check, not a monitoring API.
// Caller supplies COM initialization and model/power guards.
bool nvidia_available_for_mux();
}
