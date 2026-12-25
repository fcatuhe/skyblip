#ifndef SKYBLIP_TEST_SUPPORT_BRAVO_SERVED_H
#define SKYBLIP_TEST_SUPPORT_BRAVO_SERVED_H

#include <cstdint>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/log_transfer.h"
#include "test/support/paired_link.h"
#include "test/support/registry_frames.h"

namespace skyblip {

constexpr uint32_t kServedStepMs = 10;

struct GoPosition {
    int32_t latitude_1e7{kFixLatitude1e7};
    int32_t longitude_1e7{kFixLongitude1e7};
    uint32_t position_age_ms{200};
    uint32_t altitude_hae_age_ms{200};
    bool pressure_altitude_valid{true};
    int32_t pressure_altitude_mm{BravoRig::kOwnAltitudeMm};
    uint32_t pressure_altitude_age_ms{100};
    uint32_t written_s_ago{0};
    bool dated{true};
};

struct Served {
    BravoRig rig{};
    PairedLink go{rig.platform.link()};
    PairedLink* stranger{nullptr};
    std::vector<std::string> frames{};

    explicit Served(bool pinned = true) {
        REQUIRE(rig.setup() == Status::Ok);
        if (pinned) rig.product.settings().peer = bravo::pin_of(PairedLink::kCentralAddress);
        REQUIRE(go.connect());
    }

    void run_for(uint32_t span_ms) {
        for (uint32_t stepped = 0; stepped < span_ms; stepped += kServedStepMs) {
            rig.step();
            go.pump();
            if (stranger != nullptr) stranger->pump();
            rig.now_ms += kServedStepMs;
            for (std::string frame; go.take(frame);) frames.push_back(link_text(frame));
        }
    }

    uint32_t utc_s() const { return kBaseUtcS + rig.utc_offset_s; }

    void push_time_only() {
        gnss::GnssSolution solution{};
        solution.utc_valid = true;
        solution.utc_s = utc_s();
        solution.sentences = ++rig.fix_updates;
        rig.product.bus().gnss.push(solution);
    }

    std::string claim_json(bool paired, const GoPosition* position, uint32_t aircraft_address = 0,
                           uint16_t backlight_permille = 0) const {
        std::string json = "{\"command\":\"peer_claim\",\"boot_epoch\":7";
        if (position != nullptr) {
            if (position->dated)
                json += ",\"at_s\":" + std::to_string(utc_s() - position->written_s_ago);
            json += ",\"latitude_1e7\":" + std::to_string(position->latitude_1e7) +
                    ",\"longitude_1e7\":" + std::to_string(position->longitude_1e7) +
                    ",\"position_age_ms\":" + std::to_string(position->position_age_ms) +
                    ",\"altitude_hae_mm\":" + std::to_string(BravoRig::kOwnAltitudeMm) +
                    ",\"altitude_hae_age_ms\":" + std::to_string(position->altitude_hae_age_ms);
            if (position->pressure_altitude_valid)
                json +=
                    ",\"pressure_altitude_mm\":" + std::to_string(position->pressure_altitude_mm) +
                    ",\"pressure_altitude_age_ms\":" +
                    std::to_string(position->pressure_altitude_age_ms);
        }
        if (aircraft_address != 0)
            json += ",\"aircraft_address\":" + std::to_string(aircraft_address);
        if (backlight_permille != 0)
            json += ",\"backlight_permille\":" + std::to_string(backlight_permille);
        json +=
            ",\"alarm\":\"loud\",\"announcing\":\"none\",\"announcement\":0,\"undismissed\":"
            "\"none\",";
        json += std::string("\"paired\":") + (paired ? "true" : "false") + "}";
        return complete_registry_frame(json);
    }

    void claim(const GoPosition* position, uint32_t aircraft_address = 0) {
        REQUIRE(go.write(claim_json(true, position, aircraft_address)) == Status::Ok);
    }

    void second(bool bravo_fix, const GoPosition* go_position) {
        if (bravo_fix)
            rig.push_fix();
        else
            push_time_only();
        claim(go_position);
        run_for(1000);
        rig.utc_offset_s++;
    }

    void seconds(uint32_t count, bool bravo_fix, const GoPosition* go_position) {
        for (uint32_t i = 0; i < count; i++) second(bravo_fix, go_position);
    }

    std::vector<std::string> sent(const char* command) const {
        std::vector<std::string> out;
        for (const std::string& frame : frames)
            if (field(frame, "command") == command) out.push_back(frame);
        return out;
    }

    std::vector<std::string> observations_of(uint32_t address) const {
        std::vector<std::string> out;
        for (const std::string& frame : sent("observation"))
            if (field(frame, "address") == std::to_string(address)) out.push_back(frame);
        return out;
    }

    std::string last_health() const {
        const std::vector<std::string> health = sent("health");
        return health.empty() ? std::string() : health.back();
    }
};

}

#endif
