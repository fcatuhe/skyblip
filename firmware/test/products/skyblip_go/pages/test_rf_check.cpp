#include "core/radio/signal_check.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/bravo_corner.h"
#include "products/skyblip_go/pages/rf_check.h"
#include "products/skyblip_go/pages/status.h"
#include "test/support/glass_text.h"
#include "test/support/menu_rig.h"
#include "test/support/product_rig.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

radio::SignalEmitter emitter_of(model::Source source, uint32_t address, uint32_t distance_m,
                                int8_t rssi_dbm, int16_t diff_db, radio::Compass dir,
                                bool distance_valid = true, bool diff_valid = true) {
    radio::SignalEmitter e{};
    e.source = source;
    e.address = address;
    e.address_valid = source != model::Source::AdslUplink;
    e.distance_m = distance_m;
    e.distance_valid = distance_valid;
    e.direction = dir;
    e.rssi_sixteenths_dbm = static_cast<int32_t>(rssi_dbm) * 16;
    e.diff_db = diff_db;
    e.diff_valid = diff_valid;
    e.airborne = true;
    e.used = true;
    return e;
}

}

TEST_CASE("rf check page: empty state shows waiting prompt and band noise" *
          doctest::test_suite("main")) {
    RfCheckSnapshot snapshot;
    snapshot.fix_valid = false;
    snapshot.airborne = false;
    snapshot.noise_dbm = -114;

    Glass canvas;
    draw_rf_check(canvas, snapshot);
    CHECK(reads_at(canvas, 4, 2, "RF CHECK"));
    CHECK(reads_in(canvas, "WAIT", 150, 0, kGlassWidth, 12));
    CHECK(reads_at(canvas, 4, 13, "NO FIX"));
    CHECK(reads_in(canvas, "BAND -114", 120, 12, kGlassWidth, 22));
    CHECK(reads_in(canvas, "NO EMITTERS HEARD", 0, 44, kGlassWidth, 64));
    CHECK(reads_in(canvas, "GROUND: COMPARE RSSI TO DIST", 0, 172, kGlassWidth, 186));
    CHECK(reads_in(canvas, "AUTO CHECK IN FLIGHT: 3+ AIR", 0, 184, kGlassWidth, 198));
}

TEST_CASE("rf check page: weak airborne signal lists emitters with compass direction and advice" *
          doctest::test_suite("main")) {
    const radio::SignalEmitter rows[] = {
        emitter_of(model::Source::AdslUplink, 0, 0, -96, 0, radio::Compass::N, false, false),
        emitter_of(model::Source::AdslDirect, 0x0B1B2C, 1400, -102, -24, radio::Compass::NE),
        emitter_of(model::Source::Alptas, 0x3E4F12, 3800, -109, -22, radio::Compass::SW),
        emitter_of(model::Source::AdslDirect, 0x9C1120, 900, -97, -23, radio::Compass::W),
        emitter_of(model::Source::Adsb, 0x394A01, 12000, -88, 0, radio::Compass::SE, true, false),
    };

    RfCheckSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.airborne = true;
    snapshot.noise_dbm = -112;
    snapshot.summary.verdict = radio::SignalVerdict::Weak;
    snapshot.summary.best_diff_db = -22;
    snapshot.summary.best_diff_valid = true;
    snapshot.summary.qualifying_emitters = 3;
    snapshot.summary.total_emitters = 5;
    snapshot.row_count = 5;
    snapshot.rows = rows;

    Glass canvas;
    draw_rf_check(canvas, snapshot);
    CHECK(reads_at(canvas, 4, 2, "RF CHECK"));
    CHECK(reads_in(canvas, "WEAK -22dB", 120, 0, kGlassWidth, 12));
    CHECK(reads_at(canvas, 4, 13, "AIR 5 SEEN"));
    CHECK(reads_in(canvas, "PST", 0, 38, 30, 48));
    CHECK(reads_in(canvas, "UPLINK", 24, 38, 70, 48));
    CHECK(reads_in(canvas, "ADL", 0, 48, 30, 58));
    CHECK(reads_in(canvas, "0B1B2C", 24, 48, 70, 58));
    CHECK(reads_in(canvas, "1.4k", 65, 48, 105, 58));
    CHECK(reads_in(canvas, "-102", 100, 48, 135, 58));
    CHECK(reads_in(canvas, "-24dB", 132, 48, 175, 58));
    CHECK(reads_in(canvas, "NE", 174, 48, kGlassWidth, 58));
    CHECK(reads_in(canvas, "FLR", 0, 58, 30, 68));
    CHECK(reads_in(canvas, "SW", 174, 58, kGlassWidth, 68));
    CHECK(reads_in(canvas, "900m", 65, 68, 105, 78));
    CHECK(reads_in(canvas, "ADB", 0, 78, 30, 88));
    CHECK(reads_in(canvas, "12k", 65, 78, 105, 88));
    CHECK(reads_in(canvas, "SE", 174, 78, kGlassWidth, 88));
    CHECK(reads_in(canvas, "WEAK SIGNAL FOR DISTANCE", 0, 172, kGlassWidth, 186));
    CHECK(reads_in(canvas, "CHECK ANTENNA, PLACEMENT, RADIO", 0, 184, kGlassWidth, 198));
}

TEST_CASE("rf check page: healthy airborne check confirms signal matches distance") {
    const radio::SignalEmitter rows[] = {
        emitter_of(model::Source::AdslDirect, 0x0B1B2C, 1400, -86, -8, radio::Compass::N),
    };
    RfCheckSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.airborne = true;
    snapshot.noise_dbm = -114;
    snapshot.summary.verdict = radio::SignalVerdict::Ok;
    snapshot.summary.best_diff_db = -8;
    snapshot.summary.best_diff_valid = true;
    snapshot.summary.qualifying_emitters = 4;
    snapshot.summary.total_emitters = 4;
    snapshot.row_count = 1;
    snapshot.rows = rows;

    Glass canvas;
    draw_rf_check(canvas, snapshot);
    CHECK(reads_in(canvas, "OK -8dB", 130, 0, kGlassWidth, 12));
    CHECK(reads_in(canvas, "SIGNAL MATCHES DISTANCE", 0, 172, kGlassWidth, 186));
    CHECK(reads_in(canvas, "BEST -8dB ACROSS 4 AIRCRAFT", 0, 184, kGlassWidth, 198));
}

TEST_CASE("rf check page: status page shows a compact weak-signal warning below battery") {
    StatusSnapshot snapshot;
    snapshot.battery_valid = true;
    snapshot.battery_mv = 4000;
    snapshot.battery_percent = 80;
    snapshot.rf_weak = true;
    snapshot.rf_diff_db = -24;

    Glass canvas;
    draw_status(canvas, snapshot);
    CHECK(reads_in(canvas, "RF WEAK -24dB CHECK ANT/POS/RX", 0, 182, kGlassWidth, 194));
    for (int y = 194; y < Glass::kHeight; y++)
        for (int x = 0; x < Glass::kWidth; x++) CHECK_FALSE(canvas.get_pixel(x, y));
}

TEST_CASE("rf check page: diagnostics menu opens RF CHECK on the second line after STATUS" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    rig.tap();
    settle(rig);
    REQUIRE(rig.product.screen().page() == Page::Nearby);

    open_menu(rig);
    REQUIRE(rig.product.screen().menu_focus() == MenuRow::Status);
    move(rig);
    CHECK(rig.product.screen().menu_focus() == MenuRow::RfCheck);
    change(rig);
    rig.run_for(4000);

    CHECK(rig.product.screen().page() == Page::RfCheck);
    CHECK(rig.product.screen().mode() == Mode::Page);
    CHECK(reads_in(rig.product.screen().framebuffer(), "RF CHECK", 0, 0, kGlassWidth, 14));
}
