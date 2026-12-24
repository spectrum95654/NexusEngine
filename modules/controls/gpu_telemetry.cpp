#include "gpu_telemetry.hpp"
#include "gpu_model.hpp"
#include <windows.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <wrl/client.h>
#include <vector>
#include <cstddef>
#include <limits>

namespace gpu_telemetry {
namespace {
using Microsoft::WRL::ComPtr;

// DXGI inventory revived from v0.4.2; select exactly one NVIDIA adapter
// (this application's target is the PHN16-73, not GPU index zero).
std::optional<DXGI_ADAPTER_DESC1> adapter() {
    ComPtr<IDXGIFactory1> f;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(f.GetAddressOf()))))
        return {};
    std::optional<DXGI_ADAPTER_DESC1> result;
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> a;
        auto hr = f->EnumAdapters1(i, a.GetAddressOf());
        if (hr == DXGI_ERROR_NOT_FOUND)
            break;
        if (FAILED(hr))
            return {};
        DXGI_ADAPTER_DESC1 d{};
        if (FAILED(a->GetDesc1(&d)))
            continue;
        if (d.VendorId != 0x10de || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
            continue;
        if (result)
            return {};
        result = d;
    }
    return result;
}

bool valid(DWORD status) {
    return status == PDH_CSTATUS_VALID_DATA || status == PDH_CSTATUS_NEW_DATA;
}

template <class Fn> void array(PDH_HCOUNTER h, DWORD format, Fn fn) {
    if (!h)
        return;
    DWORD bytes = 0, count = 0;
    if (PdhGetFormattedCounterArrayW(h, format, &bytes, &count, nullptr) != PDH_MORE_DATA || !bytes ||
        bytes > 16u * 1024u * 1024u)
        return;
    std::vector<std::max_align_t> buf((bytes + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    auto *items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(buf.data());
    if (PdhGetFormattedCounterArrayW(h, format, &bytes, &count, items) != ERROR_SUCCESS)
        return;
    for (DWORD i = 0; i < count; ++i)
        if (items[i].szName && valid(items[i].FmtValue.CStatus))
            fn(std::wstring(items[i].szName), items[i].FmtValue);
}
}

struct Meter::Impl {
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER engine = nullptr, dedicated = nullptr, shared = nullptr;
    std::optional<DXGI_ADAPTER_DESC1> gpu;

    Impl() {
        gpu = adapter();
        if (!gpu || PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS)
            return;
        auto add = [&](const wchar_t *path, PDH_HCOUNTER &counter) {
            if (PdhAddEnglishCounterW(query, path, 0, &counter) != ERROR_SUCCESS)
                counter = nullptr;
        };
        add(L"\\GPU Engine(*)\\Utilization Percentage", engine);
        add(L"\\GPU Adapter Memory(*)\\Dedicated Usage", dedicated);
        add(L"\\GPU Adapter Memory(*)\\Shared Usage", shared);
    }

    ~Impl() {
        if (query)
            PdhCloseQuery(query);
    }
};

Meter::Meter() = default;
Meter::~Meter() = default;

Sample Meter::Read() {
    Sample out;
    try {
        if (!impl_)
            impl_ = std::make_unique<Impl>();
        auto &m = *impl_;
        if (!m.gpu) {
            out.native_temperature_answered = true;
            return out;
        }
        const auto &d = *m.gpu;
        out.total = d.DedicatedVideoMemory;
        out.shared_total = d.SharedSystemMemory;

        if (!m.query || PdhCollectQueryData(m.query) != ERROR_SUCCESS)
            return out;
        const uint32_t high = static_cast<uint32_t>(d.AdapterLuid.HighPart),
                       low = static_cast<uint32_t>(d.AdapterLuid.LowPart);
        std::vector<std::pair<EngineKey, double>> rows;
        array(m.engine, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100,
              [&](const std::wstring &name, const PDH_FMT_COUNTERVALUE &v) {
                  if (auto k = parse_engine(name))
                      rows.emplace_back(*k, v.doubleValue);
              });
        out.utilization = busiest(rows, high, low);
        auto memory = [&](PDH_HCOUNTER counter) -> std::optional<uint64_t> {
            std::optional<uint64_t> value;
            bool ambiguous = false;
            array(counter, PDH_FMT_LARGE, [&](const std::wstring &name, const PDH_FMT_COUNTERVALUE &v) {
                auto k = parse_memory(name);
                if (!k || k->high != high || k->low != low || k->phys != 0 || v.largeValue < 0)
                    return;
                if (value)
                    ambiguous = true;
                else
                    value = static_cast<uint64_t>(v.largeValue);
            });
            return ambiguous ? std::nullopt : value;
        };
        out.used = memory(m.dedicated);
        out.shared_used = memory(m.shared);
    } catch (...) {}
    return out;
}
}
