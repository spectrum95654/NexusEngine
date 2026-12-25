#pragma once
#include "Audio.h"
#include "Radio.h"
#include "Performance.h"
#include "gpu_telemetry.hpp"
#include "SystemActions.h"
#include "WindowsToggles.hpp"
#include "nexus/core/wmi.hpp"
#include "nexus/services/brightness.hpp"
#include "nexus/services/power_source.hpp"
#include <shellapi.h>
#include <algorithm>
#include <optional>
#include <future>
#include <mutex>
namespace nexus::controls {
inline constexpr UINT audio_message=WM_APP+440,radio_message=WM_APP+441,brightness_message=WM_APP+442,
    brightness_done=WM_APP+443;
inline constexpr UINT_PTR energy_check=492;
struct Snapshot {
    std::optional<SYSTEM_POWER_STATUS> battery;
    int brightness=-1,projection=-1,taskbar=-1,night=-1,energy=-1;
    Audio::Values audio;std::wstring format;
    bool radios_busy=false;
    int wifi=-1,bluetooth=-1;
    std::vector<std::wstring> outputs,inputs,rates;
    int output=-1,input=-1,rate=-1;
    Performance::Sample performance;gpu_telemetry::Sample gpu;
};
class Session {
    Audio::Session audio_;
    Radios::Session radios_;
    Performance::Meter meter_;
    std::unique_ptr<gpu_telemetry::Meter> gpu_;
    brightness::BrightnessTarget brightness_;
    struct Writes {
        std::mutex mutex;
        int requested=-1;
        bool running=false;
    };
    std::shared_ptr<Writes> writes_;
    std::future<void> writer_;
    int energy_expected_=-1;
    wmi::Subscription brightness_event_;
    HWND window_{};bool audio_ready_=false,shown_=false;
    std::vector<unsigned> rates_;
    std::wstring display_;
    SystemActions::DynamicRefresh drr_{};
    bool dirty_=true;
    static APPBARDATA taskbar();
public:
    ~Session(){show(nullptr,false);}
    void show(HWND window,bool on);
    Snapshot read(bool performance);
    void invalidate_display(){dirty_=true;}
    HRESULT radio_error()const{return radios_.Error();}
    Audio::Session& audio(){return audio_;}
    bool verify_energy();
    bool process(UINT message,WPARAM w,LPARAM l);
    HRESULT change(int id,int value);
    static HRESULT request_power(HWND owner,unsigned action);
};
}
