#pragma once
#include <windows.h>
#include <string>
#include <vector>

// Planes de energía de Windows. Compartido por páginas y bandeja.
namespace nexus::power {
struct Plan {
    GUID id{};
    std::wstring name;
    bool active = false;
};

std::vector<Plan> plans();
bool activate(const GUID &id) noexcept;
}
