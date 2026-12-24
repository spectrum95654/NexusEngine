#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <utility>

namespace audio_display {
// The shared-mode endpoint format is a little-endian WAVEFORMATEX blob.
// For extensible PCM use valid bits, not padding in the sample container.
struct Format {
    unsigned channels = 0, bits = 0, hz = 0;

    explicit operator bool() const noexcept {
        return channels && bits && hz;
    }

    std::uint64_t pcm_bps() const noexcept {
        return std::uint64_t(channels) * bits * hz;
    }
};

inline Format parse(const unsigned char *p, std::size_t n) noexcept {
    if (!p || n < 16)
        return {};
    auto u16 = [p](std::size_t i) { return unsigned(p[i]) | (unsigned(p[i + 1]) << 8); };
    auto u32 = [p](std::size_t i) {
        return std::uint32_t(p[i]) | (std::uint32_t(p[i + 1]) << 8) | (std::uint32_t(p[i + 2]) << 16) |
               (std::uint32_t(p[i + 3]) << 24);
    };
    unsigned tag = u16(0), channels = u16(2), hz = u32(4), container = u16(14), bits = container;
    if (tag == 0xfffe) {
        if (n < 40 || u16(16) < 22 || n < 18u + u16(16))
            return {};
        // KSDATAFORMAT_SUBTYPE_PCM / IEEE_FLOAT: standard wave-tag GUID suffix.
        constexpr unsigned char tail[] = {0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
        for (std::size_t i = 0; i < sizeof(tail); ++i)
            if (p[26 + i] != tail[i])
                return {};
        tag = u16(24);
        bits = u16(18);
        if (!bits)
            bits = container;
    }
    if ((tag != 1 && tag != 3) || !channels || !hz || !bits || bits > container || container > 64 ||
        container % 8 || u16(12) != channels * (container / 8))
        return {};
    return {channels, bits, hz};
}

inline std::wstring per_thousand(std::uint64_t value) {
    auto s = std::to_wstring(value / 1000);
    auto rem = value % 1000;
    if (rem) {
        auto decimal = std::to_wstring(1000 + rem).substr(1);
        while (decimal.back() == L'0')
            decimal.pop_back();
        s += L"," + decimal;
    }
    return s;
}

inline std::wstring label(const Format &f) {
    if (!f)
        return L"—";
    return std::to_wstring(f.channels) + (f.channels == 1 ? L" canal · " : L" canales · ") +
           std::to_wstring(f.bits) + L" bits · " + per_thousand(f.pcm_bps()) + L" kbps · " +
           per_thousand(f.hz) + L" kHz";
}

// Session instance IDs are command targets. Stable IDs are only for visual
// matching; never apply a cached volume to a newly created session.
// Preserve existing order, retain unmatched rows only inside recovery, and
// use the fresh session's real volume/mute and instance ID whenever matched.
template <class Value>
std::vector<std::size_t> match_sessions(const std::vector<Value> &previous, const std::vector<Value> &live) {
    std::vector<bool> used(live.size());
    std::vector<std::size_t> matches(previous.size(), live.size());
    for (std::size_t i = 0; i < previous.size(); ++i)
        for (std::size_t j = 0; j < live.size(); ++j)
            if (!used[j] && previous[i].id == live[j].id) {
                matches[i] = j;
                used[j] = true;
                break;
            }
    for (std::size_t i = 0; i < previous.size(); ++i)
        if (matches[i] == live.size() && !previous[i].stable.empty())
            for (std::size_t j = 0; j < live.size(); ++j)
                if (!used[j] && previous[i].stable == live[j].stable) {
                    matches[i] = j;
                    used[j] = true;
                    break;
                }
    return matches;
}

template <class Value>
std::vector<Value> reconcile(const std::vector<Value> &previous, std::vector<Value> live, bool retain) {
    std::vector<Value> out;
    out.reserve(previous.size() + live.size());
    const auto matches = match_sessions(previous, live);
    std::vector<bool> used(live.size());
    for (auto j : matches)
        if (j < live.size())
            used[j] = true;
    for (std::size_t i = 0; i < previous.size(); ++i) {
        if (matches[i] < live.size())
            out.push_back(std::move(live[matches[i]]));
        else if (retain) {
            auto old = previous[i];
            old.stale = true;
            out.push_back(std::move(old));
        }
    }
    for (std::size_t j = 0; j < live.size(); ++j)
        if (!used[j])
            out.push_back(std::move(live[j]));
    return out;
}
}
