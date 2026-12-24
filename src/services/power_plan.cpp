#include "nexus/services/power_plan.hpp"
#include <powrprof.h>

namespace nexus::power {
std::vector<Plan> plans() {
    std::vector<Plan> result;
    GUID active{};
    GUID *current = nullptr;
    if (PowerGetActiveScheme(nullptr, &current) == ERROR_SUCCESS && current) {
        active = *current;
        LocalFree(current);
    }
    for (ULONG index = 0; index < 32; ++index) {
        Plan plan;
        DWORD size = sizeof(plan.id);
        if (PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, index, reinterpret_cast<UCHAR *>(&plan.id),
                           &size) != ERROR_SUCCESS)
            break;
        wchar_t name[128]{};
        DWORD bytes = sizeof(name) - sizeof(wchar_t);
        if (PowerReadFriendlyName(nullptr, &plan.id, nullptr, nullptr, reinterpret_cast<UCHAR *>(name), &bytes) !=
            ERROR_SUCCESS)
            continue;
        plan.name = name;
        plan.active = IsEqualGUID(plan.id, active) != 0;
        result.push_back(plan);
    }
    return result;
}

bool activate(const GUID &id) noexcept {
    return PowerSetActiveScheme(nullptr, &id) == ERROR_SUCCESS;
}
}
