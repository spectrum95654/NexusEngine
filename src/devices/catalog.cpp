#include "nexus/devices/catalog.hpp"
#include <cwctype>
#include <iterator>

namespace nexus::devices {
namespace {
constexpr Model table[] = {
    {Vendor::Acer, L"Predator", L"PHN16-73", Validation::Reference},
    {Vendor::Acer, L"Predator", L"PHN16-72", Validation::Unvalidated},
    {Vendor::Acer, L"Predator", L"PHN16S-73", Validation::Unvalidated},
    {Vendor::HP, L"EliteBook", L"EliteBook 8460p", Validation::Reference},
    {Vendor::Acer, L"Predator", L"Predator", Validation::FamilyOnly},
    {Vendor::Acer, L"Nitro", L"Nitro", Validation::FamilyOnly},
    {Vendor::HP, L"EliteBook", L"EliteBook", Validation::FamilyOnly},
    {Vendor::HP, L"OMEN", L"OMEN", Validation::FamilyOnly},
};

bool contains(std::wstring_view text, std::wstring_view part,bool token=false) noexcept {
    if (part.empty() || part.size() > text.size())
        return false;
    for (std::size_t i = 0; i + part.size() <= text.size(); ++i) {
        std::size_t j = 0;
        while (j < part.size() && std::towlower(text[i + j]) == std::towlower(part[j]))
            ++j;
        if (j == part.size() && (!token || ((i==0 || !std::iswalnum(text[i-1])) &&
            (i+j==text.size() || !std::iswalnum(text[i+j])))))
            return true;
    }
    return false;
}
}

Vendor vendor_of(std::wstring_view m) noexcept {
    if (contains(m, L"Acer"))
        return Vendor::Acer;
    if (contains(m, L"Hewlett-Packard") || contains(m,L"HP",true))
        return Vendor::HP;
    return Vendor::Unknown;
}

const Model *find_model(const Identity &identity) noexcept {
    const Vendor vendor = vendor_of(identity.manufacturer);
    for (const Model &model : table)
        if (model.vendor == vendor && contains(identity.product, model.match,model.validation!=Validation::FamilyOnly))
            return &model;
    return nullptr;
}

const Model *models(std::size_t &count) noexcept {
    count = std::size(table);
    return table;
}
}
