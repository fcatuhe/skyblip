#include "core/comms/update_frames.h"

#include <algorithm>

#include "core/util/span.h"

namespace skyblip::comms {

namespace {

static_assert(dfu::HubImageReport::kDigestBytes == link::update_bytes::kImuDigest,
              "the update frame carries the whole digest the hub image report holds");
static_assert(link::update_bytes::kKey <= std::tuple_size<ports::SigningKeyHash>::value,
              "the update frame's key is a prefix of the signing key's hash");

}

void write_update(cbor::Writer& writer, const UpdateFrame& fields) {
    writer.add_code(link::kCommandKey, link::Command::Update);
    writer.add_code(link::update_key::kImage, fields.image_state);
    if (fields.image_state != dfu::ImageState::Confirmed && fields.record != nullptr) {
        char from[dfu::kVersionTextBytes]{};
        char to[dfu::kVersionTextBytes]{};
        (void)dfu::format_version(fields.record->from, from, sizeof(from));
        (void)dfu::format_version(fields.record->to, to, sizeof(to));
        writer.add_text(link::update_key::kFrom, from);
        writer.add_text(link::update_key::kTo, to);
    }
    if (fields.settings_fallback != settings::Fallback::None)
        writer.add_code(link::update_key::kSettings, fields.settings_fallback);
    writer.add_boolean(link::update_key::kSwapPowered, fields.swap_powered);
    writer.add_code(link::update_key::kImu, fields.hub_image.holding);
    if (fields.hub_image.holding == dfu::HubImage::Held)
        writer.add_bytes(link::update_key::kImuDigest,
                         ConstByteSpan(fields.hub_image.digest, link::update_bytes::kImuDigest));
    if (fields.dfu != nullptr && fields.dfu->downgrade_allowed())
        writer.add_boolean(link::update_key::kDowngrade, true);
    ports::SigningKeyHash trusted{};
    if (fields.dfu != nullptr && fields.dfu->running_key(trusted))
        writer.add_bytes(link::update_key::kKey,
                         ConstByteSpan(trusted.data(), link::update_bytes::kKey));
    ports::BootloaderKeys bootloader{};
    if (fields.dfu != nullptr && fields.dfu->bootloader_keys(bootloader)) {
        uint8_t ids[ports::BootloaderKeys::kCapacity * link::update_bytes::kKey];
        for (size_t i = 0; i < bootloader.count; i++)
            std::copy_n(bootloader.keys[i].data(), link::update_bytes::kKey,
                        ids + i * link::update_bytes::kKey);
        writer.add_bytes(link::update_key::kBootloaderKeys,
                         ConstByteSpan(ids, bootloader.count * link::update_bytes::kKey));
    }
    if (fields.panel_id)
        writer.add_bytes(link::update_key::kPanel,
                         ConstByteSpan(fields.panel_id->data(), fields.panel_id->size()));
}

int encode_update(const UpdateFrame& fields, uint8_t* out, int capacity) {
    cbor::Writer writer(out, capacity);
    write_update(writer, fields);
    return writer.finish();
}

void write_install_report(cbor::Writer& writer, const dfu::InstallReport* report,
                          const dfu::Landing* landing) {
    writer.add_code(link::kCommandKey, link::Command::InstallReport);
    if (report != nullptr) {
        writer.add_code(link::install_report_key::kCheck, report->request.check);
        writer.add_code(link::install_report_key::kSwap, report->request.swap);
        writer.add_integer(link::install_report_key::kRequestError, report->request.error);
        writer.add_unsigned(link::install_report_key::kBoots, report->boots);
        writer.add_unsigned(link::install_report_key::kProbationBoots, report->probation_boots);
        writer.add_code(link::install_report_key::kProof, report->proof);
        writer.add_code(link::install_report_key::kReset, report->reset);
    }
    if (landing != nullptr) {
        writer.add_code(link::install_report_key::kLandedCheck, landing->check);
        if (landing->staged_key)
            writer.add_bytes(
                link::install_report_key::kStagedKey,
                ConstByteSpan(landing->staged_key->data(), link::install_report_bytes::kStagedKey));
    }
}

int encode_install_report(const dfu::InstallReport* report, const dfu::Landing* landing,
                          uint8_t* out, int capacity) {
    cbor::Writer writer(out, capacity);
    write_install_report(writer, report, landing);
    return writer.finish();
}

}
