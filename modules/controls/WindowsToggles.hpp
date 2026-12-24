#pragma once
#include <windows.h>
#include "night_light_model.hpp"
#include "energy_saver_model.hpp"

namespace windows_toggles {
inline constexpr GUID energy_status = {
    0x550e8400, 0xe29b, 0x41d4, {0xa7, 0x16, 0x44, 0x66, 0x55, 0x44, 0, 0}};
inline constexpr wchar_t energy_key[] = L"SYSTEM\\CurrentControlSet\\Control\\Power";

inline int energy_preference() noexcept {
    DWORD raw = 0, size = sizeof(raw);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, energy_key, L"EnergySaverState", RRF_RT_REG_DWORD, nullptr, &raw,
                     &size) != ERROR_SUCCESS ||
        size != sizeof(raw))
        return -1;
    return energy_saver_model::preference(raw);
}

inline bool energy_build_supported() noexcept {
    wchar_t value[32]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                     L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS)
        return false;
    DWORD build = 0;
    for (const wchar_t *c = value; *c; ++c) {
        if (*c < L'0' || *c > L'9' || build > 1000000)
            return false;
        build = build * 10 + (*c - L'0');
    }
    return energy_saver_model::supported_build(build);
}

// Private API: exact x64 signature tested by TestEnergySaver.ps1.
using PublishEnergy = LONG(NTAPI *)(ULONGLONG, const void *, const void *, ULONG, const void *);

inline PublishEnergy energy_writer() noexcept {
    if (!energy_build_supported())
        return nullptr;
    auto module = GetModuleHandleW(L"ntdll.dll");
    return module ? reinterpret_cast<PublishEnergy>(GetProcAddress(module, "RtlPublishWnfStateData"))
                  : nullptr;
}

inline bool publish_energy(PublishEnergy publish, int desired, LONG &status) noexcept {
    auto value = energy_saver_model::request(desired);
    if (!publish || !value)
        return false;
    status =
        publish(energy_saver_model::wnf_name, nullptr, &value, static_cast<ULONG>(sizeof(value)), nullptr);
    return status >= 0;
}

inline constexpr wchar_t state_key[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\default$windows.data.bluelightreduction.bluelightreductionstate\\windows.data.bluelightreduction.bluelightreductionstate";
inline constexpr wchar_t cloud_key[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Cloud\\default$windows.data.bluelightreduction.bluelightreductionstate\\windows.data.bluelightreduction.bluelightreductionstate";

inline std::optional<night_light_model::Bytes> read(HKEY key) {
    DWORD size = 0, type = 0;
    if (RegQueryValueExW(key, L"Data", nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        type != REG_BINARY || !size || size > 512)
        return {};
    night_light_model::Bytes b(size);
    if (RegQueryValueExW(key, L"Data", nullptr, &type, b.data(), &size) != ERROR_SUCCESS ||
        type != REG_BINARY || size != b.size())
        return {};
    return b;
}

inline std::optional<night_light_model::Bytes> read(const wchar_t *path) {
    HKEY k{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return {};

    struct Close {
        HKEY k;

        ~Close() {
            RegCloseKey(k);
        }
    } close{k};

    return read(k);
}

inline int night_state() {
    auto b = read(state_key);
    if (!b)
        return -1;
    auto s = night_light_model::decode(*b);
    return s && s->usable ? int(s->active) : -1;
}

// Private schema: strict parser, no writes to intensity, schedule or Cloud records.
// Runtime validation on actual Windows is still required; never report success on failure.
inline bool toggle_night() {
    HKEY k{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, state_key, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &k) != ERROR_SUCCESS)
        return false;

    struct Close {
        HKEY k;

        ~Close() {
            RegCloseKey(k);
        }
    } close{k};

    auto b = read(k);
    auto cloud = read(cloud_key);
    if (!b || !cloud)
        return false;
    auto t = night_light_model::cloud_timestamp(*cloud);
    if (!t)
        return false;
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    auto v = night_light_model::toggle(*b, (std::uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime, *t);
    if (!v || read(k) != b)
        return false;
    return RegSetValueExW(k, L"Data", 0, REG_BINARY, v->data(), static_cast<DWORD>(v->size())) ==
           ERROR_SUCCESS;
}

// One asynchronous registry notification while visible. No resident thread/polling.
struct RegistryWatch {
    HKEY key{};
    HANDLE event{}, wait{};
    HWND target{};
    UINT message{};
    WPARAM serial{};

    static VOID CALLBACK callback(PVOID p, BOOLEAN) {
        auto *s = static_cast<RegistryWatch *>(p);
        PostMessageW(s->target, s->message, s->serial, 0);
    }

    bool arm() {
        if (wait) {
            UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
            wait = nullptr;
        }
        if (!key || !event)
            return false;
        ResetEvent(event);
        if (RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC,
                                    event, TRUE) != ERROR_SUCCESS)
            return false;
        return RegisterWaitForSingleObject(&wait, event, callback, this, INFINITE, WT_EXECUTEONLYONCE) !=
               FALSE;
    }

    void open(HWND h, UINT m, WPARAM g, HKEY root, const wchar_t *path) {
        close();
        target = h;
        message = m;
        serial = g;
        if (RegOpenKeyExW(root, path, 0, KEY_NOTIFY, &key) != ERROR_SUCCESS)
            return;
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!arm())
            close();
    }

    void close() {
        if (wait) {
            UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
            wait = nullptr;
        }
        if (key) {
            RegCloseKey(key);
            key = nullptr;
        }
        if (event) {
            CloseHandle(event);
            event = nullptr;
        }
        target = nullptr;
    }

    ~RegistryWatch() {
        close();
    }
};
}
