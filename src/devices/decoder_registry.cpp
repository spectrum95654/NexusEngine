#include "nexus/devices/protocols.hpp"
#include "nexus/input/decoder_registry.hpp"

namespace nexus::input {
namespace {
const KeyDecoder decoders[] = {
    {L"hp.elitebook.8460p", nexus::devices::Vendor::HP, L"EliteBook 8460p", &decode_hp_8460p},
};
}

const KeyDecoder *find_key_decoder(std::wstring_view configured_id) noexcept {
    for(const auto &decoder:decoders) if(decoder.id==configured_id) return &decoder;
    return nullptr;
}
const KeyDecoder *find_key_decoder(const nexus::devices::Identity &identity) noexcept {
    const auto *model = nexus::devices::find_model(identity);
    if (!model)
        return nullptr;
    for (const auto &decoder : decoders)
        if (decoder.vendor == model->vendor && decoder.model == model->match &&
            devices::supports_route(model,devices::Bus::RawInput,decoder.id))
            return &decoder;
    return nullptr;
}
}
