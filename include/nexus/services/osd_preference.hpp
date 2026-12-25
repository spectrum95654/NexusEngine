#pragma once
#include <windows.h>
namespace nexus::preferences {
inline bool charger_osd(const wchar_t* key) noexcept{
    DWORD value=1,size=sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER,key,L"BatteryOSD",RRF_RT_REG_DWORD,nullptr,&value,&size)!=ERROR_SUCCESS||value!=0;
}
inline bool save_charger_osd(const wchar_t* key,bool enabled) noexcept{
    DWORD value=enabled?1:0;
    return RegSetKeyValueW(HKEY_CURRENT_USER,key,L"BatteryOSD",REG_DWORD,&value,sizeof(value))==ERROR_SUCCESS;
}
inline constexpr wchar_t predator_key[]=LR"(Software\PredatorNative\Preferences)";
}
