#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_NAME_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_NAME_H

#include "core/identity/activation.h"

namespace skyblip::bravo {

constexpr const char* kProductName = "skyBlip Bravo";

int bluetooth_name(char* out, int capacity, const char* product, const identity::Activation&);

}

#endif
