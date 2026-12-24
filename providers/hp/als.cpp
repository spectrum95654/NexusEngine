// Protocol ported from HP Extension v2 onto the unified WMI Core.
#include "nexus/devices/protocols.hpp"
#include "nexus/providers/hp/als.hpp"
#include "nexus/core/wmi.hpp"
#include <memory>
#include <string>

namespace nexus::hp::als {
namespace {
using Bytes = std::vector<uint8_t>;
constexpr auto lane = wmi::Lane::Platform;
constexpr auto root = wmi::Namespace::Wmi;

// One read (command 1) or write (command 2). Returns the state for reads.
uint64_t command(const std::wstring &path, uint64_t id, uint64_t value) {
    auto data = std::make_shared<wmi::Object>();
    data->properties = {{L"__CLASS", std::wstring(L"hpqBDataIn")},
                        {L"Sign", Bytes{0x53, 0x45, 0x43, 0x55}},
                        {L"CommandType", uint64_t{3}},
                        {L"Size", uint64_t{4}},
                        {L"Command", id},
                        {L"hpqBData", Bytes{static_cast<uint8_t>(value), 0, 0, 0}}};
    const auto out = wmi::invoke(lane, root, nexus::devices::hp_als_class, path, L"hpqBIOSInt4",
                                 {{L"InData", std::shared_ptr<const wmi::Object>(std::move(data))}},
                                 id == 1 ? wmi::Access::Read : wmi::Access::Write);
    if (!out)
        throw wmi::Error("ALS: no output", E_FAIL);
    // Some providers omit ReturnValue; OutData is validated independently.
    if (const auto *ret = out->find(L"ReturnValue")) {
        const auto *flag = std::get_if<bool>(ret);
        if (!std::holds_alternative<std::monostate>(*ret) && !(flag && *flag))
            throw wmi::Error("ALS: method failed", E_FAIL);
    }
    const auto *response = out->object(L"OutData");
    if (!response || response->number(L"rwReturnCode") != 0)
        throw wmi::Error("ALS: firmware rejected the command", E_FAIL);
    const auto *sign = response->bytes(L"Sign");
    if (!sign || sign->size() < 4 || (*sign)[0] != 'P' || (*sign)[1] != 'A' || (*sign)[2] != 'S' ||
        (*sign)[3] != 'S')
        throw wmi::Error("ALS: bad signature", E_FAIL);
    if (id != 1)
        return 0;
    const auto *bytes = response->bytes(L"Data");
    if (!bytes || bytes->size() < 4)
        throw wmi::Error("ALS: short data", E_FAIL);
    return uint64_t((*bytes)[0]) | (uint64_t((*bytes)[1]) << 8) | (uint64_t((*bytes)[2]) << 16) |
           (uint64_t((*bytes)[3]) << 24);
}

// desired: -2 read only, -1 toggle, 0/1 set.
HRESULT access(int desired, bool &enabled) noexcept {
    try {
        wmi::run(lane, [&] {
            const auto items = wmi::query(lane, root, L"SELECT * FROM hpqBIntM WHERE Active=TRUE");
            if (items.empty())
                throw wmi::Error("ALS: provider not present", E_NOINTERFACE);
            const auto path = items.front().text(L"__PATH");
            auto state = command(path, 1, 0);
            if (state > 1)
                throw wmi::Error("ALS: state out of range", E_FAIL);
            const uint64_t target = desired == -2   ? state
                                    : desired == -1 ? 1 - state
                                                    : static_cast<uint64_t>(desired);
            if (target != state) {
                command(path, 2, target);
                state = command(path, 1, 0);
                if (state != target)
                    throw wmi::Error("ALS: verification failed", E_FAIL);
            }
            enabled = state != 0;
        });
        return S_OK;
    } catch (const wmi::Error &e) {
        OutputDebugStringA(e.what());
        return FAILED(e.code()) ? e.code() : E_FAIL;
    } catch (const std::exception &e) {
        OutputDebugStringA(e.what());
        return E_FAIL;
    } catch (...) {
        return E_FAIL;
    }
}
}

HRESULT read(bool &enabled) noexcept {
    return access(-2, enabled);
}

HRESULT set(bool enabled) noexcept {
    bool result = false;
    return access(enabled ? 1 : 0, result);
}

HRESULT toggle(bool &enabled) noexcept {
    return access(-1, enabled);
}
}
