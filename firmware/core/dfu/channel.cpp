#include "core/dfu/channel.h"

#include "protocols/common/little_endian.h"

namespace skyblip::dfu {

size_t to_blob(const ChannelChoice& choice, uint8_t* out, size_t capacity) {
    if (capacity < kChannelRecordBytes) return 0;
    uint8_t payload[kChannelPayloadBytes]{};
    payload[0] = static_cast<uint8_t>(choice.channel);
    payload[1] = choice.chosen_at ? 1 : 0;
    wire::put_uint32(payload + 2, choice.chosen_at.value_or(0));
    settings::seal(kChannelRecordVersion, payload, sizeof(payload), out, capacity);
    return kChannelRecordBytes;
}

bool from_blob(const uint8_t* blob, size_t bytes, ChannelChoice& out) {
    uint8_t payload[kChannelPayloadBytes]{};
    if (bytes != kChannelRecordBytes || settings::blob_version(blob) != kChannelRecordVersion ||
        settings::open(blob, bytes, sizeof(payload), payload) != Status::Ok ||
        payload[0] > static_cast<uint8_t>(Channel::Development) || payload[1] > 1)
        return false;
    out.channel = static_cast<Channel>(payload[0]);
    out.chosen_at.reset();
    if (payload[1] == 1) out.chosen_at = wire::get_uint32(payload + 2);
    return true;
}

}
