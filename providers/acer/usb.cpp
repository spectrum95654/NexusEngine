#include "nexus/providers/acer/usb.hpp"
#include "nexus/providers/acer/acer.hpp"
#include "nexus/core/platform.hpp"
#include <stdexcept>

namespace nexus {
namespace {
UsbCharge read() {
    return decode_usb(acer::call(wmi::Lane::Platform, L"APGeAction", L"GetFunction", 4, false, L"uiOutput"));
}
}

UsbCharge read_usb_charge() {
    OperationLock l;
    return read();
}

void set_usb_charge(UsbCharge s) {
    auto cmd = usb_command(s);
    OperationLock l;
    acer::call(wmi::Lane::Platform, L"APGeAction", L"SetFunction", cmd, true, L"uiOutput");
    Sleep(100);
    auto now = read();
    if (now.enabled != s.enabled || (s.enabled && now.cutoff != s.cutoff))
        throw std::runtime_error("USB readback mismatch");
}
}
