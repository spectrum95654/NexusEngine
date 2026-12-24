#pragma once
#include <windows.h>

// HP ambient light sensor through the hpqBIntM provider (needs elevation).
// Not thread affine: the transaction runs on a WMI Core lane.
namespace nexus::hp::als {
HRESULT read(bool &enabled) noexcept;
HRESULT set(bool enabled) noexcept;
HRESULT toggle(bool &enabled) noexcept;
}
