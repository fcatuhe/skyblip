#ifndef SKYBLIP_CORE_COMMS_UPDATE_FRAMES_H
#define SKYBLIP_CORE_COMMS_UPDATE_FRAMES_H

#include <array>
#include <cstdint>
#include <optional>

#include "core/comms/link_registry.h"
#include "core/dfu/install_report.h"
#include "core/dfu/update.h"
#include "core/settings/blob.h"
#include "core/util/cbor.h"
#include "ports/dfu.h"

namespace skyblip::comms {

using PanelId = std::array<uint8_t, link::update_bytes::kPanel>;

struct UpdateFrame {
    dfu::ImageState image_state{dfu::ImageState::Confirmed};
    const dfu::UpdateRecord* record{nullptr};
    settings::Fallback settings_fallback{settings::Fallback::None};
    bool swap_powered{false};
    dfu::HubImageReport hub_image{};
    ports::Dfu* dfu{nullptr};
    std::optional<PanelId> panel_id{};
};

void write_update(cbor::Writer& writer, const UpdateFrame& fields);
int encode_update(const UpdateFrame& fields, uint8_t* out, int capacity);

void write_install_report(cbor::Writer& writer, const dfu::InstallReport* report,
                          const dfu::Landing* landing);
int encode_install_report(const dfu::InstallReport* report, const dfu::Landing* landing,
                          uint8_t* out, int capacity);

}

#endif
