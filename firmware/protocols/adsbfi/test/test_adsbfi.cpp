#include <cstring>
#include <memory>
#include <string>

#include "doctest/doctest.h"
#include "protocols/adsbfi/frame.h"
#include "protocols/adsbfi/version.h"

using namespace skyblip;
using namespace skyblip::adsbfi;
using wire::Status;

namespace {

constexpr int kCapacity = 4;

struct Answer {
    Status status{Status::Invalid};
    uint32_t now_utc_s{0};
    int32_t now_ms{0};
    int count{0};
    Record records[kCapacity];
};

Answer read(const std::string& json, int capacity = kCapacity) {
    const std::unique_ptr<char[]> exact(new char[json.size()]);
    std::memcpy(exact.get(), json.data(), json.size());
    Answer answer;
    answer.status = parse_response(exact.get(), json.size(), answer.now_utc_s, answer.now_ms,
                                   answer.records, capacity, answer.count);
    return answer;
}

const std::string kAirborne =
    R"({"hex":"4ca123","type":"adsb_icao","flight":"RYR123  ","r":"EI-DWL","t":"B738",)"
    R"("alt_baro":12000,"alt_geom":12350,"gs":245.4,"track":182.3,"baro_rate":-448,)"
    R"("geom_rate":-512,"squawk":"1000","category":"A3","lat":44.8283,"lon":-0.7155,"nic":8,)"
    R"("mlat":[],"tisb":[],"messages":4242,"seen":0.1,"rssi":-12.3,"seen_pos":0.4})";

std::string answer_of(const std::string& aircraft) {
    return R"({"ac":[)" + aircraft +
           R"(],"msg":"No error","now":1700000000500,"total":1,"ctime":1700000000500,"ptime":0})";
}

Record only(const std::string& aircraft) {
    const Answer answer = read(answer_of(aircraft));
    CAPTURE(aircraft);
    REQUIRE(answer.status == Status::Ok);
    REQUIRE(answer.count == 1);
    return answer.records[0];
}

}

TEST_CASE("adsbfi frame: an airborne aircraft gives every field it carries" *
          doctest::test_suite("main")) {
    const Answer answer = read(answer_of(kAirborne));
    REQUIRE(answer.status == Status::Ok);
    CHECK(answer.now_utc_s == 1700000000);
    CHECK(answer.now_ms == 500);
    REQUIRE(answer.count == 1);
    const Record& record = answer.records[0];
    CHECK(record.address == 0x4CA123);
    CHECK_FALSE(record.non_icao);
    CHECK_FALSE(record.on_ground);
    CHECK(record.position_valid);
    CHECK(record.latitude_1e7 == 448283000);
    CHECK(record.longitude_1e7 == -7155000);
    CHECK(record.seen_pos_valid);
    CHECK(record.seen_pos_ds == 4);
    CHECK(record.alt_baro_valid);
    CHECK(record.alt_baro_ft == 12000);
    CHECK(record.alt_geom_valid);
    CHECK(record.alt_geom_ft == 12350);
    CHECK(record.speed_dkt == 2454);
    CHECK(record.track_ddeg == 1823);
    CHECK(record.climb_valid);
    CHECK(record.climb_geometric);
    CHECK(record.climb_fpm == -512);
}

TEST_CASE("adsbfi frame: an altitude of ground is an aircraft on the ground, not an altitude") {
    const Record record =
        only(R"({"hex":"39de4a","alt_baro":"ground","gs":3.2,"lat":44.83,"lon":-0.71,)"
             R"("seen_pos":1.25})");
    CHECK(record.on_ground);
    CHECK_FALSE(record.alt_baro_valid);
    CHECK_FALSE(record.alt_geom_valid);
    CHECK(record.speed_dkt == 32);
    CHECK_FALSE(only(R"({"hex":"39de4a","alt_baro":"unknown"})").on_ground);
}

TEST_CASE("adsbfi frame: a tilde marks an address that is not ICAO's" *
          doctest::test_suite("main")) {
    const Record record = only(R"({"hex":"~2AB34f","lat":44.83,"lon":-0.71,"seen_pos":0})");
    CHECK(record.non_icao);
    CHECK(record.address == 0x2AB34F);
}

TEST_CASE("adsbfi frame: a missing, null or mistyped field is not claimed") {
    for (const char* aircraft :
         {R"({"hex":"4ca123"})",
          R"({"hex":"4ca123","lat":null,"lon":null,"seen_pos":null,"alt_baro":null,)"
          R"("alt_geom":null,"gs":null,"track":null,"geom_rate":null,"category":null})",
          R"({"hex":"4ca123","lat":"44.8","lon":[1,2],"seen_pos":{},"alt_baro":true,)"
          R"("alt_geom":"x","gs":{"a":[1]},"track":false,"baro_rate":"up","category":3})"}) {
        const Record record = only(aircraft);
        CAPTURE(aircraft);
        CHECK(record.address == 0x4CA123);
        CHECK_FALSE(record.position_valid);
        CHECK_FALSE(record.seen_pos_valid);
        CHECK_FALSE(record.alt_baro_valid);
        CHECK_FALSE(record.alt_geom_valid);
        CHECK_FALSE(record.speed_valid);
        CHECK_FALSE(record.track_valid);
        CHECK_FALSE(record.climb_valid);
        CHECK(int(record.emitter_type_code) == 0);
    }
    CHECK_FALSE(only(R"({"hex":"4ca123","lat":44.8})").position_valid);
}

TEST_CASE("adsbfi frame: the barometric rate stands in for a missing geometric one") {
    const Record record = only(R"({"hex":"4ca123","baro_rate":-448})");
    CHECK(record.climb_valid);
    CHECK_FALSE(record.climb_geometric);
    CHECK(record.climb_fpm == -448);
    CHECK(only(R"({"hex":"4ca123","geom_rate":64,"baro_rate":-448})").climb_fpm == 64);
    CHECK(only(R"({"hex":"4ca123","baro_rate":-448,"geom_rate":0})").climb_fpm == 0);
}

TEST_CASE("adsbfi frame: categories A1 to A7 and B1 to B6 name the DO-260B set and code") {
    for (int code = 1; code <= 7; code++) {
        const std::string digit = std::to_string(code);
        const Record a = only(R"({"hex":"4ca123","category":"A)" + digit + R"("})");
        CHECK(int(a.emitter_type_code) == 4);
        CHECK(int(a.emitter_category) == code);
        const Record b = only(R"({"hex":"4ca123","category":"B)" + digit + R"("})");
        CHECK(int(b.emitter_type_code) == 3);
        CHECK(int(b.emitter_category) == code);
    }
    for (const char* category : {"", "A", "A8", "E1", "A11"}) {
        CAPTURE(category);
        CHECK(int(only(R"({"hex":"4ca123","category":")" + std::string(category) + R"("})")
                      .emitter_type_code) == 0);
    }
}

TEST_CASE("adsbfi frame: a number out of its range is not claimed") {
    const Record record =
        only(R"({"hex":"4ca123","lat":90.1,"lon":-0.7,"seen_pos":-1,"alt_baro":1e30,)"
             R"("alt_geom":99999999999999999999999,"gs":-1,"track":360.1,"geom_rate":-1e9})");
    CHECK_FALSE(record.position_valid);
    CHECK_FALSE(record.seen_pos_valid);
    CHECK_FALSE(record.alt_baro_valid);
    CHECK_FALSE(record.alt_geom_valid);
    CHECK_FALSE(record.speed_valid);
    CHECK_FALSE(record.track_valid);
    CHECK_FALSE(record.climb_valid);
}

TEST_CASE("adsbfi frame: a number is read whatever way JSON writes it") {
    const Record record =
        only(R"({"hex":"4ca123","lat":-5e-05,"lon":1.7999999999999999999999e+2,"gs":2.454E2,)"
             R"("track":360,"alt_baro":-0,"alt_geom":-1012.5,"seen_pos":0.04999e1})");
    CHECK(record.latitude_1e7 == -500);
    CHECK(record.longitude_1e7 == 1800000000);
    CHECK(record.speed_dkt == 2454);
    CHECK(record.track_valid);
    CHECK(record.track_ddeg == 0);
    CHECK(record.alt_baro_valid);
    CHECK(record.alt_baro_ft == 0);
    CHECK(record.alt_geom_ft == -1013);
    CHECK(record.seen_pos_ds == 5);
}

TEST_CASE("adsbfi frame: fields of a nested object are not the aircraft's own") {
    const Record record =
        only(R"({"hex":"4ca123","lastPosition":{"lat":1.5,"lon":2.5,"seen_pos":90.1,)"
             R"("deep":[[{"hex":"000001"}],"]}\""]},"gs":10})");
    CHECK(record.address == 0x4CA123);
    CHECK_FALSE(record.position_valid);
    CHECK(record.speed_dkt == 100);
}

TEST_CASE("adsbfi frame: an aircraft without a usable address is left out") {
    const Answer answer = read(answer_of(
        R"({"lat":1,"lon":2},{},{"hex":"4ca12"},{"hex":"4ca12g"},{"hex":"~"},{"hex":7},null,)" +
        kAirborne));
    CHECK(answer.status == Status::Ok);
    REQUIRE(answer.count == 1);
    CHECK(answer.records[0].address == 0x4CA123);
}

TEST_CASE("adsbfi frame: an empty sky and a time that comes last are both answers") {
    const Answer empty = read(answer_of(""));
    CHECK(empty.status == Status::Ok);
    CHECK(empty.count == 0);
    const Answer late = read(" { \"ac\" : [ " + kAirborne + " ] , \"now\" : 1700000001000 } \n");
    CHECK(late.status == Status::Ok);
    CHECK(late.count == 1);
    CHECK(late.now_utc_s == 1700000001);
    CHECK(late.now_ms == 0);
}

TEST_CASE("adsbfi frame: more aircraft than there is room for fill it and say so") {
    const std::string three = kAirborne + "," + kAirborne + "," + kAirborne;
    const Answer answer = read(answer_of(three), 2);
    CHECK(answer.status == Status::Full);
    CHECK(answer.count == 2);
    CHECK(answer.now_utc_s == 1700000000);
    CHECK(read(answer_of(three), 3).status == Status::Ok);
}

TEST_CASE("adsbfi frame: an answer cut anywhere is refused whole" * doctest::test_suite("main")) {
    const std::string json = answer_of(kAirborne + "," + kAirborne);
    for (size_t length = 0; length < json.size(); length++) {
        CAPTURE(length);
        const Answer answer = read(json.substr(0, length));
        CHECK(answer.status == Status::Invalid);
        CHECK(answer.count == 0);
        CHECK(answer.now_utc_s == 0);
    }
}

TEST_CASE("adsbfi frame: what is not the answer's JSON is refused") {
    const std::string nested_beyond_reach = std::string(40, '[') + std::string(40, ']');
    for (const std::string& json :
         {std::string("<html>502 Bad Gateway</html>"), std::string("[]"), std::string("{}"),
          std::string(R"({"ac":[]})"), std::string(R"({"now":1700000000000})"),
          std::string(R"({"now":1700000000.5,"aircraft":[]})"),
          std::string(R"({"now":"soon","ac":[]})"), std::string(R"({"now":-1,"ac":[]})"),
          std::string(R"({"now":1700000000000,"ac":[}})"),
          std::string(R"({"now":1700000000000,"ac":[],"x":[1})"),
          std::string(R"({"now":1700000000000,"ac":[],"x":tru})"),
          std::string(R"({"now":1700000000000,"ac":[]} x)"),
          std::string(R"({"now":1700000000000.,"ac":[]})"),
          std::string(R"({"now":1700000000000,"ac":null})"),
          R"({"now":1700000000000,"ac":[],"x":)" + nested_beyond_reach + "}"}) {
        CAPTURE(json);
        CHECK(read(json).status == Status::Invalid);
    }
    uint32_t utc_s = 0;
    int32_t ms = 0;
    int count = 0;
    CHECK(parse_response(nullptr, 4, utc_s, ms, nullptr, 0, count) == Status::Invalid);
}

TEST_CASE("adsbfi: reads flight callsign, trims spaces, and falls back to registration r" *
          doctest::test_suite("main")) {
    const std::string json = R"({"ac":[)"
                             R"({"hex":"4ca123","flight":" ryr123  ","r":"EI-DWL"},)"
                             R"({"hex":"4b0e3a","flight":"   ","r":"HB-1234"},)"
                             R"({"hex":"3c6586","flight":"BAD/CHAR","r":"D-EABC"},)"
                             R"({"hex":"3dd123","r":"TOOLONG99"}],"now":1700000000000})";
    const Answer parsed = read(json);
    REQUIRE(parsed.status == Status::Ok);
    REQUIRE(parsed.count == 4);
    CHECK(std::strcmp(parsed.records[0].callsign, "RYR123") == 0);
    CHECK(std::strcmp(parsed.records[1].callsign, "HB-1234") == 0);
    CHECK(std::strcmp(parsed.records[2].callsign, "D-EABC") == 0);
    CHECK(parsed.records[3].callsign[0] == '\0');
}

TEST_CASE("adsbfi version: the stack names what it reads") {
    CHECK(std::strcmp(kVersion, "0.8.6") == 0);
    CHECK(std::strcmp(kSpecification, "adsb.fi v3 OpenData JSON aircraft records") == 0);
}
