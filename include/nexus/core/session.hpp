#pragma once
#include <windows.h>
#include <functional>

namespace nexus {
enum class SessionChange { Lock, Unlock, Suspend, Resume, Logon, Logoff, PowerChanged };
using SessionSink = std::function<void(SessionChange)>;

// Attach to caller HWND; call process from its window procedure. No extra thread.
class SessionMonitor {
    HWND hwnd_;

public:
    explicit SessionMonitor(HWND);
    ~SessionMonitor();
    SessionMonitor(const SessionMonitor &) = delete;
    SessionMonitor &operator=(const SessionMonitor &) = delete;
    bool process(UINT, WPARAM, LPARAM, const SessionSink &) const;
};
}
