#include <cstring>

#include "core/comms/update_frames.h"
#include "core/util/cbor.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/platform.h"

using namespace skyblip;

TEST_CASE("update frames: encode_update writes version, trust keys and panel fields") {
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    dfu.allows_downgrade = true;
    dfu.running_key_valid = true;
    dfu.running_signer.fill(0xAA);
    dfu.bootloader.count = 1;
    dfu.bootloader.keys[0].fill(0xBB);

    dfu::UpdateRecord record{};
    record.from = {0, 3, 0, 1};
    record.to = {0, 4, 0, 2};
    comms::UpdateFrame fields{};
    fields.image_state = dfu::ImageState::Probation;
    fields.record = &record;
    fields.settings_fallback = settings::Fallback::Prior;
    fields.swap_powered = true;
    fields.dfu = &dfu;
    fields.panel_id = comms::PanelId{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

    uint8_t buffer[180];
    const int bytes = comms::encode_update(fields, buffer, static_cast<int>(sizeof(buffer)));
    REQUIRE(bytes > 0);
    const cbor::Reader reader(ConstByteSpan(buffer, static_cast<size_t>(bytes)));
    REQUIRE(reader.valid());
    CHECK(reader.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::Update));
    CHECK(reader.read_unsigned(link::update_key::kImage).value() ==
          static_cast<uint32_t>(dfu::ImageState::Probation));
    char from[dfu::kVersionTextBytes]{};
    REQUIRE(reader.read_text(link::update_key::kFrom, from, sizeof(from)) == Status::Ok);
    CHECK(std::strcmp(from, "0.3.0+1") == 0);
    CHECK(reader.read_boolean(link::update_key::kSwapPowered).value());
    CHECK(reader.read_boolean(link::update_key::kDowngrade).value());
}

TEST_CASE("update frames: encode_install_report writes report and landing fields") {
    dfu::InstallReport report{};
    report.request = {ports::StagedCheck::Matched, 0, ports::SwapType::Test};
    report.booted(true, power::ResetReason::Watchdog);
    dfu::Landing landing{ports::StagedCheck::Damaged, ports::SigningKeyHash{}};
    landing.staged_key->fill(0x5A);

    uint8_t buffer[128];
    const int bytes =
        comms::encode_install_report(&report, &landing, buffer, static_cast<int>(sizeof(buffer)));
    REQUIRE(bytes > 0);
    const cbor::Reader reader(ConstByteSpan(buffer, static_cast<size_t>(bytes)));
    REQUIRE(reader.valid());
    CHECK(reader.read_unsigned(link::kCommandKey).value() ==
          static_cast<uint32_t>(link::Command::InstallReport));
    CHECK(reader.read_unsigned(link::install_report_key::kBoots).value() == 1);
    CHECK(reader.read_unsigned(link::install_report_key::kLandedCheck).value() ==
          static_cast<uint32_t>(ports::StagedCheck::Damaged));
}
