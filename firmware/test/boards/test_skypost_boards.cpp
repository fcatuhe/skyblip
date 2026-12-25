#include <cstdint>

#include "boards/heltec/wifi_lora_32_v4/profile.h"
#include "boards/lilygo/t_beam_supreme/glass.h"
#include "boards/lilygo/t_beam_supreme/profile.h"
#include "core/power/pack.h"
#include "core/uplink/band_o.h"
#include "doctest/doctest.h"

using namespace skyblip;

namespace {

namespace t_beam = boards::t_beam_supreme;
namespace heltec = boards::wifi_lora_32_v4;
using TBeam = t_beam::BoardProfile;
using Heltec = heltec::BoardProfile;

template <class BoardProfile>
int32_t erp_centi_dbm(int32_t gain_centi_dbd, int32_t loss_centi_db) {
    return int32_t{uplink::conducted_power_dbm(gain_centi_dbd, loss_centi_db,
                                               BoardProfile::kRadioCeilingDbm)} *
               100 +
           gain_centi_dbd - loss_centi_db;
}

}

TEST_CASE("skypost boards: both packs warn in order before the station goes flat" *
          doctest::test_suite("main")) {
    static_assert(power::fits(TBeam::kPack) && power::fits(Heltec::kPack));
    for (const power::Pack* pack : {&TBeam::kPack, &Heltec::kPack}) {
        CHECK(pack->ladder.low_mv == power::kStationLadder.low_mv);
        CHECK(power::percent_from_mv(pack->curve, power::kFlatMv) == 0);
        CHECK(power::percent_from_mv(pack->curve, 4200) == 100);
    }
    CHECK(TBeam::kPackMah == 3000);
    CHECK(Heltec::kPackMah == 3000);
    CHECK(TBeam::kTypicalDrawMa == 140);
    CHECK(Heltec::kTypicalDrawMa == 140);
}

TEST_CASE("skypost boards: the T-Beam never asks its radio for more than 22 dBm" *
          doctest::test_suite("main")) {
    for (int32_t gain = -500; gain <= 1500; gain += 25) {
        CAPTURE(gain);
        CHECK(uplink::conducted_power_dbm(gain, 50, TBeam::kRadioCeilingDbm) <= 22);
        CHECK(erp_centi_dbm<TBeam>(gain, 50) <= 2700);
    }
    CHECK(int(uplink::conducted_power_dbm(200, 50, TBeam::kRadioCeilingDbm)) == 22);
}

TEST_CASE("skypost boards: the Heltec's amplifier is held to 27 dBm ERP" *
          doctest::test_suite("main")) {
    CHECK(int(Heltec::kRadioCeilingDbm) == 28);
    CHECK(int(uplink::conducted_power_dbm(0, 0, Heltec::kRadioCeilingDbm)) == 27);
    CHECK(int(uplink::conducted_power_dbm(200, 50, Heltec::kRadioCeilingDbm)) == 25);
    for (int32_t gain = -500; gain <= 1500; gain += 25) {
        CAPTURE(gain);
        CHECK(erp_centi_dbm<Heltec>(gain, 0) <= 2700);
    }
}

TEST_CASE("skypost boards: a board says which parts it carries and stands upright") {
    CHECK(TBeam::kHasAxp2101);
    CHECK_FALSE(TBeam::kHasFem);
    CHECK_FALSE(Heltec::kHasAxp2101);
    CHECK(Heltec::kHasFem);
    CHECK(TBeam::kDisplayWidth == 64);
    CHECK(TBeam::kDisplayHeight == 128);
    CHECK(TBeam::kDisplayWidth == t_beam::Glass::kUprightWidth);
    CHECK(TBeam::kDisplayHeight == t_beam::Glass::kUprightHeight);
    CHECK(Heltec::kDisplayWidth == 240);
    CHECK(Heltec::kDisplayHeight == 320);
}

TEST_CASE("skypost boards: the T-Beam's pins are the ones its pinout gives") {
    CHECK(t_beam::kRadioSelect == 10);
    CHECK(t_beam::kRadioMosi == 11);
    CHECK(t_beam::kRadioClock == 12);
    CHECK(t_beam::kRadioMiso == 13);
    CHECK(t_beam::kRadioReset == 5);
    CHECK(t_beam::kRadioBusy == 4);
    CHECK(t_beam::kRadioDio1 == 1);
    CHECK(t_beam::kGnssRx == 9);
    CHECK(t_beam::kGnssTx == 8);
    CHECK(t_beam::kGnssPps == 6);
    CHECK(t_beam::kGnssWake == 7);
    CHECK(t_beam::kPowerSda == 42);
    CHECK(t_beam::kPowerScl == 41);
    CHECK(t_beam::kPowerIrq == 40);
    CHECK(t_beam::kSensorSda == 17);
    CHECK(t_beam::kSensorScl == 18);
    CHECK(t_beam::kButton == 0);
}
