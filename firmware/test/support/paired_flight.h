#ifndef SKYBLIP_TEST_SUPPORT_PAIRED_FLIGHT_H
#define SKYBLIP_TEST_SUPPORT_PAIRED_FLIGHT_H

#include <cstdint>

#include "core/bus/state.h"
#include "core/model/aircraft.h"
#include "doctest/doctest.h"
#include "simulator/paired_simulator.h"
#include "test/support/glass_text.h"

namespace skyblip {

struct PairedFlight {
    simulator::PairedSimulator simulator;
    uint32_t now_ms{0};

    PairedFlight() {
        REQUIRE(simulator.setup() == Status::Ok);
        REQUIRE(simulator.load_file("scenarios/paired.json"));
    }

    void run_until(uint32_t until_ms) {
        for (; now_ms <= until_ms; now_ms += simulator::PairedSimulator::kStepMs)
            simulator.step(now_ms);
    }

    const bus::State& go() { return simulator.product().state(); }
    const bus::State& bravo() { return simulator.bravo().state(); }
    int relayed() { return go().traffic.count_of(model::Source::Adsb); }
    const ui::Canvas& glass() { return simulator.product().screen().framebuffer(); }
    bool reads(const char* text, int scale = 1) { return reads_glass(glass(), text, scale); }

    void silence_bravo_gnss() {
        simulator.bravo_platform().gnss().answers = false;
        simulator.bravo_platform().gnss().solution_period_ms = UINT32_MAX;
    }
};

}

#endif
