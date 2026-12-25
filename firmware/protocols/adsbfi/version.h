#ifndef SKYBLIP_PROTOCOLS_ADSBFI_VERSION_H
#define SKYBLIP_PROTOCOLS_ADSBFI_VERSION_H

#include "protocols/common/version_triple.h"

namespace skyblip::adsbfi {

inline constexpr char kVersion[] = "0.1.0";
inline constexpr char kSpecification[] = "adsb.fi v2 OpenData JSON aircraft records";

static_assert(wire::is_version_triple(kVersion), "lib/radio_protocols.rb reads major.minor.patch");
static_assert(sizeof(kSpecification) > 1);

}

#endif
