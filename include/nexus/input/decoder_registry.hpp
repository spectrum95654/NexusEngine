#pragma once
#include "nexus/devices/catalog.hpp"
#include "nexus/input/hardware_key.hpp"

// Qué decodificador de teclas corresponde a cada equipo.
namespace nexus::input {
using DecodeKey = std::optional<HardwareKey> (*)(unsigned make, unsigned vkey, unsigned flags);

struct KeyDecoder {
    std::wstring_view id;
    nexus::devices::Vendor vendor;
    std::wstring_view model; // Model::match del catálogo
    DecodeKey decode;
};

// nullptr si no hay un decodificador para ese modelo: no se reutiliza el de otro.
const KeyDecoder *find_key_decoder(const nexus::devices::Identity &identity) noexcept;
// Explicit application composition. Does not certify the current machine's firmware.
const KeyDecoder *find_key_decoder(std::wstring_view configured_id) noexcept;
}
