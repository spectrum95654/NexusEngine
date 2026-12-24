#pragma once
#include <array>
#include <string>
#include <string_view>
#include <charconv>
#include <stdexcept>

namespace cpu_presets {
using Values = std::array<unsigned, 26>;

inline constexpr bool dynamic(unsigned i) noexcept {
    return (i >= 8 && i < 12) || i == 12 || i == 14;
}

constexpr bool matches(const Values &a, const Values &b) noexcept {
    for (unsigned i = 0; i < a.size(); ++i)
        if (!dynamic(i) && a[i] != b[i])
            return false;
    return true;
}

inline constexpr Values reference{5, 5,  5, 5,   100, 100, 100, 100, 33, 33, 50, 50, 100,
                                  0, 10, 0, 100, 100, 100, 100, 2,   2,  5,  5,  5,  5};
inline constexpr std::array<Values, 7> presets{
    {reference,
     {5, 5, 5, 5, 60, 40, 50, 30, 100, 100, 100, 100, 10, 0, 10, 0, 100, 25, 100, 25, 0, 0, 4, 4, 4, 4},
     {0, 0, 0, 0, 80, 60, 70, 50, 80, 90, 90, 100, 10, 0, 10, 0, 100, 75, 100, 50, 0, 0, 4, 4, 4, 4},
     {5, 5, 5, 5, 100, 85, 90, 75, 50, 60, 60, 70, 25, 0, 10, 0, 100, 100, 100, 100, 3, 3, 4, 4, 5, 5},
     {5, 5, 5, 5, 100, 100, 100, 100, 33, 33, 50, 50, 32, 0, 10, 0, 100, 100, 100, 100, 4, 3, 5, 5, 5, 5},
     {5, 5, 5, 5, 100, 100, 100, 100, 15, 10, 25, 20, 100, 25, 32, 10, 100, 100, 100, 100, 2, 4, 5, 5, 2, 2},
     {5, 5, 5, 5, 100, 100, 100, 100, 0, 0, 0, 0, 100, 100, 100, 100, 100, 100, 100, 100, 2, 2, 2, 2, 2, 2}}};
inline constexpr const wchar_t *names[] = {L"Predeterminado de Windows",
                                           L"Powerbank",
                                           L"Ahorro máximo",
                                           L"Eficiencia",
                                           L"Equilibrado",
                                           L"Rendimiento",
                                           L"Máximo rendimiento",
                                           L"Personalizado 1",
                                           L"Personalizado 2"};

struct Settings {
    unsigned selected = 0;
    std::array<Values, 2> custom{reference, reference};
};

constexpr bool valid(const Values &v) {
    for (unsigned i = 0; i < 26; ++i)
        if (v[i] > (i < 20 ? 100u : i < 22 ? 6u : 5u))
            return false;
    for (unsigned i = 0; i < 4; ++i)
        if (!v[4 + i] || v[i] > v[4 + i] || (!dynamic(12 + i) && v[12 + i] > v[16 + i]))
            return false;
    return true;
}

inline std::string serialize(const Values &v) {
    if (!valid(v))
        throw std::invalid_argument("CPU preset");
    std::string s;
    for (auto n : v) {
        if (!s.empty())
            s += ',';
        s += std::to_string(n);
    }
    return s;
}

inline Values parse(std::string_view s) {
    Values v{};
    for (unsigned i = 0; i < v.size(); ++i) {
        auto pos = s.find(',');
        auto t = s.substr(0, pos);
        auto r = std::from_chars(t.data(), t.data() + t.size(), v[i]);
        if (t.empty() || r.ec != std::errc{} || r.ptr != t.data() + t.size() ||
            ((pos == s.npos) != (i == v.size() - 1)))
            throw std::runtime_error("CPU preset format");
        if (pos != s.npos)
            s.remove_prefix(pos + 1);
    }
    if (!valid(v))
        throw std::runtime_error("CPU preset bounds");
    return v;
}

// Save only the twenty owned fields; retain compatibility with old 26-value files.
inline std::string serialize_owned(const Values &v) {
    if (!valid(v))
        throw std::invalid_argument("CPU preset");
    std::string out;
    for (unsigned i = 0; i < v.size(); ++i)
        if (!dynamic(i)) {
            if (!out.empty())
                out += ',';
            out += std::to_string(v[i]);
        }
    return out;
}

inline Values parse_owned(std::string_view s) {
    unsigned commas = 0;
    for (auto c : s)
        if (c == ',')
            ++commas;
    if (commas == 25) {
        auto v = parse(s);
        for (unsigned i = 0; i < v.size(); ++i)
            if (dynamic(i))
                v[i] = reference[i];
        return v;
    }
    if (commas != 19)
        throw std::runtime_error("CPU preset format");
    Values v = reference;
    for (unsigned i = 0; i < v.size(); ++i)
        if (!dynamic(i)) {
            auto pos = s.find(',');
            auto t = s.substr(0, pos);
            auto r = std::from_chars(t.data(), t.data() + t.size(), v[i]);
            if (t.empty() || r.ec != std::errc{} || r.ptr != t.data() + t.size())
                throw std::runtime_error("CPU preset format");
            if (pos != s.npos)
                s.remove_prefix(pos + 1);
        }
    if (!valid(v))
        throw std::runtime_error("CPU preset bounds");
    return v;
}

inline std::string encode(const Settings &s) {
    if (s.selected >= 9)
        throw std::invalid_argument("CPU selection");
    return "Selected=" + std::to_string(s.selected) + "\nCustom1=" + serialize_owned(s.custom[0]) +
           "\nCustom2=" + serialize_owned(s.custom[1]) + "\n";
}
}
