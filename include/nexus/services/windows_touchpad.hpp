#pragma once
#include <windows.h>
namespace nexus::touchpad {
// Windows TOUCHPAD_PARAMETERS_V1: read status, change only allowActiveWhenMousePresent.
struct Parameters {
    DWORD version=1,contacts{},legacy{},status{},settings{},sensitivity{},speed{},feedback{},force{},width{},height{};
};
static_assert(sizeof(Parameters)==44);
enum class Result { Enabled, Disabled, NoMouse, Unsupported, Failed };
inline Result toggle() noexcept {
    Parameters p{};
    if(!SystemParametersInfoW(0x00AE,sizeof(p),&p,0)||!(p.status&1)||!(p.status&8))
        return Result::Unsupported;
    if(!(p.status&4))return Result::NoMouse;
    p.settings^=1u;
    if(!SystemParametersInfoW(0x00AF,sizeof(p),&p,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE))return Result::Failed;
    Parameters after{};
    if(!SystemParametersInfoW(0x00AE,sizeof(after),&after,0)||((after.settings^p.settings)&1))return Result::Failed;
    return (after.settings&1)?Result::Enabled:Result::Disabled;
}
inline const wchar_t* message(Result result) noexcept {
    switch(result){
    case Result::Enabled:return L"Touchpad activo con mouse";
    case Result::Disabled:return L"Touchpad desactivado mientras haya un mouse";
    case Result::NoMouse:return L"Conecta un mouse externo para cambiar el touchpad";
    case Result::Unsupported:return L"Windows no detecta un touchpad de precisión habilitado";
    default:return L"No se pudo confirmar el cambio de touchpad";
    }
}
}
