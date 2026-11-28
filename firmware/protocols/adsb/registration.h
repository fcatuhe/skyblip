#ifndef SKYBLIP_PROTOCOLS_ADSB_REGISTRATION_H
#define SKYBLIP_PROTOCOLS_ADSB_REGISTRATION_H

#include <cstddef>
#include <cstdint>

namespace skyblip::adsb {

int registration(char* out, size_t capacity, const char* callsign, uint32_t address);

}

#endif
