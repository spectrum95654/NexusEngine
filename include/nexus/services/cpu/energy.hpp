#pragma once
#include "cpu_power.hpp"
#include "cpu_presets.hpp"
#include <stdexcept>

namespace nexus::energy {
using cpu_presets::Values;
inline constexpr GUID parking_min = {
    0x0cc5b647, 0xc1df, 0x4637, {0x89, 0x1a, 0xde, 0xc3, 0x5c, 0x31, 0x85, 0x83}};
inline constexpr GUID parking_max = {
    0xea062031, 0x0e34, 0x4ff1, {0x9b, 0x6d, 0xeb, 0x10, 0x59, 0x33, 0x40, 0x28}};
inline constexpr GUID short_sched = {
    0xbae08b81, 0x2d5e, 0x4688, {0xad, 0x6a, 0x13, 0x24, 0x33, 0x56, 0x65, 0x4b}};
inline constexpr GUID long_sched = {
    0x93b8b6dc, 0x0698, 0x4d1c, {0x9e, 0xe4, 0x06, 0x44, 0xe9, 0x00, 0xc8, 0x5d}};

inline GUID id(unsigned i) {
    if (i >= 20)
        return i < 22 ? cpu_power::ids[3] : i < 24 ? short_sched : long_sched;
    const auto row = i / 4;
    auto g = row < 3 ? cpu_power::ids[row] : row == 3 ? parking_min : parking_max;
    if (i % 2)
        ++g.Data4[7];
    return g;
}

inline bool ac(unsigned i) {
    return i < 20 ? i % 4 < 2 : i % 2 == 0;
}

inline GUID active() {
    GUID *p = nullptr;
    if (PowerGetActiveScheme(nullptr, &p) != ERROR_SUCCESS || !p)
        throw std::runtime_error("Active power plan");
    auto g = *p;
    LocalFree(p);
    return g;
}

inline GUID personality(const GUID &scheme) {
    constexpr GUID balanced = {0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}},
                   high = {0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}},
                   saver = {0xa1841308, 0x3541, 0x4fab, {0xbc, 0x81, 0xf7, 0x15, 0x56, 0xf2, 0x0b, 0x4a}};
    if (cpu_power::same(scheme, balanced) || cpu_power::same(scheme, high) || cpu_power::same(scheme, saver))
        return scheme;
    GUID g{};
    DWORD bytes = sizeof(g), type = 0;
    if (PowerReadACValue(nullptr, &scheme, &NO_SUBGROUP_GUID, &GUID_POWERSCHEME_PERSONALITY, &type,
                         reinterpret_cast<UCHAR *>(&g), &bytes) != ERROR_SUCCESS ||
        bytes != sizeof(g))
        throw std::runtime_error("Power scheme personality");
    return g;
}

enum class Scope { Full, Primary };
inline bool owned(unsigned i,Scope scope) noexcept {
    if (scope==Scope::Primary) return (i<20 && i%2==0) || i==20 || i==21;
    return !cpu_presets::dynamic(i);
}
using Mask=unsigned;
inline constexpr Mask all_fields=(1u<<26)-1;
inline Mask supported(const GUID& scheme,Scope scope){
    Mask mask=0;
    for(unsigned i=0;i<26;++i){
        if(!owned(i,scope))continue;
        GUID g=id(i);DWORD value=0;
        auto rc=ac(i)?PowerReadACValueIndex(nullptr,&scheme,&cpu_power::subgroup,&g,&value):
                      PowerReadDCValueIndex(nullptr,&scheme,&cpu_power::subgroup,&g,&value);
        if(rc==ERROR_SUCCESS && value<=(i<20?100u:i<22?6u:5u))mask|=1u<<i;
    }
    // A minimum and maximum must be changed as a pair when both are owned.
    for(unsigned base:{0u,12u})for(unsigned j=0;j<4;++j){
        unsigned lo=base+j,hi=lo+4;
        if(!owned(lo,scope))continue;
        Mask pair=(1u<<lo)|(1u<<hi);
        if((mask&pair)!=pair)mask&=~pair;
    }
    return mask;
}
inline bool equal(const Values& a,const Values& b,Scope scope,Mask mask=all_fields) {
    for(unsigned i=0;i<26;++i) if((mask&(1u<<i)) && owned(i,scope) && a[i]!=b[i]) return false;
    return true;
}
inline Values read(const GUID &scheme, bool defaults, Scope scope=Scope::Full,Mask mask=all_fields) {
    const auto default_scheme = defaults ? personality(scheme) : scheme;
    Values v = cpu_presets::reference;
    for (unsigned i = 0; i < v.size(); ++i) {
        if (!(mask&(1u<<i))||!owned(i,scope))
            continue;
        auto g = id(i);
        DWORD n = 0;
        DWORD rc =
            defaults
                ? (ac(i) ? PowerReadACDefaultIndex(nullptr, &default_scheme, &cpu_power::subgroup, &g, &n)
                         : PowerReadDCDefaultIndex(nullptr, &default_scheme, &cpu_power::subgroup, &g, &n))
                : (ac(i) ? PowerReadACValueIndex(nullptr, &scheme, &cpu_power::subgroup, &g, &n)
                         : PowerReadDCValueIndex(nullptr, &scheme, &cpu_power::subgroup, &g, &n));
        if (rc != ERROR_SUCCESS)
            throw std::runtime_error("CPU power parameter unavailable");
        v[i] = n;
    }
    if (!cpu_presets::valid(v))
        throw std::runtime_error("CPU power values invalid");
    return v;
}

inline void apply(const Values &desired,Scope scope=Scope::Full,Mask mask=all_fields) {
    if (scope==Scope::Primary && (desired[12]>desired[16] || desired[14]>desired[18]))
        throw std::invalid_argument("CPU parking bounds");
    if (!cpu_presets::valid(desired))
        throw std::invalid_argument("CPU power bounds");
    auto scheme = active();
    if(!mask || (mask!=all_fields && (supported(scheme,scope)&mask)!=mask))
        throw std::runtime_error("CPU settings changed");
    auto before = read(scheme, false,scope,mask);
    auto order = cpu_power_model::order(before, desired);
    std::array<unsigned, 26> changed{};
    unsigned count = 0;
    auto put = [&](unsigned i, unsigned n) {
        auto g = id(i);
        return (ac(i)
                    ? PowerWriteACValueIndex(nullptr, &scheme, &cpu_power::subgroup, &g, n)
                    : PowerWriteDCValueIndex(nullptr, &scheme, &cpu_power::subgroup, &g, n)) == ERROR_SUCCESS;
    };
    try {
        for (auto i : order)
            if ((mask&(1u<<i)) && owned(i,scope) && desired[i] != before[i]) {
                if (!put(i, desired[i]))
                    throw std::runtime_error("CPU power write");
                changed[count++] = i;
            }
        if (!cpu_power::same(active(), scheme))
            throw std::runtime_error("Power plan changed");
        if (count != 0 && PowerSetActiveScheme(nullptr, &scheme) != ERROR_SUCCESS)
            throw std::runtime_error("Power plan activation");
        if (!equal(read(scheme, false,scope,mask), desired,scope,mask))
            throw std::runtime_error("CPU power confirmation");
    } catch (...) {
        while (count) {
            auto i = changed[--count];
            put(i, before[i]);
        }
        try {
            if (cpu_power::same(active(), scheme))
                PowerSetActiveScheme(nullptr, &scheme);
        } catch (...) {}
        throw;
    }
}


// Los índices dinámicos son informativos. No escribirlos ni sustituirlos por ceros.
inline Values live() {
    const GUID scheme = active();
    Values out{};
    out.fill(101);
    for (unsigned i=0;i<20;++i) if (cpu_presets::dynamic(i)) {
        auto g=id(i);
        DWORD n=0;
        auto rc=ac(i) ? PowerReadACValueIndex(nullptr,&scheme,&cpu_power::subgroup,&g,&n)
                      : PowerReadDCValueIndex(nullptr,&scheme,&cpu_power::subgroup,&g,&n);
        if (rc==ERROR_SUCCESS && n<=100) out[i]=n;
    }
    return out;
}
inline bool available(Scope scope=Scope::Full) noexcept {
    try { (void)read(active(),false,scope); return true; } catch (...) { return false; }
}
}
