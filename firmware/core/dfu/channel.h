#ifndef SKYBLIP_CORE_DFU_CHANNEL_H
#define SKYBLIP_CORE_DFU_CHANNEL_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/settings/blob.h"

namespace skyblip::dfu {

enum class Channel : uint8_t { None = 0, Release = 1, Beta = 2, Development = 3 };

struct ChannelChoice {
    Channel channel{Channel::None};
    std::optional<uint32_t> chosen_at{};

    bool operator==(const ChannelChoice&) const = default;
};

constexpr uint8_t kChannelRecordVersion = 1;
constexpr size_t kChannelPayloadBytes = 1 + 1 + 4;
constexpr size_t kChannelRecordBytes = settings::blob_bytes(kChannelPayloadBytes);

size_t to_blob(const ChannelChoice& choice, uint8_t* out, size_t capacity);
bool from_blob(const uint8_t* blob, size_t bytes, ChannelChoice& out);

}

#endif
