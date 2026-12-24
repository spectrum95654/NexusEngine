#include "nexus/providers/acer/osd_protocol.hpp"
#include <stdexcept>

namespace nexus {
OsdState profile_osd(Profile p) {
    if (static_cast<unsigned>(p) > 4)
        throw std::invalid_argument("Profile");
    return static_cast<OsdState>(p);
}

}
