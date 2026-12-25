#ifndef SKYBLIP_PROTOCOLS_OGN_APRS_VERSION_H
#define SKYBLIP_PROTOCOLS_OGN_APRS_VERSION_H

#include "protocols/common/version_triple.h"

namespace skyblip::ogn_aprs {

inline constexpr char kVersion[] = "0.1.0";
inline constexpr char kSpecification[] = "OGN APRS aircraft position lines";

static_assert(wire::is_version_triple(kVersion), "lib/radio_protocols.rb reads major.minor.patch");
static_assert(sizeof(kSpecification) > 1);

}

#endif
