#include <cstring>

#include "core/comms/peer.h"
#include "core/flight/state.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/radio/signal_check.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::radio;

namespace {

constexpr int32_t kBaseLat1e7 = 480000000;
constexpr int32_t kBaseLon1e7 = 20000000;

model::Ownship own_at(bool airborne) {
    model::Ownship own{};
    own.fix_valid = true;
    own.latitude_1e7 = kBaseLat1e7;
    own.longitude_1e7 = kBaseLon1e7;
    own.altitude_hae_mm = airborne ? 1000000 : 100000;
    own.flight_state = airborne ? static_cast<uint8_t>(flight::FlightState::Airborne)
                                : static_cast<uint8_t>(flight::FlightState::Ground);
    return own;
}

model::AircraftObservation peer_at(uint32_t address, int32_t delta_lat_1e7, int32_t delta_lon_1e7,
                                   int8_t rssi_dbm, bool airborne = true,
                                   model::Source source = model::Source::AdslDirect) {
    model::AircraftObservation obs{};
    obs.address = address;
    obs.address_mapping_table = 5;
    obs.latitude_1e7 = kBaseLat1e7 + delta_lat_1e7;
    obs.longitude_1e7 = kBaseLon1e7 + delta_lon_1e7;
    obs.altitude_m = airborne ? 1000 : 100;
    obs.altitude_valid = true;
    obs.position_valid = true;
    obs.rssi_dbm = rssi_dbm;
    obs.rssi_valid = true;
    obs.source = source;
    obs.flight_state = airborne ? static_cast<uint8_t>(flight::FlightState::Airborne)
                                : static_cast<uint8_t>(flight::FlightState::Ground);
    return obs;
}

}

TEST_CASE("signal check: free-space expectation follows inverse-square law across range" *
          doctest::test_suite("main")) {
    CHECK(expected_rssi_dbm(10, SignalCheck::kMBandReferenceDbm) == -35);
    CHECK(expected_rssi_dbm(100, SignalCheck::kMBandReferenceDbm) == -55);
    CHECK(expected_rssi_dbm(1000, SignalCheck::kMBandReferenceDbm) == -75);
    CHECK(expected_rssi_dbm(3800, SignalCheck::kMBandReferenceDbm) == -87);
    CHECK(expected_rssi_dbm(10000, SignalCheck::kMBandReferenceDbm) == -95);
    CHECK(expected_rssi_dbm(50000, SignalCheck::kMBandReferenceDbm) == -109);
}

TEST_CASE("signal check: compass bearing maps all eight sectors from north and east offsets" *
          doctest::test_suite("main")) {
    CHECK(compass_of(1000, 0) == Compass::N);
    CHECK(compass_of(1000, 1000) == Compass::NE);
    CHECK(compass_of(0, 1000) == Compass::E);
    CHECK(compass_of(-1000, 1000) == Compass::SE);
    CHECK(compass_of(-1000, 0) == Compass::S);
    CHECK(compass_of(-1000, -1000) == Compass::SW);
    CHECK(compass_of(0, -1000) == Compass::W);
    CHECK(compass_of(1000, -1000) == Compass::NW);

    CHECK(std::strcmp(compass_word(Compass::N), "N") == 0);
    CHECK(std::strcmp(compass_word(Compass::NE), "NE") == 0);
    CHECK(std::strcmp(compass_word(Compass::SW), "SW") == 0);
}

TEST_CASE(
    "signal check: three weak airborne emitters flag WEAK, while one strong emitter keeps OK" *
    doctest::test_suite("main")) {
    SignalCheck check;
    const model::Ownship own = own_at(true);

    check.hear(own, peer_at(0x0B1B2C, 90000, 0, -100), 100);
    check.hear(own, peer_at(0x3E4F12, 0, 134000, -102), 101);
    CHECK(check.summary(true).verdict == SignalVerdict::Waiting);
    CHECK(check.summary(true).qualifying_emitters == 2);

    check.hear(own, peer_at(0x9C1120, -90000, 0, -99), 102);
    const SignalSummary weak = check.summary(true);
    CHECK(weak.verdict == SignalVerdict::Weak);
    CHECK(weak.qualifying_emitters == 3);
    CHECK(weak.best_diff_valid);
    CHECK(weak.best_diff_db <= SignalCheck::kWeakMarginFloorDb);

    check.hear(own, peer_at(0x44AA11, 0, -134000, -83), 103);
    const SignalSummary ok = check.summary(true);
    CHECK(ok.verdict == SignalVerdict::Ok);
    CHECK(ok.qualifying_emitters == 4);
    CHECK(ok.best_diff_db > SignalCheck::kWeakMarginFloorDb);
}

TEST_CASE("signal check: ground readings report live margins without raising a weak verdict" *
          doctest::test_suite("main")) {
    SignalCheck check;
    const model::Ownship own = own_at(false);

    check.hear(own, peer_at(0x0B1B2C, 90000, 0, -105, false), 100);
    check.hear(own, peer_at(0x3E4F12, 0, 134000, -108, false), 101);
    check.hear(own, peer_at(0x9C1120, -90000, 0, -104, false), 102);

    const SignalSummary ground = check.summary(false);
    CHECK(ground.verdict == SignalVerdict::Waiting);
    CHECK(ground.best_diff_valid);
    CHECK(ground.best_diff_db <= SignalCheck::kWeakMarginFloorDb);
    CHECK(ground.qualifying_emitters == 3);
}

TEST_CASE("signal check: near-field, extreme-range, uplink and ADS-B do not skew the 868 verdict") {
    SignalCheck check;
    const model::Ownship own = own_at(true);

    check.hear(own, peer_at(0x111111, 50, 0, -95), 100);
    check.hear(own, peer_at(0x222222, 3500000, 0, -110), 101);
    check.hear_uplink(-96, true, 102);
    check.hear(own, peer_at(0x394A01, 180000, 180000, -92, true, model::Source::Adsb), 103);

    const SignalSummary summary = check.summary(true);
    CHECK(summary.verdict == SignalVerdict::Waiting);
    CHECK(summary.qualifying_emitters == 0);
    CHECK(summary.total_emitters == 4);

    SignalEmitter rows[8];
    const int n = check.snapshot(rows, 8);
    REQUIRE(n == 4);
    CHECK(rows[0].source == model::Source::AdslUplink);
    CHECK_FALSE(rows[0].distance_valid);
    CHECK_FALSE(rows[0].diff_valid);
    CHECK(rows[0].rssi_dbm() == -96);
    CHECK(rows[3].source == model::Source::Adsb);
    CHECK(rows[3].distance_valid);
    CHECK_FALSE(rows[3].diff_valid);
    CHECK(rows[3].direction == Compass::NE);
}

TEST_CASE("signal check: ADS-B traffic is capped so it never evicts 868 MHz emitters") {
    SignalCheck check;
    const model::Ownship own = own_at(true);

    check.hear(own, peer_at(0x0B1B2C, 90000, 0, -82), 100);
    for (uint32_t i = 0; i < 20; i++)
        check.hear(own, peer_at(0x500000 + i, 180000, 0, -85, true, model::Source::Adsb), 110 + i);

    SignalEmitter rows[SignalCheck::kMaxEmitters];
    const int n = check.snapshot(rows, SignalCheck::kMaxEmitters);
    CHECK(n == 1 + SignalCheck::kMaxAdsbEmitters);
    CHECK(rows[0].source == model::Source::AdslDirect);
    CHECK(rows[0].address == 0x0B1B2Cu);
}

TEST_CASE("signal check: RSSI damps repeated frames and stale emitters age out") {
    SignalCheck check;
    const model::Ownship own = own_at(true);

    check.hear(own, peer_at(0x0B1B2C, 90000, 0, -80), 100);
    check.hear(own, peer_at(0x0B1B2C, 90000, 0, -96), 101);
    SignalEmitter rows[4];
    REQUIRE(check.snapshot(rows, 4) == 1);
    CHECK(rows[0].rssi_dbm() == -84);

    check.age_out(101 + SignalCheck::kEmitterMaxAgeS);
    CHECK(check.count() == 1);
    check.age_out(101 + SignalCheck::kEmitterMaxAgeS + 1);
    CHECK(check.count() == 0);
}

TEST_CASE("signal check: a no-track emitter hides its address while keeping its signal sample") {
    SignalCheck check;
    const model::Ownship own = own_at(true);
    model::AircraftObservation stealth =
        peer_at(0xABCDEF, 90000, 0, -82, true, model::Source::Alptas);
    stealth.no_track = true;
    check.hear(own, stealth, 100);

    SignalEmitter rows[4];
    REQUIRE(check.snapshot(rows, 4) == 1);
    CHECK_FALSE(rows[0].address_valid);
    CHECK(rows[0].diff_valid);
}

TEST_CASE("signal check: an ADS-B target Bravo relays over the link joins the RF check") {
    model::AircraftObservation sent =
        peer_at(0x394A01, 180000, 180000, -74, true, model::Source::Adsb);
    sent.received = events::Stamp{1785628800, 120, true};
    comms::ObservationFrame header{};
    header.boot_epoch = 7;
    header.sequence = 11;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    const int bytes = comms::write_observation(sent, header, frame, sizeof(frame));
    REQUIRE(bytes > 0);

    const Result<comms::PeerObservation> decoded =
        comms::read_observation(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(decoded.ok());

    SignalCheck check;
    check.hear(own_at(true), decoded.value().observation, 1785628800);
    REQUIRE(check.count() == 1);
    SignalEmitter rows[4];
    REQUIRE(check.snapshot(rows, 4) == 1);
    CHECK(rows[0].source == model::Source::Adsb);
    CHECK(rows[0].address == 0x394A01u);
    CHECK(rows[0].rssi_dbm() == -74);
    CHECK(rows[0].distance_valid);
    CHECK(rows[0].direction == Compass::NE);
    CHECK_FALSE(rows[0].diff_valid);
}
