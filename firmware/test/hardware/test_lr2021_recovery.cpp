// How the LR2021 driver brings back a part that went deaf without resetting, as ADSBee 1421 does.
#include <cstdint>

#include "doctest/doctest.h"
#include "hardware/parts/lr2021/lr2021.h"
#include "hardware/parts/lr2021/model.h"
#include "protocols/adsb/message.h"
#include "test/support/adsb_frames.h"
#include "test/support/lr2021_rig.h"

using namespace skyblip;
using parts::Lr2021;
using parts::Lr2021EventType;
using parts::Lr2021Mode;
namespace chip = skyblip::parts::lr2021;

namespace {

constexpr uint32_t kSilenceCeilingMs = 30000;
constexpr uint8_t kBatchFrames = static_cast<uint8_t>(chip::kFifoFrames);

bool hears(models::Lr2021& part, Lr2021& radio) {
    const AdsbAir air = adsb_air(adsb::squitter(0x4840D6, 5, 4));
    if (!part.receive_air(air.chips, sizeof(air.chips))) return false;
    uint8_t frame[adsb::kFrameBytes]{};
    return radio.poll(frame, sizeof(frame)).type == Lr2021EventType::Frame;
}

void unsound(Lr2021& radio, uint32_t frames) {
    for (; frames >= kBatchFrames; frames -= kBatchFrames) radio.screened(kBatchFrames, 0);
    if (frames != 0) radio.screened(static_cast<uint8_t>(frames), 0);
}

}  // namespace

// The part can drop to standby on its own, and only the 30 s silence ceiling noticed.
TEST_CASE("lr2021: a part read out of Rx for a second is re-armed before the silence ceiling") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    part.mode = models::Lr2021::Mode::StandbyRc;
    uint8_t frame[adsb::kFrameBytes]{};
    (void)radio.poll(frame, sizeof(frame));
    CHECK_FALSE(radio.service(999, kSilenceCeilingMs));
    (void)radio.poll(frame, sizeof(frame));
    CHECK(radio.service(1, kSilenceCeilingMs));
    CHECK(radio.rearms() == 1);
    CHECK(radio.resets() == 0);
    CHECK(part.refused.empty());
    CHECK(part.listening_for_adsb());
    CHECK(hears(part, radio));
}

TEST_CASE("lr2021: a part read in Rx again within the second is left alone") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    uint8_t frame[adsb::kFrameBytes]{};
    part.mode = models::Lr2021::Mode::StandbyRc;
    (void)radio.poll(frame, sizeof(frame));
    CHECK_FALSE(radio.service(600, kSilenceCeilingMs));
    part.mode = models::Lr2021::Mode::Receive;
    (void)radio.poll(frame, sizeof(frame));
    CHECK_FALSE(radio.service(600, kSilenceCeilingMs));
    part.mode = models::Lr2021::Mode::StandbyRc;
    (void)radio.poll(frame, sizeof(frame));
    CHECK_FALSE(radio.service(600, kSilenceCeilingMs));
    CHECK(radio.rearms() == 0);
}

// TLA+ found a part on a lost setup that hands up nothing re-armed every 30 s, deaf for good.
TEST_CASE("lr2021: a re-arm due while no sound frame came since the last is a bring-up") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    CHECK(radio.service(kSilenceCeilingMs, kSilenceCeilingMs));
    CHECK(radio.rearms() == 1);
    radio.screened(kBatchFrames, 0);
    CHECK(radio.service(kSilenceCeilingMs, kSilenceCeilingMs));
    CHECK(radio.rearms() == 1);
    CHECK(radio.resets() == 1);
    CHECK(part.listening_for_adsb());

    CHECK(radio.service(kSilenceCeilingMs, kSilenceCeilingMs));
    CHECK(radio.rearms() == 2);
    CHECK(radio.resets() == 1);
}

TEST_CASE("lr2021: a sound frame after a re-arm keeps the next one a re-arm") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    CHECK(radio.service(kSilenceCeilingMs, kSilenceCeilingMs));
    radio.screened(1, 1);
    CHECK(radio.service(kSilenceCeilingMs, kSilenceCeilingMs));
    CHECK(radio.rearms() == 2);
    CHECK(radio.resets() == 0);
}

TEST_CASE("lr2021: a part that falls out of Rx again before a sound frame is brought up") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    uint8_t frame[adsb::kFrameBytes]{};
    for (int fall = 0; fall < 2; fall++) {
        part.mode = models::Lr2021::Mode::StandbyRc;
        (void)radio.poll(frame, sizeof(frame));
        CHECK(radio.service(chip::kReceiveLossCeilingMs, kSilenceCeilingMs));
    }
    CHECK(radio.rearms() == 1);
    CHECK(radio.resets() == 1);
    CHECK(hears(part, radio));
}

// A part in Rx on a lost setup or a shifted FIFO reads healthy, and only the frames show it.
TEST_CASE("lr2021: a thousand frames with no sound one bring the part up from NRESET") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    const int pulses = part.reset_pulses;
    unsound(radio, chip::kUnsoundCeilingFrames - 1);
    CHECK_FALSE(radio.service(chip::kUnsoundCeilingMs, kSilenceCeilingMs));
    unsound(radio, 1);
    CHECK(radio.service(1, kSilenceCeilingMs));
    CHECK(radio.resets() == 1);
    CHECK(radio.rearms() == 0);
    CHECK(part.reset_pulses == pulses + 1);
    CHECK(radio.mode() == Lr2021Mode::Receive);
    CHECK(part.listening_for_adsb());
    CHECK(hears(part, radio));

    unsound(radio, chip::kUnsoundCeilingFrames);
    CHECK_FALSE(radio.service(chip::kUnsoundCeilingMs - 1, kSilenceCeilingMs));
}

TEST_CASE("lr2021: noise is not enough for a bring-up until the time floor passes too") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    unsound(radio, 5 * chip::kUnsoundCeilingFrames);
    CHECK_FALSE(radio.service(chip::kUnsoundCeilingMs - 1, kSilenceCeilingMs));
    CHECK(radio.service(1, kSilenceCeilingMs));
    CHECK(radio.resets() == 1);
}

TEST_CASE("lr2021: one sound frame starts the noise count and its clock again") {
    models::Lr2021 part;
    Lr2021 radio = lr2021_receiving(part);
    unsound(radio, chip::kUnsoundCeilingFrames - 1);
    CHECK_FALSE(radio.service(chip::kUnsoundCeilingMs, kSilenceCeilingMs));
    radio.screened(kBatchFrames, 1);
    unsound(radio, chip::kUnsoundCeilingFrames);
    CHECK_FALSE(radio.service(chip::kUnsoundCeilingMs - 1, kSilenceCeilingMs));
    CHECK(radio.resets() == 0);
}
