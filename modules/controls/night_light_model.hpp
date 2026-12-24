#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <optional>
#include <algorithm>

namespace night_light_model {
using Bytes = std::vector<std::uint8_t>;

struct Reader {
    const Bytes &b;
    std::size_t pos = 0, end = 0;

    bool take(unsigned v) {
        return pos < end && b[pos++] == v;
    }

    bool var(std::uint64_t &n) {
        n = 0;
        for (unsigned i = 0; i < 10 && pos < end; ++i) {
            auto x = b[pos++];
            if (i == 9 && x > 1)
                return false;
            n |= std::uint64_t(x & 127) << (7 * i);
            if (!(x & 128))
                return i == 0 || x != 0;
        }
        return false;
    }

    bool magic() {
        return take(0x43) && take(0x42) && take(1) && take(0);
    }
};

struct State {
    bool active = false, usable = true;
    std::uint64_t stamp = 0, cause = 0, transition = 0;
};

// Accept only the known, complete CompactBinary v1 state envelope. Unknown fields
// disable the control instead of guessing offsets or losing future fields.
inline std::optional<State> decode(const Bytes &b) {
    Reader r{b, 0, b.size()};
    State s;
    std::uint64_t size = 0;
    if (b.size() > 512 || !r.magic() || !r.take(0x0a) || !r.take(2) || !r.take(1) || !r.take(0) ||
        !r.take(0x2a) || !r.take(6) || !r.var(s.stamp) || !r.take(0x2a) || !r.take(0x2b) || !r.take(0x0e) ||
        !r.var(size) || size < 5 || size > r.end - r.pos || r.end - r.pos - size != 3)
        return {};
    const auto outer = r.end;
    r.end = r.pos + static_cast<std::size_t>(size);
    if (!r.magic())
        return {};
    if (r.pos < r.end && b[r.pos] == 0x10) {
        ++r.pos;
        std::uint64_t v;
        if (!r.var(v) || v != 0)
            return {};
        s.active = true;
    }
    if (r.pos < r.end && b[r.pos] == 0xd0) {
        ++r.pos;
        if (!r.take(10) || !r.var(s.cause) || s.cause > 2 || (s.cause & 1))
            return {};
    }
    if (r.pos < r.end && b[r.pos] == 0xc6) {
        ++r.pos;
        if (!r.take(20) || !r.var(s.transition))
            return {};
    }
    if (r.pos < r.end && b[r.pos] == 0xc2) {
        ++r.pos;
        if (!r.take(30) || r.pos >= r.end || b[r.pos] > 1)
            return {};
        s.usable = b[r.pos++] != 0;
    }
    if (!r.take(0) || r.pos != r.end)
        return {};
    r.end = outer;
    if (!r.take(0) || !r.take(0) || !r.take(0) || r.pos != r.end)
        return {};
    return s;
}

inline void append_var(Bytes &b, std::uint64_t n) {
    while (n >= 128) {
        b.push_back(static_cast<std::uint8_t>((n & 127) | 128));
        n >>= 7;
    }
    b.push_back(static_cast<std::uint8_t>(n));
}

inline Bytes encode(const State &s) {
    Bytes inner{0x43, 0x42, 1, 0};
    if (s.active)
        inner.insert(inner.end(), {0x10, 0});
    if (s.cause) {
        inner.insert(inner.end(), {0xd0, 10});
        append_var(inner, s.cause);
    }
    if (s.transition) {
        inner.insert(inner.end(), {0xc6, 20});
        append_var(inner, s.transition);
    }
    if (!s.usable)
        inner.insert(inner.end(), {0xc2, 30, 0});
    inner.push_back(0);
    Bytes b{0x43, 0x42, 1, 0, 0x0a, 2, 1, 0, 0x2a, 6};
    append_var(b, s.stamp);
    b.insert(b.end(), {0x2a, 0x2b, 0x0e});
    append_var(b, inner.size());
    b.insert(b.end(), inner.begin(), inner.end());
    b.insert(b.end(), {0, 0, 0});
    return b;
}

inline std::optional<Bytes> toggle(const Bytes &b, std::uint64_t filetime, std::uint64_t cloud_stamp) {
    auto s = decode(b);
    constexpr std::uint64_t epoch = 116444736000000000ull;
    if (!s || !s->usable || filetime < epoch || s->stamp == UINT64_MAX || cloud_stamp == UINT64_MAX)
        return {};
    auto now = (filetime - epoch) / 10000000ull;
    auto floor = std::max(s->stamp, cloud_stamp);
    if (floor > now && floor - now > 86400)
        return {};
    s->stamp = std::max<std::uint64_t>(now, floor + 1);
    s->active = !s->active;
    s->cause = 2;
    s->transition = filetime;
    return encode(*s);
}

inline std::optional<std::uint64_t> cloud_timestamp(const Bytes &b) {
    Reader r{b, 0, b.size()};
    std::uint64_t t = 0;
    if (!r.magic() || !r.take(0x0a) || !r.take(0) || !r.take(0x26) || !r.var(t) || !r.take(0) ||
        r.pos != r.end)
        return {};
    return t;
}
}
