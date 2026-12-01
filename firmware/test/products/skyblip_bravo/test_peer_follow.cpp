#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/log_transfer.h"
#include "test/support/paired_link.h"
#include "test/support/registry_frames.h"

using namespace skyblip;

namespace {

constexpr uint32_t kAircraft = 0x3C6586;
constexpr int32_t kSpeedMmS = 25000;
constexpr uint32_t kStepMs = 10;
constexpr events::BluetoothAddress kStranger{1, {0x01, 0x02, 0x03, 0x04, 0x05, 0xC6}};

std::string sentence_field(const std::string& sentence, int index) {
    size_t at = 0;
    for (int i = 0; i < index; i++) at = sentence.find(',', at) + 1;
    return sentence.substr(at, sentence.find_first_of(",*", at) - at);
}

struct Call {
    std::string alarm{"loud"};
    std::string announcing{"none"};
    uint32_t announcement{0};
    std::string undismissed{"none"};
    bool paired{true};
    uint32_t boot_epoch{7};
};

Call advisory(uint32_t announcement, const char* alarm = "loud") {
    return Call{alarm, "advisory", announcement, "advisory", true};
}

std::string claim_json(const Call& call) {
    return complete_registry_frame(
        std::string("{\"command\":\"peer_claim\",\"boot_epoch\":") +
        std::to_string(call.boot_epoch) + ",\"paired\":" + (call.paired ? "true" : "false") +
        ",\"alarm\":\"" + call.alarm + "\",\"announcing\":\"" + call.announcing +
        "\",\"announcement\":" + std::to_string(call.announcement) + ",\"undismissed\":\"" +
        call.undismissed + "\"}");
}

struct Pinned {
    BravoRig rig{};
    PairedLink go{rig.platform.link()};
    PairedLink* stranger{nullptr};
    std::vector<std::string> to_go{};
    std::vector<std::string> to_stranger{};
    int32_t speed_mm_s{kSpeedMmS};

    Pinned() {
        REQUIRE(rig.setup() == Status::Ok);
        rig.product.settings().peer = bravo::pin_of(PairedLink::kCentralAddress);
        REQUIRE(go.connect());
    }

    void run_for(uint32_t span_ms) {
        for (uint32_t stepped = 0; stepped < span_ms; stepped += kStepMs) {
            rig.step();
            go.pump();
            if (stranger != nullptr) stranger->pump();
            rig.now_ms += kStepMs;
            for (std::string frame; go.take(frame);) to_go.push_back(link_text(frame));
            if (stranger != nullptr)
                for (std::string frame; stranger->take(frame);)
                    to_stranger.push_back(link_text(frame));
        }
    }

    void claim(const Call& call) { REQUIRE(go.write(claim_json(call)) == Status::Ok); }

    void second(const Call* call) {
        rig.push_fix(speed_mm_s);
        if (call != nullptr) claim(*call);
        run_for(1000);
        rig.utc_offset_s++;
    }

    void seconds(uint32_t count, const Call* call) {
        for (uint32_t i = 0; i < count; i++) second(call);
    }

    void heard_ahead(const Call* call) {
        rig.hear_aircraft(kAircraft, 800);
        second(call);
        REQUIRE(rig.state().alarm_level == traffic::Level::Advisory);
    }

    uint32_t tones() { return rig.platform.annunciator().tone_commands(); }
    uint32_t motor_starts() { return rig.platform.annunciator().motor_starts(); }
    traffic::Level lamp_level() { return rig.state().alarm_undismissed; }

    static std::string last_health(const std::vector<std::string>& frames) {
        for (auto it = frames.rbegin(); it != frames.rend(); ++it)
            if (field(*it, "command") == "health") return *it;
        return std::string();
    }
};

const Call kQuiet{};

}

TEST_CASE("bravo follow: Bravo plays its Go's call, not its own grading, which NMEA still carries" *
          doctest::test_suite("main")) {
    Pinned pinned;
    pinned.rig.raise_link(3);
    pinned.seconds(20, &kQuiet);
    const uint32_t tones = pinned.tones();
    pinned.heard_ahead(&kQuiet);
    pinned.seconds(2, &kQuiet);
    CHECK(pinned.tones() == tones);
    CHECK(pinned.lamp_level() == traffic::Level::None);
    CHECK(sentence_field(pinned.rig.last_of("$PFLAU"), 5) != "0");

    const Call call = advisory(1);
    pinned.claim(call);
    pinned.run_for(100);
    CHECK(pinned.tones() > tones);
    CHECK(pinned.motor_starts() > 0);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
    CHECK(pinned.rig.state().followed_call.has_value());
}

TEST_CASE("bravo follow: a new announcement under a standing level is called again") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    Call call = advisory(1);
    pinned.second(&call);
    const uint32_t first = pinned.tones();
    REQUIRE(first > 0);
    pinned.seconds(3, &call);
    CHECK(pinned.tones() == first);

    call = advisory(2);
    pinned.second(&call);
    CHECK(pinned.tones() > first);
}

TEST_CASE("bravo follow: Bravo plays the Go's call at the Go's alarm, whatever its own says") {
    Pinned pinned;
    pinned.rig.product.settings().alarm = bravo::Alarm::Off;
    pinned.seconds(20, &kQuiet);

    const Call soft = advisory(1, "soft");
    pinned.second(&soft);
    CHECK(pinned.rig.platform.annunciator().loudness() == ports::Loudness::Soft);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
    CHECK(pinned.rig.product.settings().go_alarm == bravo::Alarm::Soft);
    CHECK(pinned.rig.product.settings().alarm == bravo::Alarm::Off);

    const uint32_t tones = pinned.tones();
    const Call visual = advisory(2, "visual");
    pinned.second(&visual);
    CHECK(pinned.tones() == tones);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
    CHECK(pinned.rig.lamp() == indication::Condition::Alarm);

    Call off = advisory(3, "off");
    off.undismissed = "none";
    pinned.second(&off);
    CHECK(pinned.tones() == tones);
    CHECK(pinned.lamp_level() == traffic::Level::None);
    CHECK(pinned.rig.lamp() != indication::Condition::Alarm);
}

TEST_CASE("bravo follow: a press dismisses the Go's call at once and tells the Go in health") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    const Call call = advisory(5);
    pinned.second(&call);
    REQUIRE(pinned.lamp_level() == traffic::Level::Advisory);
    CHECK(field(Pinned::last_health(pinned.to_go), "dismissed_announcement").empty());

    const size_t sent = pinned.to_go.size();
    pinned.rig.platform.set_button_down(true);
    pinned.run_for(150);
    pinned.rig.platform.set_button_down(false);
    pinned.run_for(150);
    CHECK(pinned.lamp_level() == traffic::Level::None);
    CHECK_FALSE(pinned.rig.platform.annunciator().sounding());
    const std::vector<std::string> after(pinned.to_go.begin() + static_cast<long>(sent),
                                         pinned.to_go.end());
    CHECK(field(Pinned::last_health(after), "dismissed_announcement") == "5");

    const uint32_t tones = pinned.tones();
    pinned.seconds(2, &call);
    CHECK(pinned.tones() == tones);
    CHECK(pinned.lamp_level() == traffic::Level::None);

    const Call next = advisory(6);
    pinned.second(&next);
    CHECK(pinned.tones() > tones);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
}

TEST_CASE("bravo follow: a press on one Go's call never silences the Go that replaces it") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    const Call first = advisory(5);
    pinned.second(&first);
    pinned.rig.platform.set_button_down(true);
    pinned.run_for(150);
    pinned.rig.platform.set_button_down(false);
    pinned.run_for(150);
    REQUIRE(pinned.lamp_level() == traffic::Level::None);

    PairedLink next{pinned.rig.platform.link(), 2, kStranger};
    pinned.stranger = &next;
    REQUIRE(next.connect());
    Call asking = kQuiet;
    asking.paired = false;
    asking.boot_epoch = 8;
    REQUIRE(next.write(claim_json(asking)) == Status::Ok);
    pinned.second(&first);
    REQUIRE(pinned.rig.product.peer().requested());
    REQUIRE(pinned.rig.product.peer().answer(pinned.rig.now_ms));
    pinned.second(&first);

    Call quiet = kQuiet;
    quiet.announcement = 4;
    quiet.boot_epoch = 8;
    const size_t sent = pinned.to_stranger.size();
    REQUIRE(next.write(claim_json(quiet)) == Status::Ok);
    pinned.second(&first);
    REQUIRE(pinned.rig.product.peer().paired());

    Call replacing = advisory(5);
    replacing.boot_epoch = 8;
    const uint32_t tones = pinned.tones();
    REQUIRE(next.write(claim_json(replacing)) == Status::Ok);
    pinned.second(&first);
    CHECK(pinned.tones() > tones);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
    for (size_t i = sent; i < pinned.to_stranger.size(); i++)
        CHECK(field(pinned.to_stranger[i], "dismissed_announcement").empty());
}

TEST_CASE("bravo follow: with its Go's link down, Bravo grades its own ADS-B at the Go's alarm" *
          doctest::test_suite("main")) {
    Pinned pinned;
    const Call soft{"soft"};
    pinned.seconds(20, &soft);
    REQUIRE(pinned.rig.product.alarm().alarm_in_force() == bravo::Alarm::Soft);

    pinned.go.drop();
    pinned.run_for(100);
    CHECK_FALSE(pinned.rig.state().followed_call.has_value());
    const uint32_t tones = pinned.tones();
    pinned.heard_ahead(nullptr);
    CHECK(pinned.tones() > tones);
    CHECK(pinned.rig.platform.annunciator().loudness() == ports::Loudness::Soft);
    CHECK(pinned.lamp_level() == traffic::Level::Advisory);
}

TEST_CASE("bravo follow: claims that stop on a link still up give Bravo its own grading back") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    const uint32_t tones = pinned.tones();
    pinned.heard_ahead(&kQuiet);
    REQUIRE(pinned.tones() == tones);

    pinned.run_for(bravo::PeerService::kCallMaxAgeMs - 1000 - 100);
    CHECK(pinned.tones() == tones);
    CHECK(pinned.rig.state().followed_call.has_value());
    pinned.run_for(200);
    CHECK(pinned.tones() > tones);
    CHECK_FALSE(pinned.rig.state().followed_call.has_value());
}

TEST_CASE("bravo follow: a Go that unpairs gives Bravo back its own alarm and its own grading") {
    Pinned pinned;
    pinned.rig.product.settings().alarm = bravo::Alarm::Visual;
    const Call loud{"loud"};
    pinned.seconds(20, &loud);
    REQUIRE(pinned.rig.product.alarm().alarm_in_force() == bravo::Alarm::Loud);

    Call farewell = loud;
    farewell.paired = false;
    pinned.claim(farewell);
    pinned.run_for(100);
    CHECK_FALSE(pinned.rig.product.peer().paired());
    CHECK_FALSE(pinned.rig.state().followed_call.has_value());
    CHECK(pinned.rig.product.alarm().alarm_in_force() == bravo::Alarm::Visual);
    CHECK(pinned.rig.product.settings().alarm == bravo::Alarm::Visual);
}

TEST_CASE("bravo follow: a claim from a Go Bravo has not pinned sets neither its call nor alarm") {
    Pinned pinned;
    PairedLink stranger{pinned.rig.platform.link(), 2, kStranger};
    pinned.stranger = &stranger;
    REQUIRE(stranger.connect());
    const Call quiet_soft{"soft"};
    for (int i = 0; i < 20; i++) {
        REQUIRE(stranger.write(claim_json(advisory(1, "off"))) == Status::Ok);
        pinned.second(&quiet_soft);
    }
    CHECK(pinned.rig.product.settings().go_alarm == bravo::Alarm::Soft);
    CHECK(pinned.lamp_level() == traffic::Level::None);

    pinned.rig.platform.set_button_down(true);
    pinned.run_for(150);
    pinned.rig.platform.set_button_down(false);
    pinned.run_for(1500);
    CHECK(field(Pinned::last_health(pinned.to_stranger), "dismissed_announcement").empty());
}

TEST_CASE("bravo follow: the Go's last alarm comes back from flash after Bravo's reboot") {
    platform::host::MeshtrackerX1 platform;
    {
        Bravo first{platform};
        REQUIRE(first.setup() == Status::Ok);
        first.settings().peer = bravo::pin_of(PairedLink::kCentralAddress);
        first.settings().go_alarm = bravo::Alarm::Soft;
        first.config_link().config().note_settings_changed();
        first.config_link().flush_settings(1000);
    }
    Bravo second{platform};
    REQUIRE(second.setup() == Status::Ok);
    CHECK(second.settings().go_alarm == bravo::Alarm::Soft);
    CHECK(second.settings().alarm == bravo::Alarm::Loud);
    CHECK(second.alarm().alarm_in_force() == bravo::Alarm::Soft);
}

TEST_CASE("bravo follow: in flight, a paired Bravo that loses its Go plays one low note") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    REQUIRE(pinned.rig.state().flight.confirmed_state == flight::FlightState::Airborne);
    const uint32_t tones = pinned.tones();
    pinned.go.drop();
    pinned.run_for(100);
    CHECK(pinned.tones() == tones + 1);
    CHECK(pinned.rig.platform.annunciator().pitch_hz() == annunciation::kNoteC7Hz);
    CHECK(pinned.motor_starts() == 0);
    pinned.run_for(annunciation::kPeerLostNoteMs + 100);
    CHECK_FALSE(pinned.rig.platform.annunciator().sounding());
    pinned.seconds(5, nullptr);
    CHECK(pinned.tones() == tones + 1);
}

TEST_CASE("bravo follow: claims that stop in flight are a lost Go too, said once") {
    Pinned pinned;
    pinned.seconds(20, &kQuiet);
    const uint32_t tones = pinned.tones();
    pinned.seconds(5, nullptr);
    CHECK_FALSE(pinned.rig.state().followed_call.has_value());
    CHECK(pinned.tones() == tones + 1);
}

TEST_CASE("bravo follow: no note for a lost Go on the ground, at a silent alarm, or on unpairing") {
    SUBCASE("on the ground") {
        Pinned pinned;
        pinned.speed_mm_s = 0;
        pinned.seconds(20, &kQuiet);
        REQUIRE(pinned.rig.state().flight.confirmed_state != flight::FlightState::Airborne);
        const uint32_t tones = pinned.tones();
        pinned.go.drop();
        pinned.run_for(1000);
        CHECK(pinned.tones() == tones);
    }
    SUBCASE("at visual") {
        Pinned pinned;
        const Call visual{"visual"};
        pinned.seconds(20, &visual);
        const uint32_t tones = pinned.tones();
        pinned.go.drop();
        pinned.run_for(1000);
        CHECK(pinned.tones() == tones);
    }
    SUBCASE("on unpairing") {
        Pinned pinned;
        pinned.seconds(20, &kQuiet);
        const uint32_t tones = pinned.tones();
        Call farewell = kQuiet;
        farewell.paired = false;
        pinned.claim(farewell);
        pinned.run_for(100);
        REQUIRE_FALSE(pinned.rig.product.peer().paired());
        pinned.go.drop();
        pinned.run_for(1000);
        CHECK(pinned.tones() == tones);
    }
}
