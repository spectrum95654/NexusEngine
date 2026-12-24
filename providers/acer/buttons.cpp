#include "nexus/providers/acer/buttons.hpp"

namespace nexus {
ProfileButtonListener::ProfileButtonListener() {
    hid_ = std::make_unique<HidCollection>(true);
}

ProfileButtonListener::~ProfileButtonListener() = default;

bool ProfileButtonListener::wait(DWORD timeout, HANDLE stop) {
    return hid_->wait_profile_button(timeout, stop);
}
}
