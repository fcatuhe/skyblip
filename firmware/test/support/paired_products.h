#ifndef SKYBLIP_TEST_SUPPORT_PAIRED_PRODUCTS_H
#define SKYBLIP_TEST_SUPPORT_PAIRED_PRODUCTS_H

#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/page.h"
#include "test/support/bravo_rig.h"
#include "test/support/paired_link.h"
#include "test/support/product_rig.h"

namespace skyblip {

struct PairedProducts {
    Rig go;
    BravoRig bravo{};
    PairedLink air{bravo.platform.link(), go.platform.central()};
    uint32_t& now_ms{go.now_ms};
    std::vector<std::string> go_wrote{};

    struct Stored {
        std::string go;
        std::string bravo;
    };

    explicit PairedProducts(ports::Capabilities go_fitted = platform::host::Platform::kFullyFitted)
        : go(go_fitted) {
        start();
    }

    explicit PairedProducts(const Stored& stored)
        : bravo([&stored](platform::host::MeshtrackerX1& platform) {
              keep(platform.key_value(), stored.bravo);
          }) {
        keep(go.platform.key_value(), stored.go);
        start();
    }

    Stored stored() {
        Stored both{stored_in(go.platform.key_value()), stored_in(bravo.platform.key_value())};
        REQUIRE_FALSE(both.go.empty());
        REQUIRE_FALSE(both.bravo.empty());
        return both;
    }

    static std::string stored_in(platform::host::KeyValueStore& store) {
        uint8_t blob[common::ConfigLinkService::kBlobBytes] = {};
        size_t bytes = 0;
        if (store.read("settings", blob, sizeof(blob), bytes) != Status::Ok) return {};
        return std::string(reinterpret_cast<const char*>(blob), bytes);
    }

    static void keep(platform::host::KeyValueStore& store, const std::string& blob) {
        REQUIRE(store.write("settings", reinterpret_cast<const uint8_t*>(blob.data()),
                            blob.size()) == Status::Ok);
    }

    go::BravoService& service() { return go.product.bravo(); }
    bravo::PeerService& peer() { return bravo.product.peer(); }

    void run_for(uint32_t span_ms) { go.run_for(span_ms); }

    void open_page() {
        go.show(go::Page::Bravo);
        run_for(300);
    }

    void ask() {
        open_page();
        REQUIRE(service().found_count() == 1);
        go.press();
        go.press();
        run_for(2000);
    }

    void press_bravo() {
        bravo.platform.set_button_down(true);
        run_for(150);
        bravo.platform.set_button_down(false);
        run_for(150);
    }

    void pair() {
        ask();
        press_bravo();
        run_for(2000);
    }

    void pair_and_store() {
        ask();
        press_bravo();
        run_for(5000);
    }

    bool go_pinned() { return go::paired(go.settings()); }

   private:
    void start() {
        go.now_ms = 100;
        REQUIRE(go.setup() == Status::Ok);
        REQUIRE(bravo.setup() == Status::Ok);
        go.world = [this](uint32_t at_ms) {
            for (const std::string& frame : go.platform.central().writes) go_wrote.push_back(frame);
            bravo.now_ms = at_ms;
            bravo.step();
            air.pump();
        };
    }
};

}

#endif
