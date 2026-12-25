#include "core/dfu/install_report.h"
#include "core/dfu/install_store.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/platform.h"

using namespace skyblip;

TEST_CASE("install store: records a swap, diagnoses a revert and clears on confirm") {
    platform::host::KeyValueStore kv;
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    dfu.running_version_valid = true;
    dfu.running_image_version = {0, 3, 0, 1};
    dfu.staged_version_valid = true;
    dfu.staged_image_version = {0, 4, 0, 2};

    dfu::InstallStore installer;
    const ports::SwapRequest req{ports::StagedCheck::Matched, 0, ports::SwapType::Test};
    const dfu::SwapStorage saved = installer.record_swap(&kv, dfu, req);
    CHECK(saved.update_written);
    CHECK_FALSE(saved.report_failed);

    dfu::InstallStore reverted;
    CHECK(reverted.load_boot(&kv, &dfu, power::ResetReason::Watchdog));
    CHECK(reverted.image_state() == dfu::ImageState::Reverted);
    REQUIRE(reverted.report().has_value());
    CHECK(reverted.report()->boots == 1);
    CHECK(reverted.report()->reset == power::ResetReason::Watchdog);

    dfu.running_image_version = {0, 4, 0, 2};
    dfu.image_confirmed = false;
    dfu::InstallStore probation;
    CHECK(probation.load_boot(&kv, &dfu, power::ResetReason::Software));
    CHECK(probation.image_state() == dfu::ImageState::Probation);
    CHECK(probation.note_proof(&kv, dfu::Proof::Started));
    probation.mark_confirmed(&kv);
    CHECK(probation.confirmed());
    CHECK_FALSE(probation.record().has_value());
    CHECK_FALSE(probation.report().has_value());
}

TEST_CASE("install report: staged_trusted and landing_of inspect bootloader and running keys") {
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    dfu.running_key_valid = true;
    dfu.running_signer.fill(0x11);
    dfu.staged_key_valid = true;
    dfu.staged_signer.fill(0x22);
    CHECK_FALSE(dfu::staged_trusted(dfu));

    dfu.bootloader.count = 1;
    dfu.bootloader.keys[0].fill(0x22);
    CHECK(dfu::staged_trusted(dfu));

    dfu.staged_check = ports::StagedCheck::Matched;
    const dfu::Landing landing = dfu::landing_of(dfu);
    CHECK(landing.check == ports::StagedCheck::Matched);
    REQUIRE(landing.staged_key.has_value());
    CHECK((*landing.staged_key)[0] == 0x22);
}
