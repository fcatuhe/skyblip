#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PACK_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PACK_H

#include "boards/lilygo/t_echo_plus/pack.h"
#include "core/identity/variant.h"
#include "core/power/pack.h"

namespace skyblip::go {

constexpr const power::Pack& pack_of(identity::Variant variant) {
    return variant == identity::Variant::Plus ? boards::t_echo_plus::kTEchoPlusPack
                                              : boards::t_echo_plus::kTEchoPack;
}

}

#endif
