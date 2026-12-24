#include "Performance.h"

namespace Performance {
namespace {
ULONGLONG value(FILETIME f) {
    return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}
}

std::wstring Meter::Processor() const {
    wchar_t name[256]{};
    DWORD size = sizeof(name);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                     L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) != ERROR_SUCCESS)
        return L"Procesador";
    return name;
}

Sample Meter::Read() {
    Sample s;
    FILETIME i{}, k{}, u{};
    if (GetSystemTimes(&i, &k, &u)) {
        auto a = value(i), b = value(k), c = value(u);
        if (ready && a >= idle && b >= kernel && c >= user) {
            auto total = (b - kernel) + (c - user), inactive = a - idle;
            if (total && inactive <= total)
                s.cpu = static_cast<int>((total - inactive) * 100 / total);
        }
        idle = a;
        kernel = b;
        user = c;
        ready = true;
    }
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        s.total = mem.ullTotalPhys;
        s.used = mem.ullTotalPhys - mem.ullAvailPhys;
        s.ram = static_cast<int>(mem.dwMemoryLoad);
    }
    return s;
}
}
