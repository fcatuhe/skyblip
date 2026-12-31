#include <cstring>
#include <optional>
#include <string>

#include "core/settings/blob.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/installing.h"
#include "products/skyblip_go/pages/recovery.h"
#include "products/skyblip_go/pages/self_test.h"
#include "runtime/tasks.h"
#include "test/support/confirmed.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/product_rig.h"
#include "test/support/stored_settings.h"
#include "test/support/update_rig.h"

using namespace skyblip;

namespace {

void climb_until_the_link_sees_it(Rig& rig) {
    for (int second = 0; second < 20; second++) {
        gnss::GnssSolution climbing{};
        climbing.fix_valid = true;
        climbing.speed_mm_s = 50000;
        climbing.speed_valid = true;
        climbing.track_valid = true;
        climbing.altitude_msl_mm = 1200 * 1000;
        climbing.sentences = 1;
        rig.product.bus().gnss.push(climbing);
        for (int i = 0; i < 10; i++) {
            pass(rig);
            if (config(rig).flight_state() == flight::FlightState::Airborne) return;
        }
    }
}

std::string update_frame(Rig& rig) {
    for (const auto& frame : rig.platform.link().sent) {
        const std::string text = link_text(frame.bytes);
        if (text.find("\"command\":\"update\"") != std::string::npos) return text;
    }
    return "";
}

bool attempt_recorded(Rig& rig) {
    uint8_t blob[dfu::kUpdateRecordBytes];
    size_t count = 0;
    return rig.platform.key_value().read("update", blob, sizeof(blob), count) == Status::Ok;
}

const go::SelfTestPart& storage_row(Rig& rig) {
    for (int i = 0; i < go::kSelfTestPartCount; i++)
        if (std::string(rig.product.self_test().parts[i].name) == "STORAGE")
            return rig.product.self_test().parts[i];
    return rig.product.self_test().parts[0];
}

struct NewerBlob {
    static constexpr size_t kPayload = go::kShippedSettingsReadBytes - settings::kBlobOverhead;
    uint8_t bytes[settings::blob_bytes(kPayload)]{};
    NewerBlob() {
        uint8_t payload[kPayload];
        for (size_t i = 0; i < sizeof(payload); i++) payload[i] = static_cast<uint8_t>(0xA0 + i);
        settings::seal(go::kBlobVersion + 1, payload, sizeof(payload), bytes, sizeof(bytes));
    }
};

bool holds(Rig& rig, const char* key, const uint8_t* blob, size_t blob_bytes) {
    uint8_t stored[go::kShippedSettingsReadBytes];
    size_t count = 0;
    if (rig.platform.key_value().read(key, stored, sizeof(stored), count) != Status::Ok)
        return false;
    return count == blob_bytes && std::memcmp(stored, blob, blob_bytes) == 0;
}

void set_callsign_over_the_link(Rig& rig, const char* callsign) {
    on_ground(rig);
    std::string json = "{\"command\":\"set\",\"callsign\":\"";
    json += callsign;
    json += "\"}";
    rig.send(json.c_str());
    rig.run_for(200);
    config(rig).confirm();
    rig.run_for(3000);
}

}

TEST_CASE("product: an upload that lands parks the device and paints the glass before the swap" *
          doctest::test_suite("main")) {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    rig.run_for(3000);
    CHECK(reads_heading(rig.platform.chips().epd.framebuffer(), go::kReceivingTitle,
                        go::Heading::Interrupt));
    CHECK(rig.platform.dfu().triggered == 0);

    land_upload(rig);
    rig.run_for(200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Install);
    CHECK(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(rig.product.board().rf().sleeps() == 1);
    CHECK_FALSE(rig.product.screen().powered());
    CHECK_FALSE(taken(config(rig)));

    CHECK(rig.platform.dfu().triggered == 0);
    CHECK_FALSE(attempt_recorded(rig));

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(reads_heading(rig.platform.chips().epd.framebuffer(), go::kInstallingTitle,
                        go::Heading::Interrupt));
    CHECK(rig.platform.dfu().triggered == 1);
    CHECK_FALSE(rig.product.ready_to_power_off());
    CHECK(attempt_recorded(rig));

    uint8_t blob[dfu::kUpdateRecordBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("update", blob, sizeof(blob), count) == Status::Ok);
    dfu::UpdateRecord record;
    REQUIRE(dfu::from_blob(blob, count, record));
    CHECK(record.from == kRunning);
    CHECK(record.to == kStaged);
}

TEST_CASE("product: an install waits for a slow glass park to paint and sleep before the swap") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    rig.run_for(3000);
    REQUIRE(reads_heading(rig.platform.chips().epd.framebuffer(), go::kReceivingTitle,
                          go::Heading::Interrupt));

    rig.platform.chips().epd.cold_table_ms_per_celsius = 40;
    rig.platform.chips().epd.sensed_celsius = 0;

    land_upload(rig);
    rig.run_for(power::kParkSettleMs + power::kReleaseSettleMs + 200);
    REQUIRE(rig.product.screen().parking());
    CHECK(rig.platform.dfu().triggered == 0);

    rig.run_for(6000);
    CHECK_FALSE(rig.product.screen().parking());
    CHECK(rig.platform.dfu().triggered == 1);
    CHECK(reads_heading(rig.platform.chips().epd.framebuffer(), go::kInstallingTitle,
                        go::Heading::Interrupt));
    CHECK_FALSE(rig.platform.chips().epd.powered);
}

TEST_CASE("product: with no watchdog running a recovery paints the bootloader page, then reboots") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    on_ground(rig);

    rig.send("{\"command\":\"recovery\"}");
    rig.run_for(200);
    REQUIRE(config(rig).pending() == common::Pending::Recovery);

    config(rig).confirm();
    rig.run_for(200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Recovery);
    CHECK(rig.product.board().rf().sleeps() == 1);
    CHECK(rig.platform.dfu().recoveries == 0);

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    const ui::Canvas& glass = rig.platform.chips().epd.framebuffer();
    CHECK(reads_heading(glass, go::kRecoveryTitle, go::Heading::Interrupt));
    CHECK_FALSE(has_button_key(glass));
    CHECK(rig.platform.dfu().recoveries == 1);
    CHECK_FALSE(rig.product.ready_to_power_off());
}

TEST_CASE("product: under a running watchdog a recovery asks for the press, then drops the rails") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.platform.watchdog().arm() == Status::Ok);
    on_ground(rig);

    rig.send("{\"command\":\"recovery\"}");
    rig.run_for(200);
    config(rig).confirm();
    rig.run_for(200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Recovery);
    CHECK_FALSE(rig.product.ready_to_power_off());
    CHECK(rig.platform.dfu().recoveries == 0);

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    const ui::Canvas& glass = rig.platform.chips().epd.framebuffer();
    CHECK(reads_heading(glass, go::kRecoveryTitle, go::Heading::Interrupt));
    CHECK(reads_button_key(glass, go::kRecoveryStartVerb));
    CHECK(rig.platform.dfu().recoveries == 1);
    CHECK(rig.product.ready_to_power_off());
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Recovery);
}

TEST_CASE("product: the SMP hook's gate opens on the pass after the window is confirmed") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    REQUIRE(config(rig).upload_allowed());
    CHECK_FALSE(rig.platform.dfu().upload_allowed_published);

    pass(rig);
    CHECK(rig.platform.dfu().upload_allowed_published);
}

TEST_CASE("product: the SMP hook learns the version the glass approved, to refuse another early") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(rig.platform.dfu().upload_allowed_published);

    const ports::ImageVersion approved{0, 2, 0, 15};
    CHECK(rig.platform.dfu().approved_version_published == approved);
}

TEST_CASE("product: a take-off leaves the SMP hook's gate open once the window is confirmed") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(rig.platform.dfu().upload_allowed_published);

    climb_until_the_link_sees_it(rig);
    REQUIRE(config(rig).flight_state() == flight::FlightState::Airborne);
    CHECK(rig.platform.dfu().upload_allowed_published);
}

TEST_CASE("product: the SMP hook's gate closes once an accepted upload parks the unit") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(rig.platform.dfu().upload_allowed_published);

    land_upload(rig);
    rig.run_for(200);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::Install);
    CHECK_FALSE(rig.platform.dfu().upload_allowed_published);

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 500);
    REQUIRE(rig.platform.dfu().triggered == 1);
    CHECK_FALSE(rig.platform.dfu().upload_allowed_published);
}

TEST_CASE("product: a switch-off with the window open closes the SMP hook's gate") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(rig.platform.dfu().upload_allowed_published);

    rig.platform.board_gpio().button_down = true;
    rig.run_for(power::kLongPressHoldMs + 200);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::LongPress);
    CHECK_FALSE(rig.platform.dfu().upload_allowed_published);
}

TEST_CASE(
    "product: a press leaves the receiving page open, a tap of the pad closes it, nothing "
    "installs") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    rig.run_for(3000);
    REQUIRE(config(rig).receiving_firmware());

    rig.press();
    rig.run_for(3000);
    REQUIRE(config(rig).receiving_firmware());

    rig.tap();
    rig.run_for(3000);
    CHECK_FALSE(config(rig).receiving_firmware());
    CHECK(rig.last_on(events::Endpoint::Config).find("cancelled") != std::string::npos);
    CHECK_FALSE(reads_heading(rig.platform.chips().epd.framebuffer(), go::kReceivingTitle,
                              go::Heading::Interrupt));

    land_upload(rig);
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.platform.dfu().triggered == 0);
}

TEST_CASE("product: an upload that lands on a critical cell is refused and nothing parks") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    rig.platform.battery().divider_mv = 3400;
    rig.run_for(8000);
    REQUIRE(rig.state().power.level == power::PowerLevel::Critical);

    land_upload(rig);
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(rig.last_on(events::Endpoint::Config).find("low_power") != std::string::npos);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.platform.dfu().triggered == 0);
}

TEST_CASE(
    "product: the image that boots after a revert tells the phone which update did not take") {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);
    install_and_swap(before);
    REQUIRE(before.platform.dfu().triggered == 1);

    Rebooted after(before, kRunning, true, kStaged);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(config(after.rig).image_state() == dfu::ImageState::Reverted);

    after.rig.raise_link();
    after.rig.run(0, 200);
    const std::string frame = update_frame(after.rig);
    CHECK(frame.find("\"image\":\"reverted\"") != std::string::npos);
    CHECK(frame.find("\"from\":\"0.1.0+12\"") != std::string::npos);
    CHECK(frame.find("\"to\":\"0.2.0+15\"") != std::string::npos);

    Rebooted later(after.rig, kRunning, true, kStaged);
    REQUIRE(later.rig.setup() == Status::Ok);
    CHECK(config(later.rig).image_state() == dfu::ImageState::Reverted);
}

TEST_CASE("product: a same-version image the bootloader reverted reads as reverted by its hash") {
    constexpr ports::ImageHash kBase{{0x51, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01}};
    constexpr ports::ImageHash kFull{{0xF0, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02}};
    Rig before;
    stage_versions(before);
    before.platform.dfu().staged_image_version = kRunning;
    before.platform.dfu().running_hash_valid = true;
    before.platform.dfu().running_image_hash = kBase;
    before.platform.dfu().staged_hash_valid = true;
    before.platform.dfu().staged_image_hash = kFull;
    REQUIRE(before.setup() == Status::Ok);
    on_ground(before);
    before.send("{\"command\":\"dfu\",\"version\":\"0.1.0+12\"}");
    before.run_for(200);
    config(before).confirm();
    land_upload(before);
    before.run(before.now_ms, before.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 500);
    REQUIRE(before.platform.dfu().triggered == 1);

    Rebooted after(before, kRunning, true, kRunning);
    after.rig.platform.dfu().running_hash_valid = true;
    after.rig.platform.dfu().running_image_hash = kBase;
    after.rig.platform.dfu().staged_hash_valid = true;
    after.rig.platform.dfu().staged_image_hash = kFull;
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(config(after.rig).image_state() == dfu::ImageState::Reverted);

    Rebooted landed(before, kRunning, true);
    landed.rig.platform.dfu().running_hash_valid = true;
    landed.rig.platform.dfu().running_image_hash = kFull;
    REQUIRE(landed.rig.setup() == Status::Ok);
    CHECK(config(landed.rig).image_state() == dfu::ImageState::Confirmed);
    CHECK_FALSE(attempt_recorded(landed.rig));
}

TEST_CASE(
    "product: an update the bootloader threw away is told apart from one that ran and failed") {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);
    install_and_swap(before);
    REQUIRE(before.platform.dfu().triggered == 1);

    Rebooted after(before, kRunning, true);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(config(after.rig).image_state() == dfu::ImageState::Refused);

    after.rig.raise_link();
    after.rig.run(0, 200);
    const std::string frame = update_frame(after.rig);
    CHECK(frame.find("\"image\":\"refused\"") != std::string::npos);
    CHECK(frame.find("\"to\":\"0.2.0+15\"") != std::string::npos);
}

TEST_CASE("product: the image that lands forgets the attempt once it has confirmed itself") {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);
    install_and_swap(before);
    REQUIRE(before.platform.dfu().triggered == 1);

    Rebooted after(before, kStaged, false);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(config(after.rig).image_state() == dfu::ImageState::Probation);
    CHECK(attempt_recorded(after.rig));

    receiver_speaks_without_a_fix(after.rig);
    after.rig.run(0, 5000);
    CHECK(after.rig.platform.dfu().confirms == 1);
    CHECK(config(after.rig).image_state() == dfu::ImageState::Confirmed);
    CHECK_FALSE(attempt_recorded(after.rig));
}

TEST_CASE("product: an image staged before a restart is not installed by the next window") {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);

    Rebooted after(before, kRunning, true);
    after.rig.platform.dfu().staged_version_valid = true;
    after.rig.platform.dfu().staged_image_version = kStaged;
    REQUIRE(after.rig.setup() == Status::Ok);
    open_upload_window(after.rig);
    after.rig.run_for(2000);
    CHECK(config(after.rig).receiving_firmware());
    CHECK(after.rig.platform.dfu().triggered == 0);
}

namespace {
std::string ask_for(Rig& rig, const char* version) {
    on_ground(rig);
    std::string json = "{\"command\":\"dfu\",\"version\":\"";
    json += version;
    json += "\"}";
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

std::string land(Rig& rig) {
    open_upload_window(rig);
    land_upload(rig);
    return rig.last_on(events::Endpoint::Config);
}
}

TEST_CASE(
    "product: a second version asked for in an open window installs only once the glass approves "
    "it") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(config(rig).upload_allowed());

    ask_for(rig, "0.3.0+20");
    rig.platform.dfu().staged_image_version = ports::ImageVersion{0, 3, 0, 20};
    rig.run_for(common::kPromptCeilingMs + 200);
    CHECK(rig.platform.dfu().approved_version_published == kStaged);

    land_upload(rig);
    rig.run_for(200);
    CHECK(rig.last_on(events::Endpoint::Config).find("\"reason\":\"not_approved\"") !=
          std::string::npos);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.platform.dfu().triggered == 0);
}

TEST_CASE(
    "product: cancelling a prompt while a finished upload is held still installs the held image") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);

    rig.send("{\"command\":\"set\",\"callsign\":\"F-JABC\"}");
    rig.run_for(200);
    REQUIRE(config(rig).pending() == common::Pending::Set);

    land_upload(rig);
    rig.run_for(200);
    REQUIRE(config(rig).pending() == common::Pending::Set);
    REQUIRE_FALSE(rig.product.shutdown().going_down());

    config(rig).cancel();
    rig.run_for(200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Install);

    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(rig.platform.dfu().triggered == 1);
}

TEST_CASE("product: cancelling a second firmware prompt leaves the approved upload window open") {
    Rig rig;
    stage_versions(rig);
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    pass(rig);
    REQUIRE(config(rig).upload_allowed());

    ask_for(rig, "0.3.0+20");
    REQUIRE(config(rig).pending() == common::Pending::Dfu);

    config(rig).cancel();
    CHECK(config(rig).upload_allowed());

    land_upload(rig);
    rig.run_for(200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::Install);
}

TEST_CASE(
    "product: an image signed by a key the bootloader does not trust lands and is not installed" *
    doctest::test_suite("main")) {
    Rig rig;
    stage_versions(rig);
    sign(rig, 0x21, 0x42);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(land(rig).find("\"reason\":\"wrong_key\"") != std::string::npos);
    CHECK_FALSE(config(rig).receiving_firmware());
    CHECK(rig.platform.dfu().triggered == 0);
}

namespace {
void trust(Rig& rig, std::initializer_list<uint8_t> keys) {
    ports::BootloaderKeys& bootloader = rig.platform.dfu().bootloader;
    for (uint8_t key : keys) bootloader.keys[bootloader.count++].fill(key);
}
}

TEST_CASE("product: a development bootloader installs a release over a development image") {
    Rig rig;
    stage_versions(rig);
    sign(rig, 0x21, 0x88);
    trust(rig, {0x21, 0x88});
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    land_upload(rig);
    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(rig.platform.dfu().triggered == 1);
}

TEST_CASE("product: a development bootloader takes a development image back over a release") {
    Rig rig;
    stage_versions(rig);
    sign(rig, 0x88, 0x21);
    trust(rig, {0x21, 0x88});
    REQUIRE(rig.setup() == Status::Ok);
    open_upload_window(rig);
    land_upload(rig);
    rig.run(rig.now_ms, rig.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(rig.platform.dfu().triggered == 1);
}

TEST_CASE("product: a release bootloader refuses a development image whatever the unit runs") {
    Rig rig;
    stage_versions(rig);
    sign(rig, 0x21, 0x21);
    trust(rig, {0x88});
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(land(rig).find("\"reason\":\"wrong_key\"") != std::string::npos);
    CHECK(rig.platform.dfu().triggered == 0);
}

TEST_CASE("product: an image with no key hash at all is refused as the wrong key") {
    Rig rig;
    stage_versions(rig);
    sign(rig, 0x21, 0x21);
    rig.platform.dfu().staged_key_valid = false;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(land(rig).find("\"reason\":\"wrong_key\"") != std::string::npos);
    CHECK(rig.platform.dfu().triggered == 0);
}

TEST_CASE("product: a release unit refuses to ask for an older image, and asks for the same one" *
          doctest::test_suite("main")) {
    Rig older;
    stage_versions(older);
    REQUIRE(older.setup() == Status::Ok);
    CHECK(ask_for(older, "0.1.0+11").find("\"reason\":\"older\"") != std::string::npos);
    CHECK(config(older).pending() == common::Pending::None);

    Rig same;
    stage_versions(same);
    REQUIRE(same.setup() == Status::Ok);
    CHECK(ask_for(same, "0.1.0+12").find("confirm_dfu") != std::string::npos);
    CHECK(config(same).pending() == common::Pending::Dfu);
}

TEST_CASE("product: a development unit asks for an older image") {
    Rig rig;
    stage_versions(rig);
    rig.platform.dfu().allows_downgrade = true;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(ask_for(rig, "0.1.0+3").find("confirm_dfu") != std::string::npos);
    CHECK(config(rig).pending() == common::Pending::Dfu);
}

TEST_CASE("product: the update frame names the trusted key and, on a development unit, the rule") {
    Rig release;
    sign(release, 0x21, 0x21);
    release.platform.dfu().running_signer[1] = 0x26;
    REQUIRE(release.setup() == Status::Ok);
    release.send("{\"command\":\"update\"}");
    release.run(0, 200);
    const std::string said = release.last_on(events::Endpoint::Config);
    CHECK(said.find("\"key\":\"21262121\"") != std::string::npos);
    CHECK(said.find("\"downgrade\"") == std::string::npos);

    Rig development;
    sign(development, 0x21, 0x21);
    development.platform.dfu().allows_downgrade = true;
    REQUIRE(development.setup() == Status::Ok);
    development.send("{\"command\":\"update\"}");
    development.run(0, 200);
    CHECK(development.last_on(events::Endpoint::Config).find("\"downgrade\":true") !=
          std::string::npos);
    CHECK(development.last_on(events::Endpoint::Config).find("bootloader_keys") ==
          std::string::npos);
}

TEST_CASE("product: the update frame names every key the bootloader trusts") {
    Rig rig;
    sign(rig, 0x88, 0x88);
    trust(rig, {0x21, 0x88});
    REQUIRE(rig.setup() == Status::Ok);
    rig.send("{\"command\":\"update\"}");
    rig.run(0, 200);
    const std::string said = rig.last_on(events::Endpoint::Config);
    CHECK(said.find("\"key\":\"88888888\"") != std::string::npos);
    CHECK(said.find("\"bootloader_keys\":\"2121212188888888\"") != std::string::npos);
}

TEST_CASE("product: an image nobody staged over the air clears a stale attempt") {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);
    install_and_swap(before);
    REQUIRE(attempt_recorded(before));

    Rebooted flashed(before, ports::ImageVersion{0, 3, 0, 1}, true);
    REQUIRE(flashed.rig.setup() == Status::Ok);
    CHECK(config(flashed.rig).image_state() == dfu::ImageState::Confirmed);
    CHECK_FALSE(attempt_recorded(flashed.rig));
}

TEST_CASE("product: a set on an image older than its settings never writes over them") {
    Rig rig;
    const NewerBlob newer;
    REQUIRE(rig.platform.key_value().write("settings", newer.bytes, sizeof(newer.bytes)) ==
            Status::Ok);
    REQUIRE(rig.setup() == Status::Ok);

    set_callsign_over_the_link(rig, "F-JABC");
    CHECK(std::string(rig.settings().flown().callsign) == "F-JABC");
    CHECK(holds(rig, "settings", newer.bytes, sizeof(newer.bytes)));

    Rebooted after(rig, kRunning, true);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(std::string(after.rig.settings().flown().callsign) == "F-JABC");
    CHECK(after.rig.product.config_link().settings_fallback() == settings::Fallback::Prior);
    CHECK(holds(after.rig, "settings", newer.bytes, sizeof(newer.bytes)));
}

TEST_CASE("product: an image with nothing of its own beside a newer blob starts from defaults") {
    Rig rig;
    const NewerBlob newer;
    REQUIRE(rig.platform.key_value().write("settings", newer.bytes, sizeof(newer.bytes)) ==
            Status::Ok);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::Defaults);
    CHECK(rig.settings().alarm == go::defaults().alarm);
    CHECK(holds(rig, "settings", newer.bytes, sizeof(newer.bytes)));
}

TEST_CASE("product: settings that fell back to defaults are said on the self test and to a phone" *
          doctest::test_suite("main")) {
    Rig rig;
    const NewerBlob newer;
    REQUIRE(rig.platform.key_value().write("settings", newer.bytes, sizeof(newer.bytes)) ==
            Status::Ok);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(std::string(storage_row(rig).detail) == go::kStorageOnDefaults);

    rig.raise_link();
    rig.run(0, 200);
    const std::string frame = update_frame(rig);
    CHECK(frame.find("\"image\":\"confirmed\"") != std::string::npos);
    CHECK(frame.find("\"settings\":\"defaults\"") != std::string::npos);
}

TEST_CASE("product: a sector that lost a bit is written over, not kept as a newer image's") {
    Rig rig;
    NewerBlob torn;
    torn.bytes[3] ^= 0x01;
    REQUIRE(rig.platform.key_value().write("settings", torn.bytes, sizeof(torn.bytes)) ==
            Status::Ok);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::Defaults);

    set_callsign_over_the_link(rig, "F-JABC");
    go::Settings stored;
    REQUIRE(stored_go_settings(rig.platform.key_value(), stored));
    CHECK(std::string(stored.flown().callsign) == "F-JABC");
}

TEST_CASE("product: a revert puts back the settings the pilot had when the swap began" *
          doctest::test_suite("main")) {
    Rig before;
    stage_versions(before);
    REQUIRE(before.setup() == Status::Ok);
    set_callsign_over_the_link(before, "D-KXYZ");
    install_and_swap(before);
    REQUIRE(before.platform.dfu().triggered == 1);

    Rebooted landed(before, kStaged, false);
    const NewerBlob newer;
    REQUIRE(landed.rig.platform.key_value().write("settings", newer.bytes, sizeof(newer.bytes)) ==
            Status::Ok);

    Rebooted reverted(landed.rig, kRunning, true, kStaged);
    REQUIRE(reverted.rig.setup() == Status::Ok);
    CHECK(config(reverted.rig).image_state() == dfu::ImageState::Reverted);
    CHECK(std::string(reverted.rig.settings().flown().callsign) == "D-KXYZ");
    CHECK(reverted.rig.product.config_link().settings_fallback() == settings::Fallback::Prior);

    reverted.rig.raise_link();
    reverted.rig.run(0, 200);
    const std::string frame = update_frame(reverted.rig);
    CHECK(frame.find("\"image\":\"reverted\"") != std::string::npos);
    CHECK(frame.find("\"settings\":\"prior\"") != std::string::npos);
}

TEST_CASE(
    "product: a finished upload that lands before cancel or a second DFU request in the same pass "
    "still installs") {
    Rig cancelled;
    stage_versions(cancelled);
    REQUIRE(cancelled.setup() == Status::Ok);
    open_upload_window(cancelled);
    pass(cancelled);

    cancelled.platform.dfu().finished_upload = true;
    config(cancelled).cancel();
    cancelled.run_for(200);
    CHECK(cancelled.product.shutdown().reason() == power::ShutdownReason::Install);
    cancelled.run(cancelled.now_ms,
                  cancelled.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(cancelled.platform.dfu().triggered == 1);

    Rig second_dfu;
    stage_versions(second_dfu);
    REQUIRE(second_dfu.setup() == Status::Ok);
    open_upload_window(second_dfu);
    pass(second_dfu);

    second_dfu.platform.dfu().finished_upload = true;
    second_dfu.send("{\"command\":\"dfu\",\"version\":\"0.3.0+20\"}");
    pass(second_dfu);
    CHECK(second_dfu.product.shutdown().reason() == power::ShutdownReason::Install);
    second_dfu.run(second_dfu.now_ms,
                   second_dfu.now_ms + power::kParkSettleMs + power::kReleaseSettleMs + 5000);
    CHECK(second_dfu.platform.dfu().triggered == 1);
}
