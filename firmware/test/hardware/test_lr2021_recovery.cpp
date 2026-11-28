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

namespace {

constexpr uint32_t kSilenceCeilingMs = 30000;

bool hears(models::Lr2021& part, Lr2021& radio) {
    const AdsbAir air = adsb_air(adsb::squitter(0x4840D6, 5, 4));
    if (!part.receive_air(air.chips, sizeof(air.chips))) return false;
    uint8_t frame[adsb::kFrameBytes]{};
    return radio.poll(frame, sizeof(frame)).type == Lr2021EventType::Frame;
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
