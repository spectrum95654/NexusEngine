#pragma once
#include "catalog.hpp"
#include <array>
#include <cstdint>
namespace nexus::devices {
// Las rutas describen el protocolo. La comprobación del dispositivo sigue en el proveedor.
enum class Bus { RawInput, Hid, AcpiEvent, Wmi, Ec };
struct Route {
    Vendor vendor;
    std::wstring_view match;
    Bus bus;
    std::wstring_view endpoint;
};
inline constexpr wchar_t hp_als_class[]=L"hpqBIntM";
inline constexpr wchar_t acer_gaming_class[]=L"AcerGamingFunction";
inline constexpr wchar_t acer_touchpad[]=LR"(ACPI\PNP0C14\APGe_0)";
struct HidEndpoint {
    unsigned vendor,product,page,usage,length;
    constexpr bool accepts(unsigned v,unsigned p,unsigned pg,unsigned u,unsigned bytes) const noexcept {
        return v==vendor && p==product && pg==page && u==usage && bytes==length;
    }
};
inline constexpr HidEndpoint button{0x1025,0x174b,0x88,1,3};
inline constexpr HidEndpoint features{0x1025,0x174b,0xff05,1,65};
inline constexpr Route routes[]={
    {Vendor::HP,L"EliteBook 8460p",Bus::RawInput,L"hp.elitebook.8460p"},
    {Vendor::HP,L"EliteBook 8460p",Bus::Wmi,hp_als_class},
    {Vendor::Acer,L"PHN16-73",Bus::RawInput,LR"(\\?\ACPI#10251749#)"},
    {Vendor::Acer,L"PHN16-73",Bus::Hid,L"acer.profile_button"},
    {Vendor::Acer,L"PHN16-73",Bus::Hid,L"acer.features"},
    {Vendor::Acer,L"PHN16-73",Bus::AcpiEvent,acer_touchpad},
    {Vendor::Acer,L"PHN16-73",Bus::Wmi,acer_gaming_class}
};
inline bool supports_route(const Model* m,Bus bus,std::wstring_view endpoint) noexcept {
    if(!m || m->validation!=Validation::Reference) return false;
    for(auto &r:routes)
        if(r.vendor==m->vendor && r.match==m->match && r.bus==bus && r.endpoint==endpoint) return true;
    return false;
}
}
