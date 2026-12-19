#ifndef SKYBLIP_TEST_SUPPORT_CONFIG_FRAME_H
#define SKYBLIP_TEST_SUPPORT_CONFIG_FRAME_H

#include <cstdint>
#include <optional>
#include <string>

#include "core/comms/peer.h"
#include "core/events/link.h"
#include "core/identity/activation.h"
#include "core/traffic/aboard.h"
#include "simulator/world/link_text.h"

namespace skyblip {

inline const identity::Activation kTestActivation{0x1234, 0x3F2A};
inline const std::optional<comms::OwnTransponderHeard> kNoOwnTransponder{};
inline const std::optional<traffic::AboardHeard> kNothingAboard{};

inline constexpr const char* kSmallMtuRefusal =
    "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"small_mtu\"}";

inline events::RxFrame link_frame(events::Endpoint endpoint, uint16_t session_id,
                                  const char* json) {
    events::RxFrame frame{};
    frame.session_id = session_id;
    frame.endpoint = endpoint;
    const int bytes = simulator::link_text::frame_from_text(json, frame.data.data(),
                                                            static_cast<int>(frame.data.size()));
    if (bytes == 0) __builtin_trap();
    frame.bytes = static_cast<uint16_t>(bytes);
    return frame;
}

inline constexpr uint32_t kFirstConnection = 1;

inline events::RxFrame config_frame(const char* json) {
    events::RxFrame frame = link_frame(events::Endpoint::Config, 1, json);
    frame.connection = kFirstConnection;
    return frame;
}

inline std::string link_text(const std::string& frame) {
    return simulator::link_text::text_from_frame(frame);
}

inline std::string config_acknowledgement(bool accepted, const char* reason) {
    return std::string("{\"command\":\"acknowledgement\",\"acknowledge\":") +
           (accepted ? "true" : "false") + ",\"reason\":\"" + reason + "\"}";
}

inline std::string config_refusal(const char* reason) {
    return config_acknowledgement(false, reason);
}

}

#endif
