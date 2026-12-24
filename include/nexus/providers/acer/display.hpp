#pragma once

namespace nexus {
unsigned long long read_display_profile_raw();
bool read_windows_lock();
unsigned long long set_windows_lock(bool blocked);
bool read_overdrive();
void set_overdrive(bool);
bool read_post_animation();
void set_post_animation(bool);
}
