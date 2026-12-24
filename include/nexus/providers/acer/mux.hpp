#pragma once
#include "nexus/providers/acer/config_protocol.hpp"

namespace nexus {
struct MuxState {
    MuxMode configured;
    unsigned capabilities;
};

MuxState read_mux();
void set_mux(MuxMode);
}
