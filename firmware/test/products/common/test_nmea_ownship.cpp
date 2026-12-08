#include <string>
#include <vector>

#include "core/events/link.h"
#include "core/events/rf.h"
#include "core/flight/atmosphere.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "core/protocol/air.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/platform/host/clock.h"
#include "hardware/platform/host/link.h"
#include "ports/null.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/nmea_checksum.h"
#include "test/support/nmea_stream.h"
#include "test/support/product_rig.h"

using namespace skyblip;

TEST_CASE("nmea: $PGRMZ carries pressure altitude on the standard datum" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.barometer().chip.set_pressure_mpa(90000000);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 2);
    REQUIRE(rig.state().barometer.active);

    std::string altitude;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$PGRMZ,", 0) == 0) altitude = sentence;
    REQUIRE_FALSE(altitude.empty());
    CHECK(checksum_ok(altitude));
    const std::vector<std::string> values = fields(altitude);
    REQUIRE(values.size() >= 3);
    CHECK(values[2] == "F");
    CHECK(values[3] == "2");

    const uint32_t pressure_pa = rig.state().barometer.pressure_mpa / 1000;
    const int32_t standard_cm = flight::pressure_to_altitude_cm(pressure_pa);
    const int32_t sent_cm = static_cast<int32_t>(std::stoi(values[1])) * 3048 / 100;
    CHECK(standard_cm > 90000);
    CHECK(std::abs(sent_cm - standard_cm) < 40);
}

TEST_CASE("nmea: the cell and the temperature reach a tablet in $LK8EX1, on the $PGRMZ pass") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3800;
    rig.platform.barometer().chip.set_pressure_mpa(90000000);
    rig.platform.barometer().chip.set_temperature_dc(-72);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 2);
    REQUIRE(rig.state().barometer.active);
    REQUIRE(rig.state().power.battery.valid);

    std::string lk8ex1;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$LK8EX1,", 0) == 0) lk8ex1 = sentence;
    REQUIRE_FALSE(lk8ex1.empty());
    CHECK(checksum_ok(lk8ex1));

    const std::vector<std::string> values = fields(lk8ex1);
    REQUIRE(values.size() == 6);
    CHECK(std::stol(values[1]) ==
          static_cast<long>((rig.state().barometer.pressure_mpa + 500) / 1000));
    CHECK(std::abs(std::stol(values[2]) -
                   flight::pressure_to_altitude_cm(rig.state().barometer.pressure_mpa / 1000) /
                       100) <= 1);
    CHECK(std::stol(values[5]) == 1000 + rig.state().power.battery.percent);
    CHECK(std::stol(values[5]) >= 1000);
    CHECK(int(rig.state().power.battery.percent) == 41);
    REQUIRE(rig.state().barometer.temperature_valid);
    CHECK(rig.state().barometer.temperature_dc == -72);
    CHECK(values[4] == "-7");

    rig.platform.link().clear();
    fly(rig, 3);
    CHECK(count_of(rig, "$LK8EX1") >= 3);
    CHECK(count_of(rig, "$LK8EX1") == count_of(rig, "$PGRMZ"));
    CHECK(count_of(rig, "$LK8EX1") == count_of(rig, "$PFLAU"));
}

TEST_CASE("nmea: a unit whose barometer went quiet still tells the tablet about its cell") {
    Rig rig(kBarometerByHand);
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3600;
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 2);
    REQUIRE_FALSE(rig.state().barometer.active);
    REQUIRE(rig.state().power.battery.valid);

    CHECK(count_of(rig, "$PGRMZ") == 0);
    CHECK(count_of(rig, "$LK8EX1") >= 2);

    std::string lk8ex1;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$LK8EX1,", 0) == 0) lk8ex1 = sentence;
    REQUIRE_FALSE(lk8ex1.empty());
    CHECK(checksum_ok(lk8ex1));

    const std::vector<std::string> values = fields(lk8ex1);
    REQUIRE(values.size() == 6);
    CHECK(values[1] == "999999");
    CHECK(values[2] == "99999");
    CHECK(values[4] == "99");
    CHECK(std::stol(values[5]) == 1000 + rig.state().power.battery.percent);
    CHECK(int(rig.state().power.battery.percent) == 21);
}

TEST_CASE("nmea: GPRMC, GPGGA and GPGSA give a panel-mounted tablet the fix it has no GNSS for") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 2);
    REQUIRE(rig.state().own.fix_valid);
    REQUIRE(rig.state().own.utc_valid);

    std::string rmc, gga, gsa, after_gga;
    std::string previous;
    for (const std::string& sentence : sentences(rig)) {
        if (sentence.rfind("$GPRMC,", 0) == 0) rmc = sentence;
        if (sentence.rfind("$GPGGA,", 0) == 0) gga = sentence;
        if (sentence.rfind("$GPGSA,", 0) == 0) gsa = sentence;
        if (previous.rfind("$GPGGA,", 0) == 0) after_gga = sentence;
        previous = sentence;
    }
    REQUIRE_FALSE(rmc.empty());
    REQUIRE_FALSE(gga.empty());
    CHECK(checksum_ok(rmc));
    CHECK(checksum_ok(gga));

    const std::vector<std::string> rf = fields(rmc);
    REQUIRE(rf.size() >= 10);
    CHECK(rf[2] == "A");
    CHECK(rf[1].size() == 6);
    CHECK(rf[9].size() == 6);

    const std::vector<std::string> gga_fields = fields(gga);
    REQUIRE(gga_fields.size() >= 9);
    CHECK(gga_fields[6] == "1");
    CHECK(std::stoi(gga_fields[7]) > 0);

    REQUIRE_FALSE(gsa.empty());
    CHECK(after_gga == gsa);
    CHECK(checksum_ok(gsa));
    CHECK(fields(gsa)[2] == "3");

    rig.platform.link().clear();
    fly(rig, 2);
    CHECK(count_of(rig, "$GPRMC") >= 2);
    CHECK(count_of(rig, "$GPGGA") >= 2);
    CHECK(count_of(rig, "$GPRMC") == count_of(rig, "$PFLAU"));
    CHECK(count_of(rig, "$GPGSA") == count_of(rig, "$GPRMC"));
}
