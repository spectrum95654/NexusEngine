#pragma once
#include <array>
#include <cstddef>

// La aplicación registra lo que necesita; el proveedor informa lo que comprobó.
namespace nexus::devices {
enum class Capability {
    Brightness, AmbientLight, BatteryState, CpuPower, Gpu, Fans, Lighting, Touchpad, Audio, Projection, Count
};

enum class State {
    Incompatible,           // no registrada por la aplicación o rechazada
    Known,                  // registrada, aún sin comprobar
    Supported,              // el equipo la implementa
    Available,              // utilizable ahora
    TemporarilyUnavailable, // soportada, pero no utilizable ahora
};

class CapabilitySet {
    std::array<State, static_cast<std::size_t>(Capability::Count)> states_{};

    static constexpr std::size_t index(Capability c) noexcept {
        return static_cast<std::size_t>(c);
    }

public:
    void require(Capability c) noexcept {
        if (c != Capability::Count && states_[index(c)] == State::Incompatible)
            states_[index(c)] = State::Known;
    }

    // Se ignora para capacidades que la aplicación no registró.
    bool report(Capability c, State s) noexcept {
        if (c == Capability::Count || states_[index(c)] == State::Incompatible)
            return false;
        states_[index(c)] = s;
        return true;
    }

    State state(Capability c) const noexcept {
        return c == Capability::Count ? State::Incompatible : states_[index(c)];
    }

    bool usable(Capability c) const noexcept {
        return state(c) == State::Available;
    }
};
}
