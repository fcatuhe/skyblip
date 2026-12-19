#ifndef SKYBLIP_TEST_SUPPORT_IDENTITY_DESK_H
#define SKYBLIP_TEST_SUPPORT_IDENTITY_DESK_H

#include <cstdint>
#include <optional>
#include <string>

#include "core/comms/identity_link.h"
#include "core/identity/unit.h"
#include "hardware/platform/host/identity.h"
#include "hardware/platform/host/link.h"
#include "hardware/platform/host/platform.h"
#include "hardware/platform/host/random.h"
#include "hardware/platform/host/watchdog.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/config_frame.h"

namespace skyblip {

struct IdentityDesk {
    static constexpr uint16_t kChromePayloadBytes = 495;

    platform::host::Link link;
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    go::Settings settings = go::defaults();
    go::SettingsStore store{settings, kTestActivation, kNoOwnTransponder, kNothingAboard};
    common::ConfigService config{link, store, &dfu};
    platform::host::Identity port;
    platform::host::Random random;
    identity::Unit unit{port, random};
    comms::IdentityLink identity{unit};
    uint32_t connection{kFirstConnection};

    explicit IdentityDesk(std::optional<uint16_t> serial = std::nullopt) : port(serial) {
        link.declare_payload_bytes(kChromePayloadBytes);
        link.raise_link(1);
        dfu.running_version_valid = true;
        dfu.running_image_version = ports::ImageVersion{0, 3, 0, 1234};
        dfu.release = true;
        unit.load();
        config.set_identity(&identity);
    }

    std::string say(const std::string& json) {
        const size_t before = link.sent.size();
        events::RxFrame frame = config_frame(json.c_str());
        frame.connection = connection;
        config.on_rx(frame);
        return link.sent.size() == before ? std::string() : link_text(link.last().bytes);
    }
};

}

#endif
