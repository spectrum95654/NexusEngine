#include "nexus/providers/acer/lighting.hpp"
#include "nexus/core/platform.hpp"
#include <windows.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <setupapi.h>
#include <vector>
#include <optional>
#include <cstddef>
#include <stdexcept>

namespace nexus {
namespace {
struct DeviceSet {
    HDEVINFO h;

    ~DeviceSet() {
        if (h != INVALID_HANDLE_VALUE)
            SetupDiDestroyDeviceInfoList(h);
    }
};

struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;

    ~Handle() {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }

    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
};

class Ene {
    Handle handle;

public:
    Ene() {
        GUID guid{};
        HidD_GetHidGuid(&guid);
        DeviceSet set{SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)};
        if (set.h == INVALID_HANDLE_VALUE)
            throw std::runtime_error("HID enumeration failed");
        for (DWORD i = 0;; ++i) {
            SP_DEVICE_INTERFACE_DATA d{};
            d.cbSize = sizeof(d);
            if (!SetupDiEnumDeviceInterfaces(set.h, nullptr, &guid, i, &d)) {
                if (GetLastError() == ERROR_NO_MORE_ITEMS)
                    break;
                throw std::runtime_error("HID enumeration incomplete");
            }
            DWORD n = 0;
            SetupDiGetDeviceInterfaceDetailW(set.h, &d, nullptr, 0, &n, nullptr);
            if (n < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W))
                continue;
            std::vector<std::byte> buf(n);
            auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buf.data());
            detail->cbSize = sizeof(*detail);
            if (!SetupDiGetDeviceInterfaceDetailW(set.h, &d, detail, n, nullptr, nullptr))
                continue;
            Handle candidate;
            candidate.h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                      OPEN_EXISTING, 0, nullptr);
            if (candidate.h == INVALID_HANDLE_VALUE)
                continue;
            HIDD_ATTRIBUTES a{};
            a.Size = sizeof(a);
            if (!HidD_GetAttributes(candidate.h, &a) || a.VendorID != 0x0cf2 || a.ProductID != 0x5130)
                continue;
            PHIDP_PREPARSED_DATA pp = nullptr;
            if (!HidD_GetPreparsedData(candidate.h, &pp))
                continue;
            HIDP_CAPS c{};
            auto status = HidP_GetCaps(pp, &c);
            HidD_FreePreparsedData(pp);
            if (status != HIDP_STATUS_SUCCESS || c.UsagePage != 0xff5a || c.Usage != 1 ||
                c.FeatureReportByteLength != 11)
                continue;
            if (handle.h != INVALID_HANDLE_VALUE)
                throw std::runtime_error("Multiple ENE controllers");
            handle.h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (handle.h == INVALID_HANDLE_VALUE)
                throw std::runtime_error("ENE access denied");
        }
        if (handle.h == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Validated ENE controller not found");
    }

    void send(LedReport r) {
        if (!HidD_SetFeature(handle.h, r.data(), static_cast<ULONG>(r.size())))
            throw std::runtime_error("ENE SetFeature failed");
        Sleep(20);
    }
};
}

void set_lights(const std::vector<LedSettings> &settings, LedAvailability policy) {
    if (settings.empty())
        return;
    std::vector<LedReport> reports;
    reports.reserve(settings.size());
    unsigned masks[3]{};
    for (const auto &s : settings) {
        const auto t = s.target;
        reports.push_back(led_wire_effect(
            s, LedCaps{t, t == LedTarget::Keyboard ? 4u : 1u, t == LedTarget::Keyboard ? 0x7fbu : 0x3bu}));
        const auto bit = led_target_bit(s.target);
        unsigned i = bit == 1 ? 0 : bit == 2 ? 1 : 2;
        if (masks[i] & s.mask)
            throw std::invalid_argument("Overlapping LED zones");
        masks[i] |= s.mask;
    }
    (void)policy;
    OperationLock lock;
    Ene e;
    // PHN16-73 fixed targets. No A1/A3 traffic per write. Preserve the known wire encoding.
    std::optional<LedTarget> selected;
    for (size_t i = 0; i < reports.size(); ++i) {
        if (!selected || *selected != settings[i].target) {
            e.send(led_select(settings[i].target));
            selected = settings[i].target;
        }
        e.send(reports[i]);
    }
}
}
