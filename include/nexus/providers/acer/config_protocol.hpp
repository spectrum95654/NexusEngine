#pragma once
#include "nexus/providers/acer/protocol.hpp"

namespace nexus {
enum class MuxMode : uint8_t { Optimus = 1, Nvidia = 2, Automatic = 3 };

struct UsbCharge {
    bool enabled;
    unsigned cutoff;
};

struct KeyboardState {
    unsigned state, brightness, timeout;
};
enum class ManualFan { Cpu, Gpu, Both };
uint64_t mux_command(MuxMode);
MuxMode decode_mux(uint64_t);
uint64_t post_animation_command(bool);
bool decode_post_animation(uint64_t);
uint64_t overdrive_command(bool);
bool decode_overdrive(uint64_t);
uint64_t windows_lock_command(bool blocked);
bool decode_windows_lock(uint64_t);
uint64_t usb_command(UsbCharge);
UsbCharge decode_usb(uint64_t);
Report keyboard_init();
void validate_keyboard_init(const Report &);
Report keyboard_read();
Report keyboard_write(unsigned brightness, unsigned timeout);
KeyboardState decode_keyboard(const Report &);
void validate_keyboard_write_ack(const Report &);
uint64_t fan_speed_command(ManualFan, unsigned);
uint64_t fan_manual_command(ManualFan);
unsigned fan_manual_expected(ManualFan);
}
