#pragma once
#include "nexus/providers/acer/hid.hpp"
#include <memory>

namespace nexus {
// One owner, one calling thread.
// Keeps COL06 open between events. No thread, timers, polling, or UI owned by this class.
class ProfileButtonListener {
    std::unique_ptr<HidCollection> hid_;

public:
    ProfileButtonListener();
    ~ProfileButtonListener();
    ProfileButtonListener(const ProfileButtonListener &) = delete;
    ProfileButtonListener &operator=(const ProfileButtonListener &) = delete;
    bool wait(DWORD timeout_ms, HANDLE stop = nullptr);
};
}
