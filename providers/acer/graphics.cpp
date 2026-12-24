#include "nexus/providers/acer/graphics.hpp"
#include "nexus/core/wmi.hpp"

namespace nexus {
bool nvidia_available_for_mux() {
    unsigned count = 0;
    for (const auto &o :
         wmi::query(wmi::Lane::System, wmi::Namespace::Cimv2,
                    L"SELECT PNPDeviceID, Status, ConfigManagerErrorCode FROM Win32_VideoController")) {
        if (o.text(L"PNPDeviceID").find(L"PCI\\VEN_10DE&DEV_") == 0 && o.text(L"Status") == L"OK" &&
            o.number(L"ConfigManagerErrorCode") == 0)
            ++count;
    }
    return count == 1;
}
}
