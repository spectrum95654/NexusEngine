#include "nexus/devices/capabilities.hpp"
#include "nexus/devices/catalog.hpp"
#include "nexus/input/decoder_registry.hpp"
#include <cstdio>
#include "nexus/devices/protocols.hpp"

static_assert(nexus::input::decode_hp_8460p(0x17, 0xff, 2) == nexus::input::HardwareKey::BrightnessUp);
static_assert(!nexus::input::decode_hp_8460p(0x17, 0x41, 2));

#define CHECK(x) do { if (!(x)) { std::printf("fallo linea %d\n", __LINE__); return 1; } } while (0)

int main() {
    using namespace nexus::devices;
    const Model *m = find_model({L"Acer", L"Predator PHN16-73", L"", L""});
    CHECK(m && m->validation == Validation::Reference);
    m = find_model({L"HP", L"HP EliteBook 840 G5", L"", L""});
    CHECK(m && m->validation == Validation::FamilyOnly);
    CHECK(!find_model({L"Dell Inc.", L"Predator PHN16-73", L"", L""}));
    CHECK(!find_model({L"", L"", L"", L""}));

    const auto *decoder = nexus::input::find_key_decoder({L"Hewlett-Packard", L"HP EliteBook 8460p", L"", L""});
    CHECK(decoder && decoder->decode(0x17, 0xff, 2) == nexus::input::HardwareKey::BrightnessUp);
    CHECK(!nexus::input::find_key_decoder({L"HP", L"HP EliteBook 840 G5", L"", L""}));

    CHECK(!nexus::input::find_key_decoder({L"HP",L"EliteBook 8460px",L"",L""}));
    const auto *acerModel=find_model({L"Acer",L"Predator PHN16-73",L"",L""});
    CHECK(supports_route(acerModel,Bus::Wmi,acer_gaming_class));
    CHECK(!supports_route(acerModel,Bus::Wmi,hp_als_class));
    CHECK(!supports_route(acerModel,Bus::Ec,L""));
    CHECK(button.accepts(0x1025,0x174b,0x88,1,3));
    CHECK(!button.accepts(0x1025,0x174b,0x88,1,65));
    CapabilitySet set;
    CHECK(!set.report(Capability::Fans, State::Available));
    set.require(Capability::Fans);
    CHECK(set.state(Capability::Fans) == State::Known && !set.usable(Capability::Fans));
    CHECK(set.report(Capability::Fans, State::Available) && set.usable(Capability::Fans));
    return 0;
}
