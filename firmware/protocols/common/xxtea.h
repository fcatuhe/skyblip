#ifndef SKYBLIP_PROTOCOLS_COMMON_XXTEA_H
#define SKYBLIP_PROTOCOLS_COMMON_XXTEA_H

#include <cstdint>

namespace skyblip::wire {

using XxteaKey = uint32_t[4];

constexpr XxteaKey kXxteaZeroKey = {0, 0, 0, 0};

void xxtea_encrypt(uint32_t* words, uint32_t count, const XxteaKey& key, uint32_t rounds);
void xxtea_decrypt(uint32_t* words, uint32_t count, const XxteaKey& key, uint32_t rounds);

}

#endif
