#include "ControlSession.hpp"
#include <set>
#include <powrprof.h>
#include <reason.h>
namespace nexus::controls {
APPBARDATA Session::taskbar(){APPBARDATA d{};d.cbSize=sizeof(d);d.hWnd=FindWindowW(L"Shell_TrayWnd",nullptr);return d;}
void Session::show(HWND window,bool on){
    if(!on){brightness_event_.reset();audio_.Close();radios_.Close();audio_ready_=shown_=false;window_=nullptr;meter_.Reset();gpu_.reset();return;}
    if(shown_)return;shown_=true;window_=window;audio_ready_=audio_.Open(window,audio_message,0);radios_.Open(window,radio_message,0);
    try {brightness_=brightness::discover_brightness();
        if(!brightness_.instance.empty())brightness_event_=wmi::subscribe(wmi::Namespace::Wmi,L"SELECT * FROM WmiMonitorBrightnessEvent",
            [window,instance=brightness_.instance](const wmi::Object&e){if(e.text(L"InstanceName")==instance){auto b=e.number(L"Brightness");if(b<=100)PostMessageW(window,brightness_message,0,static_cast<LPARAM>(b));}});
    }catch(...){brightness_={};}
}
Snapshot Session::read(bool performance){Snapshot s;s.battery=power::battery_status();s.brightness=brightness_.current;
    s.projection=SystemActions::Projection();auto task=taskbar();s.taskbar=task.hWnd?((SHAppBarMessage(ABM_GETSTATE,&task)&ABS_AUTOHIDE)?1:0):-1;
    s.night=windows_toggles::night_state();s.energy=windows_toggles::energy_writer()?windows_toggles::energy_preference():-1;
    s.wifi=radios_.Read(false);s.bluetooth=radios_.Read(true);
    if(audio_ready_){s.audio=audio_.Read();s.format=audio_display::label(audio_.Format());s.output=audio_.Selected();s.input=audio_.SelectedInput();
        for(auto&d:audio_.Devices())s.outputs.push_back(d.name);for(auto&d:audio_.Inputs())s.inputs.push_back(d.name);}
    for(auto r:rates_)s.rates.push_back(std::to_wstring(r)+L" Hz");
    if(!rates_.empty()){DEVMODEW mode{};mode.dmSize=sizeof(mode);if(EnumDisplaySettingsW(display_.c_str(),ENUM_CURRENT_SETTINGS,&mode)){
        auto it=std::find(rates_.begin(),rates_.end(),mode.dmDisplayFrequency);if(it!=rates_.end())s.rate=static_cast<int>(it-rates_.begin());}}
    if(performance){s.performance=meter_.Read();if(!gpu_)gpu_=std::make_unique<gpu_telemetry::Meter>();s.gpu=gpu_->Read();}return s;}
bool Session::process(UINT message,WPARAM,LPARAM l){
    if(message==brightness_message){brightness_.current=static_cast<int>(l);return true;}
    if(message==audio_message){if(audio_ready_){audio_.RefreshDevices();audio_.RefreshFormat();}return true;}
    return message==radio_message;
}
HRESULT Session::change(int id,int value){
    if(id==1101){radios_.Toggle(false);return S_OK;}
    if(id==1102){radios_.Toggle(true);return S_OK;}
    if(id==1104&&audio_ready_){auto s=audio_.Read();return s.mic>=0?audio_.Mic(s.mic==0):E_NOTIMPL;}
    if(id==1105){auto v=brightness::write_brightness(brightness_,value);if(v<0)return E_FAIL;brightness_.current=v;return S_OK;}
    if(id==1107)return HRESULT_FROM_WIN32(SystemActions::SetProjection(value));
    if(id==1109)return audio_ready_?audio_.Volume(value):E_FAIL;
    if(id==1110)return audio_ready_?audio_.Mute(!audio_.Read().muted):E_FAIL;
    if(id==1111)return audio_ready_?audio_.Select(value):E_FAIL;
    if(id==1112)return audio_ready_?audio_.SelectInput(value):E_FAIL;
    if(id==1117){auto d=taskbar();if(!d.hWnd)return E_NOTIMPL;bool on=(SHAppBarMessage(ABM_GETSTATE,&d)&ABS_AUTOHIDE)!=0;
        d.lParam=ABS_ALWAYSONTOP|(on?0:ABS_AUTOHIDE);SHAppBarMessage(ABM_SETSTATE,&d);return ((SHAppBarMessage(ABM_GETSTATE,&d)&ABS_AUTOHIDE)!=0)!=on?S_OK:E_FAIL;}
    if(id==1118)return windows_toggles::toggle_night()?S_OK:E_FAIL;
    if(id==1119){LONG status{};return windows_toggles::publish_energy(windows_toggles::energy_writer(),energy_saver_model::next(windows_toggles::energy_preference()),status)?S_OK:E_FAIL;}
    if(id==1108){if(rates_.empty()){
            DISPLAY_DEVICEW d{};d.cb=sizeof(d);for(DWORD i=0;EnumDisplayDevicesW(nullptr,i,&d,0);++i){
                if(d.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE){display_=d.DeviceName;break;}d={};d.cb=sizeof(d);}
            DEVMODEW current{};current.dmSize=sizeof(current);if(!EnumDisplaySettingsW(display_.c_str(),ENUM_CURRENT_SETTINGS,&current))return E_FAIL;
            std::set<unsigned> rates;DEVMODEW mode{};mode.dmSize=sizeof(mode);for(DWORD i=0;EnumDisplaySettingsW(display_.c_str(),i,&mode);++i){
                if(mode.dmPelsWidth==current.dmPelsWidth&&mode.dmPelsHeight==current.dmPelsHeight&&mode.dmBitsPerPel==current.dmBitsPerPel&&mode.dmDisplayFrequency>1)rates.insert(mode.dmDisplayFrequency);mode={};mode.dmSize=sizeof(mode);}
            rates_.assign(rates.begin(),rates.end());return rates_.empty()?E_NOTIMPL:S_OK;}
        if(value<0||value>=static_cast<int>(rates_.size()))return E_INVALIDARG;
        DEVMODEW mode{};mode.dmSize=sizeof(mode);if(!EnumDisplaySettingsW(display_.c_str(),ENUM_CURRENT_SETTINGS,&mode))return E_FAIL;
        mode.dmDisplayFrequency=rates_[value];mode.dmFields|=DM_DISPLAYFREQUENCY;
        return ChangeDisplaySettingsExW(display_.c_str(),&mode,nullptr,0,nullptr)==DISP_CHANGE_SUCCESSFUL?S_OK:E_FAIL;}
    return E_NOTIMPL;
}
HRESULT Session::request_power(HWND owner,unsigned action){
    if(action<1||action>3)return E_INVALIDARG;
    if(action==1){SYSTEM_POWER_CAPABILITIES caps{};if(GetPwrCapabilities(&caps)&&caps.AoAc)return PostMessageW(owner,WM_SYSCOMMAND,SC_MONITORPOWER,2)?S_OK:E_FAIL;}
    HANDLE token{};if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY,&token))return HRESULT_FROM_WIN32(GetLastError());
    TOKEN_PRIVILEGES p{},previous{};DWORD bytes=sizeof(previous);p.PrivilegeCount=1;p.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
    BOOL allowed=LookupPrivilegeValueW(nullptr,SE_SHUTDOWN_NAME,&p.Privileges[0].Luid);SetLastError(ERROR_SUCCESS);
    if(allowed)allowed=AdjustTokenPrivileges(token,FALSE,&p,sizeof(previous),&previous,&bytes)&&GetLastError()==ERROR_SUCCESS;
    HRESULT result=E_ACCESSDENIED;
    if(allowed){BOOL ok=action==1?SetSuspendState(FALSE,FALSE,FALSE):ExitWindowsEx(action==2?EWX_POWEROFF:EWX_REBOOT,SHTDN_REASON_MAJOR_APPLICATION|SHTDN_REASON_FLAG_PLANNED);
        result=ok?S_OK:HRESULT_FROM_WIN32(GetLastError());AdjustTokenPrivileges(token,FALSE,&previous,0,nullptr,nullptr);}
    CloseHandle(token);return result;
}
}
