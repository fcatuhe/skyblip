#ifndef SKYBLIP_TEST_SUPPORT_TANGO_H
#define SKYBLIP_TEST_SUPPORT_TANGO_H

#include <cstdint>
#include <utility>
#include <vector>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/bravo.h"
#include "test/support/bravo_stub.h"
#include "test/support/paired_link.h"
#include "test/support/product_rig.h"

namespace skyblip {

struct Tango {
    BravoStub bravo;
    Rig go;
    PairedLink air{bravo.link(), go.platform.central()};
    uint32_t& now_ms{go.now_ms};

    explicit Tango(std::vector<BravoStub::Recorded> recording = {}) : bravo(std::move(recording)) {
        start();
    }

    Tango(std::vector<BravoStub::Recorded> recording, BarometerByHand barometer)
        : bravo(std::move(recording)), go(barometer) {
        start();
    }

    go::BravoService& service() { return go.product.bravo(); }

    void run_for(uint32_t span_ms) { go.run_for(span_ms); }

    void open_page() {
        go.show(go::Page::Bravo);
        run_for(300);
    }

    void pair() {
        open_page();
        REQUIRE(service().found_count() == 1);
        go.press();
        REQUIRE(go.product.screen().bravo_page().confirming());
        go.press();
        run_for(2000);
    }

    void pair_and_store() {
        pair();
        run_for(5000);
    }

   private:
    void start() {
        go.now_ms = 100;
        REQUIRE(go.setup() == Status::Ok);
        go.world = [this](uint32_t at_ms) {
            bravo.run_pass(at_ms);
            air.pump();
        };
    }
};

}

#endif
