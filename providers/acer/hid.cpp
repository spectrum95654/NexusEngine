#include "nexus/devices/protocols.hpp"
#include "nexus/providers/acer/hid.hpp"
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <setupapi.h>
#include <vector>
#include <cwctype>
#include <stdexcept>
#include <cstddef>

namespace nexus {
HidCollection::HidCollection(bool button) : button_(button) {
    GUID guid{};
    HidD_GetHidGuid(&guid);
    auto set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
        throw std::runtime_error("HID enumeration failed");
    try {
        for (DWORD i = 0;; ++i) {
            SP_DEVICE_INTERFACE_DATA d{};
            d.cbSize = sizeof(d);
            if (!SetupDiEnumDeviceInterfaces(set, nullptr, &guid, i, &d)) {
                if (GetLastError() == ERROR_NO_MORE_ITEMS)
                    break;
                throw std::runtime_error("HID enumeration incomplete");
            }
            DWORD size = 0;
            SetupDiGetDeviceInterfaceDetailW(set, &d, nullptr, 0, &size, nullptr);
            if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W))
                continue;
            std::vector<std::byte> buf(size);
            auto detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buf.data());
            detail->cbSize = sizeof(*detail);
            if (!SetupDiGetDeviceInterfaceDetailW(set, &d, detail, size, nullptr, nullptr))
                continue;
            std::wstring path(detail->DevicePath), lower = path;
            for (auto &c : lower)
                c = static_cast<wchar_t>(towlower(c));
            if (lower.find(button ? L"1025174b&col06" : L"1025174b&col01") == std::wstring::npos)
                continue;
            HANDLE h = CreateFileW(path.c_str(), button ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                   button ? FILE_FLAG_OVERLAPPED : 0, nullptr);
            if (h == INVALID_HANDLE_VALUE)
                continue;
            HIDD_ATTRIBUTES a{};
            a.Size = sizeof(a);
            PHIDP_PREPARSED_DATA pp = nullptr;
            HIDP_CAPS caps{};
            const auto &endpoint=button ? devices::button : devices::features;
            bool valid=HidD_GetAttributes(h,&a) && a.VendorID==endpoint.vendor &&
                       a.ProductID==endpoint.product && HidD_GetPreparsedData(h,&pp);
            if(valid)
                valid=HidP_GetCaps(pp,&caps)==HIDP_STATUS_SUCCESS &&
                      endpoint.accepts(a.VendorID,a.ProductID,caps.UsagePage,caps.Usage,
                          button ? caps.InputReportByteLength : caps.FeatureReportByteLength);
            if (pp)
                HidD_FreePreparsedData(pp);
            if (!valid) {
                CloseHandle(h);
                continue;
            }
            if (h_ != INVALID_HANDLE_VALUE) {
                CloseHandle(h);
                throw std::runtime_error("Multiple matching HID collections");
            }
            h_ = h;
        }
        if (h_ == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Validated HID collection not available");
    } catch (...) {
        SetupDiDestroyDeviceInfoList(set);
        if (h_ != INVALID_HANDLE_VALUE)
            CloseHandle(h_);
        throw;
    }
    SetupDiDestroyDeviceInfoList(set);
}

HidCollection::~HidCollection() {
    if (h_ != INVALID_HANDLE_VALUE)
        CloseHandle(h_);
}

void HidCollection::send_feature(Report tx) {
    if (button_)
        throw std::logic_error("Wrong HID collection");
    if (!HidD_SetFeature(h_, tx.data(), static_cast<ULONG>(tx.size())))
        throw std::runtime_error("HidD_SetFeature failed; Win32=" + std::to_string(GetLastError()));
}

Report HidCollection::receive_feature() {
    if (button_)
        throw std::logic_error("Wrong HID collection");
    Report rx{};
    rx[0] = 0xa0;
    if (!HidD_GetFeature(h_, rx.data(), static_cast<ULONG>(rx.size())))
        throw std::runtime_error("HidD_GetFeature failed; Win32=" + std::to_string(GetLastError()));
    return rx;
}

Report HidCollection::exchange(Report tx, DWORD settle_ms) {
    send_feature(tx);
    Sleep(settle_ms);
    return receive_feature();
}

bool HidCollection::wait_profile_button(DWORD timeout, HANDLE stop) {
    if (!button_)
        throw std::logic_error("Wrong HID collection");

    struct Event {
        HANDLE h;

        ~Event() {
            if (h)
                CloseHandle(h);
        }
    } event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};

    if (!event.h)
        throw std::runtime_error("CreateEvent failed");
    const ULONGLONG start = GetTickCount64();
    bool first = true;
    for (;;) {
        if (stop && WaitForSingleObject(stop, 0) == WAIT_OBJECT_0)
            return false;
        const ULONGLONG elapsed = GetTickCount64() - start;
        if (!first && timeout != INFINITE && elapsed >= timeout)
            return false;
        first = false;
        const DWORD remaining =
            timeout == INFINITE ? INFINITE : (elapsed >= timeout ? 0 : static_cast<DWORD>(timeout - elapsed));
        OVERLAPPED ov{};
        ov.hEvent = event.h;
        ResetEvent(event.h);
        uint8_t buf[3]{};
        DWORD n = 0;
        BOOL ok = ReadFile(h_, buf, static_cast<DWORD>(sizeof(buf)), nullptr, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            HANDLE handles[] = {ov.hEvent, stop};
            auto wait = WaitForMultipleObjects(stop ? 2 : 1, handles, FALSE, remaining);
            if (wait != WAIT_OBJECT_0) {
                // CancelIoEx only requests cancellation. Drain the outstanding read before
                // releasing the OVERLAPPED and its stack buffer, even on driver errors.
                CancelIoEx(h_, &ov);
                GetOverlappedResult(h_, &ov, &n, TRUE);
                if (wait == WAIT_TIMEOUT || (stop && wait == WAIT_OBJECT_0 + 1))
                    return false;
                throw std::runtime_error("HID wait failed");
            }
            ok = GetOverlappedResult(h_, &ov, &n, FALSE);
        } else if (ok) {
            ok = GetOverlappedResult(h_, &ov, &n, FALSE);
        }
        if (!ok || n == 0)
            throw std::runtime_error("HID input read failed");
        if (is_profile_button_report(buf, n))
            return true;
        // Unrelated report: continue waiting with the original deadline.
    }
}
}
