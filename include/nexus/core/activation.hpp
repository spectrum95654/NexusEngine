#pragma once
#include <windows.h>

namespace nexus {
// Restore caller-owned HWND. Windows can deny foreground activation; returns actual result.
bool restore_window(HWND) noexcept;
}
