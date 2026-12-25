#pragma once
// Read-only inventory; queried only when the System page is first opened.
#include <windows.h>
#include <setupapi.h>
#include <intrin.h>
#include <array>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>

namespace system_info {
inline std::wstring reg_text(const wchar_t *path, const wchar_t *value) {
    wchar_t b[512]{};
    DWORD n = sizeof(b);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path, value, RRF_RT_REG_SZ, nullptr, b, &n) != ERROR_SUCCESS)
        return {};
    return b;
}

inline DWORD reg_dword(const wchar_t *path, const wchar_t *value) {
    DWORD n = sizeof(DWORD), v = 0;
    RegGetValueW(HKEY_LOCAL_MACHINE, path, value, RRF_RT_REG_DWORD, nullptr, &v, &n);
    return v;
}

inline std::wstring known(const std::wstring &s) {
    return s.empty() ? L"—" : s;
}

inline std::wstring size_text(std::uint64_t b) {
    wchar_t s[64]{};
    const double m = double(b) / (1024.0 * 1024.0);
    if (b >= 1024ull * 1024 * 1024)
        swprintf_s(s, L"%.2f GiB", m / 1024);
    else if (b >= 1024ull * 1024)
        swprintf_s(s, L"%.2f MiB", m);
    else
        swprintf_s(s, L"%.0f KiB", double(b) / 1024);
    return s;
}

struct Info {
    std::wstring model, cpu, topology, cache, frequency, ram, display, bios, board, windows, gpu1, gpu2;
    unsigned p = 0, e = 0, cores = 0, threads = 0;
};

inline unsigned bits(ULONG_PTR mask) {
    unsigned count = 0;
    while (mask) {
        mask &= mask - 1;
        ++count;
    }
    return count;
}

inline std::vector<unsigned char> logical(LOGICAL_PROCESSOR_RELATIONSHIP kind) {
    DWORD n = 0;
    GetLogicalProcessorInformationEx(kind, nullptr, &n);
    if (!n || n > 16u * 1024 * 1024)
        return {};
    std::vector<unsigned char> b(n);
    if (!GetLogicalProcessorInformationEx(
            kind, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(b.data()), &n))
        return {};
    b.resize(n);
    return b;
}

template <class F> inline void records(const std::vector<unsigned char> &b, F f) {
    for (size_t pos = 0; pos + 8 <= b.size();) {
        auto *r = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data() + pos);
        if (r->Size < 8 || r->Size > b.size() - pos)
            break;
        f(*r);
        pos += r->Size;
    }
}

inline void processor(Info &s) {
    s.cpu = reg_text(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
    std::array<unsigned, 256> efficiency{};
    unsigned highest = 0, lowest = 255;
    records(logical(RelationProcessorCore), [&](const auto &r) {
        if (r.Relationship != RelationProcessorCore)
            return;
        const auto &p = r.Processor;
        const unsigned ec = p.EfficiencyClass;
        ++efficiency[ec];
        ++s.cores;
        highest = (std::max)(highest, ec);
        lowest = (std::min)(lowest, ec);
        for (WORD i = 0; i < p.GroupCount; ++i)
            s.threads += bits(p.GroupMask[i].Mask);
    });
    if (s.cores) {
        s.topology = std::to_wstring(s.cores) + L" núcleos · " + std::to_wstring(s.threads) + L" hilos";
        if (highest > lowest) {
            s.p = efficiency[highest];
            s.e = s.cores - s.p;
            s.topology += L" · " + std::to_wstring(s.p) + L" P-Core / " + std::to_wstring(s.e) + L" E-Core";
        }
    }
    std::array<std::uint64_t, 3> cache{};
    records(logical(RelationCache), [&](const auto &r) {
        if (r.Relationship == RelationCache && r.Cache.Level >= 1 && r.Cache.Level <= 3)
            cache[r.Cache.Level - 1] += r.Cache.CacheSize;
    });
    const auto total = cache[0] + cache[1] + cache[2];
    if (total) {
        s.cache = size_text(total) + L" total";
        if (!cache[0] || !cache[1] || !cache[2])
            s.cache += L" (niveles detectados)";
    }
    int regs[4]{};
    __cpuid(regs, 0);
    if (regs[0] >= 0x16) {
        __cpuid(regs, 0x16);
        if (regs[1] > 0) {
            wchar_t b[48]{};
            swprintf_s(b, L"%.2f GHz", double(regs[1]) / 1000.0);
            s.frequency = b;
        }
    }
}

// SMBIOS type 17: installed module technology and configured transfer rate.
// Never use unbounded strings or trust a record length beyond the firmware buffer.
inline unsigned word(const unsigned char *p) {
    return unsigned(p[0]) | (unsigned(p[1]) << 8);
}

inline void memory(Info &s) {
    ULONGLONG kb = 0;
    if (GetPhysicallyInstalledSystemMemory(&kb) && kb)
        s.ram = size_text(kb * 1024ull);
    constexpr DWORD provider = 0x52534D42u;
    DWORD n = GetSystemFirmwareTable(provider, 0, nullptr, 0);
    if (n < 8 || n > 16u * 1024 * 1024)
        return;
    std::vector<unsigned char> b(n);
    if (GetSystemFirmwareTable(provider, 0, b.data(), n) != n)
        return;
    DWORD length = 0;
    std::memcpy(&length, b.data() + 4, 4);
    const size_t end = (std::min)(b.size(), size_t(length) + 8);
    unsigned type = 0, rate = 0;
    bool mixed = false;
    for (size_t pos = 8; pos + 4 <= end;) {
        auto *p = b.data() + pos;
        const size_t len = p[1];
        if (len < 4 || len > end - pos)
            break;
        size_t next = pos + len;
        while (next + 1 < end && (b[next] || b[next + 1]))
            ++next;
        if (next + 1 >= end)
            break;
        if (p[0] == 17 && len >= 0x15 && word(p + 0x0c) != 0) {
            unsigned t = p[0x12];
            if (type && type != t)
                mixed = true;
            else
                type = t;
            unsigned speed = len >= 0x22 ? word(p + 0x20) : 0;
            if (speed && speed != 0xffff)
                rate = rate ? (std::min)(rate, speed) : speed;
        }
        if (p[0] == 127)
            break;
        pos = next + 2;
    }
    const wchar_t *tech = type == 0x1a   ? L"DDR4"
                          : type == 0x22 ? L"DDR5"
                          : type == 0x18 ? L"DDR3"
                          : type == 0x23 ? L"LPDDR5"
                          : type == 0x1e ? L"LPDDR4"
                                         : nullptr;
    if (!mixed && tech) {
        if (!s.ram.empty())
            s.ram += L" · ";
        s.ram += tech;
    }
    if (rate) {
        if (!s.ram.empty())
            s.ram += L" · ";
        s.ram += std::to_wstring(rate) + L" MT/s";
    }
}

inline std::wstring device_name(HDEVINFO h, SP_DEVINFO_DATA &d, DWORD key) {
    wchar_t b[512]{};
    DWORD t = 0;
    if (SetupDiGetDeviceRegistryPropertyW(h, &d, key, &t, reinterpret_cast<PBYTE>(b),
                                          sizeof(b) - sizeof(wchar_t), nullptr) &&
        t == REG_SZ)
        return b;
    return {};
}

inline void graphics(Info &s) {
    static constexpr GUID display_class{
        0x4d36e968, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

    struct List {
        HDEVINFO h;

        ~List() {
            if (h != INVALID_HANDLE_VALUE)
                SetupDiDestroyDeviceInfoList(h);
        }
    } list{SetupDiGetClassDevsW(&display_class, nullptr, nullptr, DIGCF_PRESENT)};

    if (list.h == INVALID_HANDLE_VALUE)
        return;
    for (DWORD i = 0;; ++i) {
        SP_DEVINFO_DATA d{sizeof(d)};
        if (!SetupDiEnumDeviceInfo(list.h, i, &d))
            break;
        auto name = device_name(list.h, d, SPDRP_FRIENDLYNAME);
        if (name.empty())
            name = device_name(list.h, d, SPDRP_DEVICEDESC);
        if (name.empty() || name == s.gpu1)
            continue;
        auto key = SetupDiOpenDevRegKey(list.h, &d, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_QUERY_VALUE);
        if (key != INVALID_HANDLE_VALUE) {
            ULONGLONG v = 0;
            DWORD n = sizeof(v), t = 0;
            if (RegQueryValueExW(key, L"HardwareInformation.qwMemorySize", nullptr, &t,
                                 reinterpret_cast<BYTE *>(&v), &n) == ERROR_SUCCESS &&
                t == REG_QWORD && v && v < 128ull * 1024 * 1024 * 1024)
                name += L" · " + size_text(v) + L" (mem. declarada)";
            RegCloseKey(key);
        }
        if (s.gpu1.empty())
            s.gpu1 = name;
        else if (s.gpu2.empty())
            s.gpu2 = name;
    }
}

inline Info read() {
    Info s;
    constexpr auto bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS",
                   win = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    s.model = reg_text(bios, L"SystemProductName");
    auto manufacturer = reg_text(bios, L"SystemManufacturer");
    if (!manufacturer.empty() && s.model.find(manufacturer) == std::wstring::npos)
        s.model = manufacturer + L" · " + s.model;
    s.bios = reg_text(bios, L"BIOSVersion");
    s.board = reg_text(bios, L"BaseBoardProduct");
    auto build = reg_text(win, L"CurrentBuildNumber"), version = reg_text(win, L"DisplayVersion");
    s.windows = L"Windows x64";
    if (!version.empty())
        s.windows += L" · " + version;
    if (!build.empty())
        s.windows += L" · " + build + L"." + std::to_wstring(reg_dword(win, L"UBR"));
    processor(s);
    memory(s);
    graphics(s);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm)) {
        unsigned maxhz = dm.dmDisplayFrequency;
        for (DWORD i = 0;; ++i) {
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            if (!EnumDisplaySettingsW(nullptr, i, &mode))
                break;
            if (mode.dmPelsWidth == dm.dmPelsWidth && mode.dmPelsHeight == dm.dmPelsHeight &&
                mode.dmBitsPerPel == dm.dmBitsPerPel)
                maxhz = (std::max)(maxhz, static_cast<unsigned>(mode.dmDisplayFrequency));
        }
        s.display = std::to_wstring(dm.dmPelsWidth) + L" × " + std::to_wstring(dm.dmPelsHeight) + L" · " +
                    std::to_wstring(maxhz) + L" Hz máx.";
    }
    return s;
}
}
