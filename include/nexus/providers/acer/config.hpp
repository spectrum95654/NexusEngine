#pragma once

namespace nexus {
// In-memory event controller options. Persistence is exclusively settings.ini.
struct Preferences {
    bool osd_enabled = true, osd_locks = true, osd_mic = true, osd_touchpad = true, osd_profiles = true;
};
}
