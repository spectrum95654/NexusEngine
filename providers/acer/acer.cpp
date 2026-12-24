#include "nexus/providers/acer/acer.hpp"
#include <cwchar>

namespace nexus::acer {
namespace {
constexpr auto ns = wmi::Namespace::Wmi;
constexpr auto platform = wmi::Lane::Platform;
constexpr wchar_t apge[] = L"ACPI\\PNP0C14\\APGe_0";
constexpr wchar_t battery[] = L"BatteryControl";

// Any failure forces rediscovery of the class and instance next time.
template <class F> auto transaction(wmi::Lane lane, const wchar_t *cls, F &&work) {
    return wmi::run(lane, [&] {
        try {
            return work();
        } catch (...) {
            wmi::invalidate(lane, ns, cls);
            throw;
        }
    });
}

bool status_checked(const wchar_t *cls, const wchar_t *method) {
    if (std::wcscmp(cls, L"AcerGamingFunction") != 0)
        return false;
    for (const auto *m : {L"GetGamingFanBehavior", L"SetGamingFanBehavior", L"GetGamingFanSpeed",
                          L"SetGamingFanSpeed", L"GetGamingSysInfo"})
        if (std::wcscmp(method, m) == 0)
            return true;
    return false;
}

std::vector<wmi::Argument> battery_arguments(const wchar_t *method, bool write, unsigned mask,
                                             bool enabled) {
    using wmi::Type;
    std::vector<wmi::Parameter> expected{
        {L"uBatteryNo", Type::UInt8},
        {write ? L"uFunctionMask" : L"uFunctionQuery", Type::UInt8},
        {write ? L"uReservedIn" : L"uReserved", Type::UInt8Array}};
    if (write)
        expected.push_back({L"uFunctionStatus", Type::UInt8});
    const auto actual = wmi::input_parameters(platform, ns, battery, method);
    if (actual.size() != expected.size())
        throw std::runtime_error("Battery signature count");
    for (const auto &e : expected) {
        bool found = false;
        for (const auto &a : actual)
            found = found || (!_wcsicmp(a.name.c_str(), e.name.c_str()) && a.type == e.type);
        if (!found)
            throw std::runtime_error("Unexpected BatteryControl input type; no write");
    }
    std::vector<wmi::Argument> arguments{
        {L"uBatteryNo", uint64_t{1}},
        {expected[1].name, static_cast<uint64_t>(mask)},
        {expected[2].name, std::vector<uint8_t>(write ? 5 : 2, 0)}};
    if (write)
        arguments.push_back({L"uFunctionStatus", uint64_t{enabled ? 1u : 0u}});
    return arguments;
}

void battery_set_function(unsigned mask, bool enabled) {
    transaction(platform, battery, [&] {
        const auto path = wmi::instance_path(platform, ns, battery, apge);
        const auto method = L"SetBatteryHealthControl";
        const auto out = wmi::invoke(platform, ns, battery, path, method,
                                     battery_arguments(method, true, mask, enabled), wmi::Access::Write);
        if (!out)
            throw std::runtime_error("Battery write output missing");
        if (out->number(L"uReturn") != 0 || out->number(L"uReservedOut") != 0)
            throw std::runtime_error("Battery firmware returned error");
    });
}
}

uint64_t call(wmi::Lane lane, const wchar_t *cls, const wchar_t *method, uint64_t value, bool write,
              const wchar_t *output) {
    return transaction(lane, cls, [&]() -> uint64_t {
        const auto path = wmi::instance_path(lane, ns, cls, apge);
        const auto inputs = wmi::input_parameters(lane, ns, cls, method);
        const bool usb_write =
            write && std::wcscmp(cls, L"APGeAction") == 0 && std::wcscmp(method, L"SetFunction") == 0;
        const auto wanted = write ? wmi::Type::UInt64 : wmi::Type::UInt32;
        if (inputs.size() != 1 ||
            !(inputs[0].type == wanted || (usb_write && inputs[0].type == wmi::Type::UInt32)) ||
            (inputs[0].type == wmi::Type::UInt32 && value > 0xffffffffULL))
            throw std::runtime_error("Unexpected Acer method signature");
        const auto out = wmi::invoke(lane, ns, cls, path, method, {{inputs[0].name, value}},
                                     write ? wmi::Access::Write : wmi::Access::Read);
        if (!out)
            throw std::runtime_error("No Acer response");
        if (status_checked(cls, method))
            if (const auto *status = out->find(L"ReturnValue"))
                if (const auto *ok = std::get_if<bool>(status); ok && !*ok)
                    throw std::runtime_error("Acer method returned false");
        const auto raw = out->number(output);
        if (write ? raw != 0 : (raw & 255) != 0)
            throw std::runtime_error("Acer returned error");
        return raw;
    });
}

std::optional<double> battery_temperature() {
    return transaction(platform, battery, [&]() -> std::optional<double> {
        const auto path = wmi::instance_path(platform, ns, battery, apge);
        const auto method = L"GetBattInfoInterface";
        unsigned matched = 0;
        for (const auto &p : wmi::input_parameters(platform, ns, battery, method))
            if ((!_wcsicmp(p.name.c_str(), L"uBatteryNo") ||
                 !_wcsicmp(p.name.c_str(), L"uBatteryInfoIndex")) &&
                p.type == wmi::Type::UInt32)
                ++matched;
        if (matched != 2)
            throw std::runtime_error("Unexpected BatteryControl input type");
        const auto out = wmi::invoke(platform, ns, battery, path, method,
                                     {{L"uBatteryNo", uint64_t{1}}, {L"uBatteryInfoIndex", uint64_t{0x08}}},
                                     wmi::Access::Read);
        if (!out)
            return std::nullopt;
        std::optional<bool> success;
        // The PHN16-73 DCOM provider returns only uReturn (UInt32).
        // Do not treat a missing status as failure when ExecMethod succeeded.
        if (const auto *status = out->find(L"ReturnValue")) {
            if (const auto *flag = std::get_if<bool>(status))
                success = *flag;
            else if (!std::holds_alternative<std::monostate>(*status))
                return std::nullopt;
        }
        if (success && !*success)
            return std::nullopt;
        return acer_battery_temperature_c(success, out->number(L"uReturn"));
    });
}

BatteryLimit battery_limit() {
    return transaction(platform, battery, [&] {
        const auto path = wmi::instance_path(platform, ns, battery, apge);
        const auto method = L"GetBatteryHealthControlStatus";
        const auto out = wmi::invoke(platform, ns, battery, path, method,
                                     battery_arguments(method, false, 1, false), wmi::Access::Read);
        if (!out)
            throw std::runtime_error("Battery output missing");
        const auto *ret = out->bytes(L"uReturn");
        const auto *st = out->bytes(L"uFunctionStatus");
        if (!ret || ret->size() != 2 || !st || st->size() != 5)
            throw std::runtime_error("Battery output shape");
        const auto flags = out->number(L"uFunctionList");
        if ((*ret)[0] || (*ret)[1] || !(flags & 1) || flags > 255 || (*st)[0] > 1)
            throw std::runtime_error("Battery response not supported");
        BatteryLimit limit{static_cast<unsigned>(flags), {}};
        for (unsigned i = 0; i < 5; ++i)
            limit.status[i] = (*st)[i];
        return limit;
    });
}

void battery_set_limit(bool enabled) {
    battery_set_function(1, enabled);
}

void battery_set_calibration(bool enabled) {
    battery_set_function(2, enabled);
}
}
