#include "core/util/cbor.h"
#include "products/common/services/config_service.h"

namespace skyblip::common {

namespace {
constexpr uint64_t kChannelSetKeys = kChannelKeys | (uint64_t{1} << link::kCommandKey);

link::Reason channel_refusal(Status status) {
    return status == Status::OutOfRange ? link::Reason::OutOfRange : link::Reason::Invalid;
}
}

void ConfigService::choose_channel(const cbor::Reader& frame) {
    if (!frame.keys_within(kChannelSetKeys)) {
        refuse(link::Reason::Invalid);
        return;
    }
    const Result<uint32_t> channel = frame.read_unsigned(link::set_key::kFirmwareChannel);
    if (!channel.ok()) {
        refuse(channel_refusal(channel.status()));
        return;
    }
    if (channel.value() > static_cast<uint32_t>(dfu::Channel::Development)) {
        refuse(link::Reason::OutOfRange);
        return;
    }
    dfu::ChannelChoice choice{static_cast<dfu::Channel>(channel.value())};
    const Result<uint32_t> chosen_at = frame.read_unsigned(link::set_key::kFirmwareChannelAt);
    if (chosen_at.ok()) {
        choice.chosen_at = chosen_at.value();
    } else if (chosen_at.status() != Status::NotFound) {
        refuse(channel_refusal(chosen_at.status()));
        return;
    }
    firmware_channel_ = choice;
    settings_dirty_ = true;
    acknowledge(true);
}

void ConfigService::write_channel(cbor::Writer& writer) const {
    writer.add_code(link::config_key::kFirmwareChannel, firmware_channel_.channel);
    if (firmware_channel_.chosen_at)
        writer.add_unsigned(link::config_key::kFirmwareChannelAt, *firmware_channel_.chosen_at);
}

}
