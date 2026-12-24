#include "nexus/devices/detector.hpp"
#include <windows.h>

namespace nexus::devices {
namespace {
std::wstring bios_value(const wchar_t *name) {
    wchar_t buffer[256]{};
    DWORD bytes = sizeof(buffer);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", name, RRF_RT_REG_SZ, nullptr,
                     buffer, &bytes) != ERROR_SUCCESS)
        return {};
    return buffer;
}
}

Identity detect_identity() {
    return {bios_value(L"SystemManufacturer"), bios_value(L"SystemProductName"), bios_value(L"BaseBoardProduct"),
            bios_value(L"BIOSVersion")};
}
}
