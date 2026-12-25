#pragma once
#include <nexus/core/wmi.hpp>
#include <optional>
#include <cwctype>
namespace nexus::thermal {
struct Zones {std::optional<int> cpu,system;};
inline Zones read_zones(){
    Zones result{};
    try{
        auto zones=wmi::query(wmi::Lane::Sensors,wmi::Namespace::Wmi,
            L"SELECT InstanceName, CurrentTemperature FROM MSAcpi_ThermalZoneTemperature");
        for(const auto& zone:zones){
            auto name=zone.text(L"InstanceName");
            for(auto& ch:name)ch=static_cast<wchar_t>(std::towupper(ch));
            auto raw=zone.number(L"CurrentTemperature");
            if(raw<2532||raw>4232)continue;
            int c=static_cast<int>((raw+5)/10)-273;
            if(name.find(L"CPU")!=name.npos||name.find(L"PROC")!=name.npos)result.cpu=c;
            else if(name.find(L"SYS")!=name.npos||name.find(L"SYST")!=name.npos||
                    name.find(L"BOARD")!=name.npos)result.system=c;
        }
    }catch(...){}
    return result;
}
}
