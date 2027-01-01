#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/settings/address.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "products/skypost/product.h"
#include "protocols/adsl/packet.h"
#include "protocols/adsl/uplink.h"
#include "protocols/adsl_edge/callsign_uplink.h"
#include "test/support/product_rig.h"
#include "test/support/skypost_rig.h"

using namespace skyblip;

namespace {

constexpr double kMetresPerE7 = 0.0111319;
constexpr double kDegree = 3.14159265358979 / 180.0;

const std::string kCapturedTowPlane =
    "ICA4B0E3A>OGFLR,qAS,Letzi:/165319h4711.75N\\00802.59E^327/149/A=006498 !W48! id0D4B0E3A "
    "-395fpm +0.1rot 9.5dB 0e +0.8kHz gps2x3";

std::string adsbfi_answer(uint32_t utc_s, const std::string& position) {
    const std::string now_ms = std::to_string(uint64_t{utc_s} * 1000 + 500);
    return "{\"ac\":[{\"hex\":\"4ca123\",\"type\":\"adsb_icao\",\"flight\":\"RYR123  \","
           "\"r\":\"EI-DWL\",\"t\":\"B738\",\"alt_baro\":6000,\"alt_geom\":6350,\"gs\":245.4,"
           "\"track\":182.3,\"baro_rate\":0,\"geom_rate\":0,\"squawk\":\"1000\",\"category\":"
           "\"A3\"," +
           position +
           ",\"nic\":8,\"mlat\":[],\"tisb\":[],\"messages\":4242,\"seen\":0.1,\"rssi\":-12.3,"
           "\"seen_pos\":0.4}],\"msg\":\"No error\",\"now\":" +
           now_ms + ",\"total\":1,\"ctime\":" + now_ms + ",\"ptime\":0}";
}

struct Position {
    double latitude_1e7;
    double longitude_1e7;

    Position after(double seconds, double speed_kt, double track_deg) const {
        const double metres = speed_kt * 0.514444 * seconds;
        return {latitude_1e7 + metres * std::cos(track_deg * kDegree) / kMetresPerE7,
                longitude_1e7 + metres * std::sin(track_deg * kDegree) / kMetresPerE7 /
                                    std::cos(latitude_1e7 * 1e-7 * kDegree)};
    }

    double metres_to(const model::AircraftObservation& seen) const {
        const double north = (seen.latitude_1e7 - latitude_1e7) * kMetresPerE7;
        const double east = (seen.longitude_1e7 - longitude_1e7) * kMetresPerE7 *
                            std::cos(latitude_1e7 * 1e-7 * kDegree);
        return std::hypot(north, east);
    }
};

struct Field {
    TBeamRig station;
    Rig go;

    Field() {
        REQUIRE(go.setup() == Status::Ok);
        go.seconds(5, 25000, 900);
    }

    void bring_up() {
        station.utc_shift_s = go.utc_offset_s;
        station.server.not_tracked = signed_not_tracked_list(station.utc_s(), not_tracked);
        station.boot();
        for (int i = 0; i < 3; i++) second();
    }

    void second() {
        REQUIRE(station.utc_s() == kBaseUtcS + go.utc_offset_s);
        station.on_air.clear();
        station.second();
        go.push_timed_fix(25000, 900);
        uint32_t at_ms = go.now_ms;
        for (const AirBurst& burst : station.on_air) {
            const uint32_t keyed_ms = go.now_ms + static_cast<uint32_t>(burst.phase_ms);
            go.run(at_ms, keyed_ms, 10);
            go.platform.clock().set_milliseconds(keyed_ms);
            go.product.run_pass(keyed_ms);
            heard += go.platform.chips().radio.receive_air(
                         burst.chips.data(), static_cast<uint16_t>(burst.chips.size()), false, -92,
                         adsl::kUplinkChipRateBps)
                         ? 1
                         : 0;
            sent++;
            last_burst_phase_ms = burst.phase_ms;
            at_ms = keyed_ms + 10;
        }
        go.run(at_ms, go.now_ms + 950);
        go.now_ms += 1000;
        go.utc_offset_s++;
    }

    const model::AircraftObservation* seen(uint8_t table, uint32_t address) {
        const int index = go.state().traffic.find(table, address);
        return index < 0 ? nullptr : &go.state().traffic.at(index)->observation;
    }

    std::vector<uint32_t> not_tracked{};
    int sent{0};
    int heard{0};
    int last_burst_phase_ms{0};
};

}

TEST_CASE("skypost to go: a glider OGN hears shows on the Go where it is now, not where it was" *
          doctest::test_suite("main")) {
    Field field;
    field.bring_up();
    const Position fixed{485300000, 85000000};
    field.station.ogn.deliver(
        restamped(TBeamRig::kCapturedGlider, {field.station.utc_s() - 3, 485300000, 85000000}));
    field.second();
    REQUIRE(field.sent == 1);
    CHECK(field.heard == 1);

    const model::AircraftObservation* seen = field.seen(adsl::kAddressTableFlarm, 0xDDF99F);
    REQUIRE(seen != nullptr);
    const double carried_s = 3.0 + field.last_burst_phase_ms / 1000.0;
    CHECK(fixed.after(carried_s, 76, 96).metres_to(*seen) < 15);
    CHECK(fixed.metres_to(*seen) > 100);
    CHECK(std::abs(seen->altitude_m - (397 + gnss::kDefaultGeoidSeparationMm / 1000)) <= 2);
    CHECK(seen->source == model::Source::AdslUplink);
}

TEST_CASE("skypost to go: OGN and adsb.fi traffic reach the Go in one packet" *
          doctest::test_suite("main")) {
    Field field;
    field.station.settings.feed_source = skypost::FeedSource::Both;
    field.bring_up();
    while (!field.station.adsbfi.connected()) field.second();
    const uint32_t answered_utc_s = field.station.utc_s() - 1;
    field.station.ogn.deliver(restamped(kCapturedTowPlane, {answered_utc_s, 485200000, 85100000}));
    REQUIRE(
        field.station.adsbfi.deliver(adsbfi_answer(answered_utc_s, "\"lat\":48.55,\"lon\":8.45")));
    field.second();

    CHECK(field.sent == 2);
    CHECK(field.heard == 2);
    const model::AircraftObservation* tow_plane = field.seen(adsl::kAddressTableIcao, 0x4B0E3A);
    REQUIRE(tow_plane != nullptr);
    const model::AircraftObservation* airliner = field.seen(adsl::kAddressTableIcao, 0x4CA123);
    REQUIRE(airliner != nullptr);
    CHECK(std::abs(airliner->altitude_m - 1935) <= 8);
    const char* callsign = field.go.state().callsigns.find(adsl::kAddressTableIcao, 0x4CA123);
    REQUIRE(callsign != nullptr);
    CHECK(std::strcmp(callsign, "RYR123") == 0);
}

TEST_CASE("skypost to go: OGN callsigns fetched from the directory reach the Go over O-band" *
          doctest::test_suite("main")) {
    Field field;
    ports::CallsignEntry tow_name{};
    tow_name.packed_id = (uint32_t{adsl::kAddressTableIcao} << 24) | 0x4B0E3Au;
    std::strcpy(tow_name.callsign, "HB-TOW");
    ports::CallsignEntry glider_name{};
    glider_name.packed_id = (uint32_t{adsl::kAddressTableFlarm} << 24) | 0xDDF99Fu;
    std::strcpy(glider_name.callsign, "F-CGLD");
    field.station.server.callsigns = {tow_name, glider_name};
    field.bring_up();

    for (int i = 0; i < 3; i++) {
        const uint32_t fixed_utc_s = field.station.utc_s() - 1;
        field.station.ogn.deliver(
            restamped(TBeamRig::kCapturedGlider, {fixed_utc_s, 485300000, 85000000}));
        field.station.ogn.deliver(restamped(kCapturedTowPlane, {fixed_utc_s, 485200000, 85100000}));
        field.second();
    }

    CHECK(field.station.server.callsign_fetches >= 1);
    const char* tow_callsign = field.go.state().callsigns.find(adsl::kAddressTableIcao, 0x4B0E3A);
    REQUIRE(tow_callsign != nullptr);
    CHECK(std::strcmp(tow_callsign, "HB-TOW") == 0);
    const char* glider_callsign =
        field.go.state().callsigns.find(adsl::kAddressTableFlarm, 0xDDF99F);
    REQUIRE(glider_callsign != nullptr);
    CHECK(std::strcmp(glider_callsign, "F-CGLD") == 0);
}

TEST_CASE("skypost to go: an aircraft on the not-tracked list never reaches the Go" *
          doctest::test_suite("main")) {
    Field field;
    field.not_tracked = {(uint32_t{adsl::kAddressTableIcao} << 24) | 0x4B0E3A};
    field.bring_up();
    for (int i = 0; i < 5; i++) {
        const uint32_t fixed_utc_s = field.station.utc_s() - 1;
        field.station.ogn.deliver(
            restamped(TBeamRig::kCapturedGlider, {fixed_utc_s, 485300000, 85000000}));
        field.station.ogn.deliver(restamped(kCapturedTowPlane, {fixed_utc_s, 485200000, 85100000}));
        field.second();
    }
    CHECK(field.sent >= 2);
    CHECK(field.heard == field.sent);
    CHECK(field.seen(adsl::kAddressTableFlarm, 0xDDF99F) != nullptr);
    CHECK(field.seen(adsl::kAddressTableIcao, 0x4B0E3A) == nullptr);
}

TEST_CASE("skypost to go: a Go relayed via OGN under table 58 never sees or alarms on itself" *
          doctest::test_suite("main")) {
    Field field;
    field.bring_up();
    const uint32_t own_address = settings::address_of(platform::host::Identity::kSerial);
    char callsign[16];
    char id[16];
    std::snprintf(callsign, sizeof(callsign), "A%02X%06X",
                  unsigned(settings::kSkyblipAddressMappingTable), unsigned(own_address));
    std::snprintf(id, sizeof(id), "id07%06X", unsigned(own_address));
    const std::string own_line =
        std::string(callsign) +
        ">OGADSL,qAS,EDKA:/083448h4830.00N/00830.00E'096/076/A=003000 !W00! " + id +
        " +000fpm +0.0rot 6.0dB 0e -3.2kHz gps2x3";
    for (int i = 0; i < 4; i++) {
        field.station.ogn.deliver(
            restamped(own_line, {field.station.utc_s() - 2, kFixLatitude1e7, kFixLongitude1e7}));
        field.second();
    }
    CHECK(field.sent >= 1);
    CHECK(field.heard == field.sent);
    CHECK(field.go.state().traffic.count() == 0);
    CHECK(field.go.state().alarm_level == traffic::Level::None);
}

TEST_CASE("skypost to go: relayed callsigns for untracked aircraft never evict tracked names" *
          doctest::test_suite("main")) {
    Rig go;
    REQUIRE(go.setup() == Status::Ok);
    go.seconds(5, 25000, 900);

    const auto refresh_tracked = [&]() {
        const uint32_t now_s = go.state().traffic_now_s(go.now_ms);
        for (int i = 0; i < traffic::TrafficTable::kMaxTargets; i++) {
            model::AircraftObservation tracked{};
            tracked.address = 0x100001u + static_cast<uint32_t>(i);
            tracked.address_mapping_table = adsl::kAddressTableFlarm;
            tracked.aircraft_category = 4;
            tracked.flight_state = 2;
            tracked.latitude_1e7 = go.state().own.latitude_1e7 + (i + 1) * 1000;
            tracked.longitude_1e7 = go.state().own.longitude_1e7;
            tracked.altitude_m = 900;
            tracked.speed_q = 120;
            tracked.track_c9 = 128;
            tracked.position_valid = true;
            tracked.altitude_valid = true;
            tracked.speed_valid = true;
            tracked.source = model::Source::AdslUplink;
            tracked.received.at_s = now_s;
            REQUIRE(go.state().traffic.update(tracked, now_s) >= 0);
        }
    };
    refresh_tracked();
    REQUIRE(go.state().traffic.count() == traffic::TrafficTable::kMaxTargets);

    const adsl_edge::CallsignUplink codec;
    const auto deliver_batch = [&](int first_index, int count) {
        refresh_tracked();
        adsl_edge::CallsignRecord records[adsl_edge::kCallsignUplinkMaxTargets]{};
        for (int i = 0; i < count; i++) {
            const int id = first_index + i;
            records[i].address = 0x100001u + static_cast<uint32_t>(id);
            records[i].address_mapping_table = adsl::kAddressTableFlarm;
            std::snprintf(records[i].callsign, sizeof(records[i].callsign), "D-%04u",
                          static_cast<unsigned>(id + 1) % 10000u);
        }
        uint8_t packet[1 + adsl::kUplinkMaxLength]{};
        REQUIRE(codec.encode(0x000042u, settings::kSkyblipAddressMappingTable, records, count,
                             packet) == wire::Status::Ok);
        uint8_t chips[adsl::kUplinkMaxBurstBytes]{};
        const size_t chip_bytes = adsl::encode_o_band(packet, chips);

        go.push_timed_fix(25000, 900);
        const uint32_t keyed_ms = go.now_ms + 250;
        go.run(go.now_ms, keyed_ms, 10);
        go.platform.clock().set_milliseconds(keyed_ms);
        go.product.run_pass(keyed_ms);
        REQUIRE(go.platform.chips().radio.receive_air(chips, static_cast<uint16_t>(chip_bytes),
                                                      false, -92, adsl::kUplinkChipRateBps));
        go.run(keyed_ms + 10, go.now_ms + 950);
        go.now_ms += 1000;
        go.utc_offset_s++;
    };

    deliver_batch(0, 15);
    for (int s = 0; s < 9; s++) go.second(25000, 900);
    deliver_batch(15, 15);
    for (int s = 0; s < 9; s++) go.second(25000, 900);
    deliver_batch(30, 15);
    for (int s = 0; s < 9; s++) go.second(25000, 900);
    deliver_batch(45, 15);
    for (int s = 0; s < 9; s++) go.second(25000, 900);
    deliver_batch(60, 4);
    for (int s = 0; s < 18; s++) {
        refresh_tracked();
        go.second(25000, 900);
    }

    const char* first = go.state().callsigns.find(adsl::kAddressTableFlarm, 0x100001u);
    REQUIRE(first != nullptr);
    CHECK(std::strcmp(first, "D-0001") == 0);
    const char* last_tracked = go.state().callsigns.find(
        adsl::kAddressTableFlarm, 0x100001u + traffic::TrafficTable::kMaxTargets - 1);
    REQUIRE(last_tracked != nullptr);
    CHECK(std::strcmp(last_tracked, "D-0048") == 0);
    CHECK(go.state().callsigns.find(adsl::kAddressTableFlarm, 0x100001u + 60) == nullptr);
}
