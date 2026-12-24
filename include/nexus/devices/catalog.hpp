#pragma once
#include <cstddef>
#include <string>
#include <string_view>

// Catálogo de equipos (portable). Detectar un modelo NO demuestra que sus
// funciones estén disponibles: cada proveedor debe comprobar su interfaz.
namespace nexus::devices {
enum class Vendor { Unknown, Acer, HP };
enum class Validation { FamilyOnly, Unvalidated, Reference };

struct Identity {
    std::wstring manufacturer, product, board, bios_version;
};

struct Model {
    Vendor vendor;
    std::wstring_view family;
    std::wstring_view match; // subcadena de SystemProductName
    Validation validation;
};

Vendor vendor_of(std::wstring_view manufacturer) noexcept;
// Primera coincidencia; los modelos concretos preceden a las familias.
const Model *find_model(const Identity &identity) noexcept;
const Model *models(std::size_t &count) noexcept;
}
