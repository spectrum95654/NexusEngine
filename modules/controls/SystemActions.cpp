#include "SystemActions.h"

#include <vector>
#include <new>
#include <strsafe.h>
#include <cmath>
#include <optional>

namespace SystemActions {
namespace {
// Read actual database topology and available targets only on a physical key press.
LONG ReadDisplays(UINT32 flags, std::vector<DISPLAYCONFIG_PATH_INFO> &paths,
                  std::vector<DISPLAYCONFIG_MODE_INFO> &modes, DISPLAYCONFIG_TOPOLOGY_ID *topology) {
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        UINT32 p = 0, m = 0;
        LONG rc = GetDisplayConfigBufferSizes(flags, &p, &m);
        if (rc != ERROR_SUCCESS)
            return rc;
        if (!p || !m)
            return ERROR_NOT_FOUND;
        paths.resize(p);
        modes.resize(m);
        rc = QueryDisplayConfig(flags, &p, paths.data(), &m, modes.data(), topology);
        if (rc == ERROR_INSUFFICIENT_BUFFER)
            continue;
        if (rc == ERROR_SUCCESS) {
            paths.resize(p);
            modes.resize(m);
        }
        return rc;
    }
    return ERROR_INSUFFICIENT_BUFFER;
}

bool IsInternal(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY t) {
    return t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL || t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS ||
           t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED ||
           t == DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED;
}
}

int Projection() {
    try {
        std::vector<DISPLAYCONFIG_PATH_INFO> p;
        std::vector<DISPLAYCONFIG_MODE_INFO> m;
        DISPLAYCONFIG_TOPOLOGY_ID t{};
        if (ReadDisplays(QDC_DATABASE_CURRENT, p, m, &t) != ERROR_SUCCESS)
            return -1;
        switch (t) {
        case DISPLAYCONFIG_TOPOLOGY_INTERNAL:
            return 0;
        case DISPLAYCONFIG_TOPOLOGY_CLONE:
            return 1;
        case DISPLAYCONFIG_TOPOLOGY_EXTEND:
            return 2;
        case DISPLAYCONFIG_TOPOLOGY_EXTERNAL:
            return 3;
        default:
            return -1;
        }
    } catch (...) {
        return -1;
    }
}

LONG SetProjection(int mode) {
    if (mode < 0 || mode > 3)
        return ERROR_INVALID_PARAMETER;
    try {
        std::vector<DISPLAYCONFIG_PATH_INFO> p;
        std::vector<DISPLAYCONFIG_MODE_INFO> m;
        auto rc = ReadDisplays(QDC_ALL_PATHS, p, m, nullptr);
        if (rc != ERROR_SUCCESS)
            return rc;
        bool external = false;
        for (auto &path : p)
            if (path.targetInfo.targetAvailable && !IsInternal(path.targetInfo.outputTechnology) &&
                path.targetInfo.outputTechnology != DISPLAYCONFIG_OUTPUT_TECHNOLOGY_OTHER)
                external = true;
        if (mode && !external)
            return ERROR_NOT_FOUND;
        const UINT32 flags[] = {SDC_TOPOLOGY_INTERNAL, SDC_TOPOLOGY_CLONE, SDC_TOPOLOGY_EXTEND,
                                SDC_TOPOLOGY_EXTERNAL};
        rc = SetDisplayConfig(0, nullptr, 0, nullptr, SDC_VALIDATE | flags[mode]);
        return rc == ERROR_SUCCESS ? SetDisplayConfig(0, nullptr, 0, nullptr, SDC_APPLY | flags[mode]) : rc;
    } catch (...) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
}

namespace {
// Win11 CCD flags, available in current SDKs; numeric constants maintain
// compile compatibility with older headers while runtime validation gates use.
constexpr UINT32 query_flags = QDC_ONLY_ACTIVE_PATHS | 0x10u | 0x40u;
constexpr UINT32 set_flags = SDC_USE_SUPPLIED_DISPLAY_CONFIG | 0x8000u | 0x20000u;
constexpr UINT32 boost = 0x10u, virtual_mode = 0x8u;

struct DisplayState {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    size_t path = 0;
};

std::optional<DisplayState> active_internal(const wchar_t *display) {
    if (!display || !*display)
        return {};
    DisplayState s;
    if (ReadDisplays(query_flags, s.paths, s.modes, nullptr) != ERROR_SUCCESS)
        return {};
    bool matched = false;
    for (size_t i = 0; i < s.paths.size(); ++i) {
        const auto &p = s.paths[i];
        if (!IsInternal(p.targetInfo.outputTechnology))
            continue;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        name.header.size = sizeof(name);
        name.header.adapterId = p.sourceInfo.adapterId;
        name.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS ||
            lstrcmpiW(name.viewGdiDeviceName, display) != 0)
            continue;
        if (matched)
            return {};
        matched = true;
        s.path = i;
    }
    if (!matched)
        return {};
    return s;
}

std::optional<DISPLAYCONFIG_RATIONAL> physical_rate(const DisplayState &s) {
    const auto &p = s.paths[s.path];
    UINT32 idx = (p.flags & virtual_mode) ? p.targetInfo.targetModeInfoIdx : p.targetInfo.modeInfoIdx;
    if (idx >= s.modes.size())
        return {};
    const auto &m = s.modes[idx];
    if (m.infoType != DISPLAYCONFIG_MODE_INFO_TYPE_TARGET)
        return {};
    const auto r = m.targetMode.targetVideoSignalInfo.vSyncFreq;
    if (!r.Numerator || !r.Denominator)
        return {};
    return r;
}

LONG configure(DisplayState &s, const wchar_t *display, bool enabled, bool apply) {
    auto &p = s.paths[s.path];
    if (bool(p.flags & boost) == enabled)
        return ERROR_SUCCESS;
    auto physical = physical_rate(s);
    if (!physical)
        return ERROR_NOT_SUPPORTED;
    if (enabled) {
        const double hz = static_cast<double>(physical->Numerator) / physical->Denominator;
        if (hz < 119.0 || !(p.flags & virtual_mode))
            return ERROR_NOT_SUPPORTED;
        // Preserve the chosen physical mode and all display paths. Pick a real
        // lower frequency available at the same resolution, preferring 60 Hz.
        DEVMODEW current{};
        current.dmSize = sizeof(current);
        if (!EnumDisplaySettingsW(display, ENUM_CURRENT_SETTINGS, &current))
            return ERROR_NOT_SUPPORTED;
        unsigned base = 0;
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        for (DWORD i = 0; EnumDisplaySettingsW(display, i, &mode); ++i) {
            if (mode.dmPelsWidth == current.dmPelsWidth && mode.dmPelsHeight == current.dmPelsHeight &&
                mode.dmBitsPerPel == current.dmBitsPerPel && mode.dmDisplayFrequency >= 48 &&
                mode.dmDisplayFrequency < hz - 1) {
                const auto n = mode.dmDisplayFrequency;
                if (!base || std::abs(static_cast<int>(n) - 60) < std::abs(static_cast<int>(base) - 60))
                    base = n;
            }
            mode.dmSize = sizeof(mode);
        }
        if (!base)
            return ERROR_NOT_SUPPORTED;
        p.targetInfo.refreshRate = {base, 1};
        p.flags |= boost;
    } else {
        p.flags &= ~boost;
        p.targetInfo.refreshRate = *physical;
    }
    auto call = [&](UINT32 flags) {
        return SetDisplayConfig(static_cast<UINT32>(s.paths.size()), s.paths.data(),
                                static_cast<UINT32>(s.modes.size()), s.modes.data(), set_flags | flags);
    };
    const auto rc = call(SDC_VALIDATE);
    if (rc != ERROR_SUCCESS || !apply)
        return rc;
    return call(SDC_APPLY | SDC_SAVE_TO_DATABASE);
}
}

DynamicRefresh ReadDynamicRefresh(const wchar_t *display) noexcept {
    try {
        auto s = active_internal(display);
        if (!s)
            return {};
        bool enabled = (s->paths[s->path].flags & boost) != 0;
        auto physical = physical_rate(*s);
        return {true, enabled,
                enabled ||
                    (physical && static_cast<double>(physical->Numerator) / physical->Denominator >= 119.0 &&
                     (s->paths[s->path].flags & virtual_mode) != 0)};
    } catch (...) {
        return {};
    }
}

LONG SetDynamicRefresh(const wchar_t *display, bool enabled) noexcept {
    try {
        auto s = active_internal(display);
        if (!s)
            return ERROR_NOT_SUPPORTED;
        auto rc = configure(*s, display, enabled, true);
        if (rc != ERROR_SUCCESS)
            return rc;
        auto observed = active_internal(display);
        if (!observed || bool(observed->paths[observed->path].flags & boost) != enabled)
            return ERROR_NOT_SUPPORTED;
        return ERROR_SUCCESS;
    } catch (...) {
        return ERROR_NOT_ENOUGH_MEMORY;
    }
}
} // namespace SystemActions
