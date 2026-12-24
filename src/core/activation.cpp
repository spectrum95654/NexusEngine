#include "nexus/core/activation.hpp"

namespace nexus {
bool restore_window(HWND h) noexcept {
    if (!IsWindow(h))
        return false;
    if (IsIconic(h))
        ShowWindow(h, SW_RESTORE);
    else
        ShowWindow(h, SW_SHOW);
    if (SetForegroundWindow(h) || GetForegroundWindow() == h)
        return true;
    // Explicit activation request: raise once without keeping the window topmost.
    const bool was_topmost = (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    if (!was_topmost) {
        if (SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE))
            SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (SetForegroundWindow(h) || GetForegroundWindow() == h)
        return true;
    return false;
}
}
