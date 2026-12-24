#pragma once
// Historical v0.4.2 WDDM instance parser and busiest-engine aggregation,
// adapted to direct PDH counters rather than the WMI formatted provider.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <stdexcept>
#include <utility>
#include <tuple>
#include <vector>

namespace gpu_telemetry {
struct EngineKey {
    uint32_t high, low, phys, engine;
};

struct MemoryKey {
    uint32_t high, low, phys;
};

inline std::optional<EngineKey> parse_engine(const std::wstring &name) {
    static const std::wregex re(
        L"^pid_[0-9]+_luid_0x([0-9a-f]{1,8})_0x([0-9a-f]{1,8})_phys_([0-9]+)_eng_([0-9]+)_engtype_.*$",
        std::regex::icase);
    std::wsmatch m;
    if (!std::regex_match(name, m, re))
        return {};
    try {
        auto num = [&](int i, int base) {
            auto v = std::stoull(m[i].str(), nullptr, base);
            if (v > 0xffffffffULL)
                throw std::out_of_range("engine");
            return static_cast<uint32_t>(v);
        };
        return EngineKey{num(1, 16), num(2, 16), num(3, 10), num(4, 10)};
    } catch (...) {
        return {};
    }
}

inline std::optional<MemoryKey> parse_memory(const std::wstring &name) {
    static const std::wregex re(L"^luid_0x([0-9a-f]{1,8})_0x([0-9a-f]{1,8})_phys_([0-9]+)$",
                                std::regex::icase);
    std::wsmatch m;
    if (!std::regex_match(name, m, re))
        return {};
    try {
        auto num = [&](int i, int base) {
            auto v = std::stoull(m[i].str(), nullptr, base);
            if (v > 0xffffffffULL)
                throw std::out_of_range("memory");
            return static_cast<uint32_t>(v);
        };
        return MemoryKey{num(1, 16), num(2, 16), num(3, 10)};
    } catch (...) {
        return {};
    }
}

inline std::optional<unsigned> busiest(const std::vector<std::pair<EngineKey, double>> &rows, uint32_t high,
                                       uint32_t low) {
    std::map<std::pair<uint32_t, uint32_t>, double> sum;
    for (const auto &row : rows) {
        const auto &k = row.first;
        if (k.high != high || k.low != low)
            continue;
        if (!std::isfinite(row.second) || row.second < 0)
            return {};
        sum[{k.phys, k.engine}] += row.second;
    }
    if (sum.empty())
        return {};
    double result = 0;
    for (auto &row : sum)
        result = (std::max)(result, row.second);
    return static_cast<unsigned>(std::lround((std::min)(100.0, result)));
}

inline std::optional<unsigned> memory_percent(uint64_t used, uint64_t total) noexcept {
    if (!total)
        return {};
    return static_cast<unsigned>(
        std::lround((std::min)(100.0, 100.0 * static_cast<double>(used) / static_cast<double>(total))));
}

inline std::optional<unsigned> temperature_tenths(unsigned raw, bool powered) noexcept {
    if (!powered || raw == 0 || raw > 1250)
        return {};
    return (raw + 5) / 10;
}
}
