#ifndef SKYBLIP_CORE_DFU_RELEASE_MANIFEST_H
#define SKYBLIP_CORE_DFU_RELEASE_MANIFEST_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "ports/station_network.h"

namespace skyblip::dfu {

enum class ReleaseTrack : uint8_t { Development, Production };

struct ReleaseEntry {
    static constexpr size_t kUrlBytes = 192;

    ports::UpdateManifest manifest{};
    bool build_known{false};
    char url[kUrlBytes]{};
};

Status parse_release_manifest(const char* text, size_t bytes, ReleaseTrack track,
                              ReleaseEntry& out);

}

#endif
