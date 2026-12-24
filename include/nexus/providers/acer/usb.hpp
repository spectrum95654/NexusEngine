#pragma once
#include "nexus/providers/acer/config_protocol.hpp"

namespace nexus {
UsbCharge read_usb_charge();
void set_usb_charge(UsbCharge);
}
