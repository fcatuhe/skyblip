#include <string>

#include "core/flight/state.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/nmea_out.h"
#include "doctest/doctest.h"
#include "test/support/nmea_traffic.h"

using namespace skyblip;
using namespace skyblip::protocol;

namespace {

model::Ownship own_in_flight() {
    model::Ownship own = own_at(452146800, 58473100, 1559);
    own.utc_s = 1796724907;
    own.utc_ms = 250;
    own.altitude_msl_mm = 1512000;
    own.speed_valid = true;
    own.speed_mm_s = 43000;
    own.track_valid = true;
    own.track_cdeg = 27200;
    own.satellites = 9;
    own.hdop_e2 = 90;
    own.vdop_e2 = 120;
    own.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    return own;
}

std::string line(const char* buffer, int written) { return std::string(buffer, written); }

}

// The examples on skyblip.eu/navigation-apps/developers are these lines: change both together.
TEST_CASE("nmea: the pass the developers page shows comes out of the formatters") {
    const model::Ownship own = own_in_flight();
    char buffer[128];

    auto adsl = heard(model::Source::AdslDirect, 452246800, 58567100, 2059);
    adsl.address_mapping_table = 58;
    adsl.address = 0x00012A;
    adsl.aircraft_category = 1;
    adsl.speed_q = 164;
    adsl.climb_e8 = 4;

    auto adsb = heard(model::Source::Adsb, 451881800, 58707100, 1409);
    adsb.track_c9 = 256;
    adsb.speed_q = 480;
    adsb.climb_e8 = -40;
    adsb.rssi_valid = true;
    adsb.rssi_dbm = -87;

    CHECK(line(buffer, format_pflau(buffer, sizeof(buffer), own, true, 2, &adsl, 0, 122, 500, true,
                                    1335)) == "$PFLAU,2,1,2,1,0,122,0,500,1335,00012A*3C\r\n");
    CHECK(line(buffer, format_gprmc(buffer, sizeof(buffer), own)) ==
          "$GPRMC,101507.25,A,4512.8808,N,00550.8386,E,83.6,272,081226,,,A*7F\r\n");
    CHECK(line(buffer, format_gpgga(buffer, sizeof(buffer), own)) ==
          "$GPGGA,101507.25,4512.8808,N,00550.8386,E,1,09,0.90,1512,M,47,M,,*62\r\n");
    CHECK(line(buffer, format_gpgsa(buffer, sizeof(buffer), own)) ==
          "$GPGSA,A,3,,,,,,,,,,,,,1.50,0.90,1.20*0C\r\n");
    CHECK(line(buffer, format_pgrmz(buffer, sizeof(buffer), 4856)) == "$PGRMZ,4856,F,2*05\r\n");
    Lk8Ex1 sensors{};
    sensors.pressure_pa = 84560;
    sensors.pressure_valid = true;
    sensors.altitude_m = 1480;
    sensors.altitude_valid = true;
    sensors.vario_cm_s = 120;
    sensors.vario_valid = true;
    sensors.temperature_c = 4;
    sensors.temperature_valid = true;
    sensors.battery_percent = 72;
    sensors.battery_valid = true;
    CHECK(line(buffer, format_lk8ex1(buffer, sizeof(buffer), sensors)) ==
          "$LK8EX1,84560,1480,120,4,1072*0E\r\n");
    CHECK(line(buffer, format_pflaa(buffer, sizeof(buffer), own, adsl, 0, "F-JXYZ")) ==
          "$PFLAA,0,1113,737,500,2,00012A!F-JXYZ,90,,41,0.5,8*46\r\n");
    CHECK(line(buffer, format_pflaa(buffer, sizeof(buffer), own, adsb, 0, "DLH4AB")) ==
          "$PFLAA,0,-2950,1835,-150,1,3C6586!DLH4AB,180,,120,-5.0,9,0,1,-87*53\r\n");
    CHECK(line(buffer,
               format_pflaa_non_directional(buffer, sizeof(buffer), 0x3A0001, 152, nullptr)) ==
          "$PFLAA,0,7408,,152,1,3A0001,,,,,0,0,6,*23\r\n");
}
