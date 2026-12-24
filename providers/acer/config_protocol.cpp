#include "nexus/providers/acer/config_protocol.hpp"
#include <stdexcept>
#include <string>
#include <algorithm>

namespace nexus {
uint64_t mux_command(MuxMode m) {
    auto n = static_cast<unsigned>(m);
    if (n < 1 || n > 3)
        throw std::invalid_argument("MUX mode");
    return (n << 8) | 2;
}

MuxMode decode_mux(uint64_t r) {
    if (r != 0x100 && r != 0x200 && r != 0x300)
        throw std::runtime_error("Unexpected MUX response");
    return static_cast<MuxMode>(r >> 8);
}

uint64_t post_animation_command(bool enabled) {
    return enabled ? 0x0106u : 0x0006u;
}

bool decode_post_animation(uint64_t r) {
    if (r != 0 && r != 0x100)
        throw std::runtime_error("Unexpected POST animation response");
    return r == 0x100;
}

uint64_t overdrive_command(bool enabled) {
    return (uint64_t(enabled) << 48) | 0x10;
}

namespace {
void validate_profile_field(uint64_t r, unsigned shift) {
    constexpr uint64_t known = (0xffULL << 24) | (0xffULL << 48);
    if ((r & ~known) != 0 || ((r >> shift) & 255) > 1)
        throw std::runtime_error("Unexpected gaming profile response");
}
}

bool decode_overdrive(uint64_t r) {
    validate_profile_field(r, 48);
    return ((r >> 48) & 255) == 1;
}

uint64_t windows_lock_command(bool blocked) {
    return blocked ? 0x00000002ULL : 0x01000002ULL;
}

bool decode_windows_lock(uint64_t r) {
    validate_profile_field(r, 24);
    return ((r >> 24) & 255) == 0;
}

static bool valid_cutoff(unsigned n) {
    return n == 10 || n == 20 || n == 30;
}

// OFF carries the captured 0x1e byte; it is a wire constant, not a configured threshold.
uint64_t usb_command(UsbCharge s) {
    if (s.enabled && !valid_cutoff(s.cutoff))
        throw std::invalid_argument("USB cutoff: 10, 20, 30");
    return ((s.enabled ? s.cutoff : 30u) << 16) | ((s.enabled ? 0x0f : 0x1f) << 8) | 4;
}

UsbCharge decode_usb(uint64_t r) {
    auto state = (r >> 8) & 255;
    auto cutoff = static_cast<unsigned>((r >> 16) & 255);
    if ((r & 255) || (r >> 24) || (state == 0x0f && !valid_cutoff(cutoff)) ||
        (state != 0x0f && state != 0x1f))
        throw std::runtime_error("Unexpected USB response");
    return {state == 0x0f, state == 0x0f ? cutoff : 0u};
}

namespace {
std::string keyboard_header(const Report &r) {
    const char *digits = "0123456789ABCDEF";
    std::string out;
    for (unsigned i = 0; i < 13; ++i) {
        if (i)
            out += ' ';
        out += digits[r[i] >> 4];
        out += digits[r[i] & 15];
    }
    return out;
}
}

Report keyboard_init() {
    Report r{};
    r[0] = 0xa0;
    r[2] = 0xa0;
    return r;
}

void validate_keyboard_init(const Report &r) {
    if (r[0] != 0xa0 || r[1] != 0 || r[2] != 0xe0 || r[3] != 0 || r[4] != 0)
        throw std::runtime_error("Keyboard init response: " + keyboard_header(r));
}

Report keyboard_read() {
    Report r{};
    r[0] = 0xa0;
    r[2] = 0xa0;
    r[3] = 0x0a;
    r[5] = 2;
    r[6] = 2;
    return r;
}

Report keyboard_write(unsigned b, unsigned t) {
    if (b > 100 || (t != 0 && t != 30))
        throw std::invalid_argument("Keyboard brightness/timeout");
    auto r = keyboard_read();
    r[5] = 1;
    r[7] = 1;
    r[9] = static_cast<uint8_t>(b);
    r[11] = static_cast<uint8_t>(t);
    return r;
}

KeyboardState decode_keyboard(const Report &r) {
    if (r[0] != 0xa0 || r[1] != 0 || r[2] != 0xe0 || r[3] != 0x0a || r[4] != 0 || r[6] != 2)
        throw std::runtime_error("Keyboard response header: " + keyboard_header(r));
    auto u = [&](unsigned i) { return unsigned(r[i]) | (unsigned(r[i + 1]) << 8); };
    return {u(7), u(9), u(11)};
}

void validate_keyboard_write_ack(const Report &r) {
    // Observed on PHN16-73: write returns header plus FF padding, not a state report.
    if (r[0] == 0xa0 && r[1] == 0 && r[2] == 0xe0 && r[3] == 0x0a && r[4] == 0 &&
        std::all_of(r.begin() + 5, r.end(), [](uint8_t b) { return b == 0xff; }))
        return;
    // Retain compatibility with a state-shaped reply. Neither form proves application.
    (void)decode_keyboard(r);
}

uint64_t fan_speed_command(ManualFan f, unsigned p) {
    if (p > 100 || (f != ManualFan::Cpu && f != ManualFan::Gpu))
        throw std::invalid_argument("Fan channel or percentage");
    return (p << 8) | (f == ManualFan::Cpu ? 1 : 4);
}

uint64_t fan_manual_command(ManualFan f) {
    switch (f) {
    case ManualFan::Cpu:
        return 0x30001;
    case ManualFan::Gpu:
        return 0xc00008;
    case ManualFan::Both:
        return 0xc30009;
    }
    throw std::invalid_argument("Fan channel");
}

unsigned fan_manual_expected(ManualFan f) {
    switch (f) {
    case ManualFan::Cpu:
        return 0x43;
    case ManualFan::Gpu:
        return 0xc1;
    case ManualFan::Both:
        return 0xc3;
    }
    throw std::invalid_argument("Fan channel");
}
}
