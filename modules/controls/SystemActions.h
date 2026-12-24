#pragma once
#include "Platform.h"

namespace SystemActions {
int Projection();
LONG SetProjection(int mode);

struct DynamicRefresh {
    bool known = false, enabled = false, can_change = false;
};

DynamicRefresh ReadDynamicRefresh(const wchar_t *display) noexcept;
LONG SetDynamicRefresh(const wchar_t *display, bool enabled) noexcept;
}
