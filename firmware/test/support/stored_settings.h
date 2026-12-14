#ifndef SKYBLIP_TEST_SUPPORT_STORED_SETTINGS_H
#define SKYBLIP_TEST_SUPPORT_STORED_SETTINGS_H

#include <cstddef>
#include <cstdint>

#include "hardware/platform/host/kvstore.h"
#include "products/common/services/config_link.h"
#include "products/skyblip_go/settings.h"

namespace skyblip {

inline bool stored_go_settings(platform::host::KeyValueStore& store, go::Settings& out) {
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    go::Settings read = go::defaults();
    if (store.read(common::ConfigLinkService::kSettingsKey, blob, sizeof(blob), count) !=
            Status::Ok ||
        go::from_blob(blob, count, read) != Status::Ok)
        return false;
    if (store.read(common::ConfigLinkService::kListKey, blob, sizeof(blob), count) == Status::Ok &&
        go::list_from_blob(blob, count, read) != Status::Ok)
        return false;
    out = read;
    return true;
}

}

#endif
