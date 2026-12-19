#include <cstdint>
#include <map>
#include <vector>

#include "core/flight/log_record.h"
#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/log_event_read.h"

using namespace skyblip;

namespace {

std::vector<flight::LogRecord> logged(BravoRig& rig) {
    return flight::flight_records(rig.platform.log_flash());
}

}

static_assert(bravo::kSolutionRate == ports::SolutionRate::Second,
              "Bravo transmits nothing, so it asks one solution a second");

TEST_CASE("bravo: one solution a second reaches own-ship, the EFB and the flight log") {
    BravoRig rig;
    rig.gnss_on_air = true;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link();
    std::map<uint32_t, int> own_seconds;
    uint32_t last_utc_s = 0;
    for (uint32_t elapsed = 0; elapsed < 180000; elapsed += runtime::kServicePassCeilingMs) {
        rig.run_for(runtime::kServicePassCeilingMs);
        const model::Ownship& second = rig.state().own_second;
        if (!second.utc_valid || second.utc_s == last_utc_s) continue;
        last_utc_s = second.utc_s;
        own_seconds[second.utc_s]++;
    }

    REQUIRE(own_seconds.size() >= 150);
    CHECK(own_seconds.rbegin()->first - own_seconds.begin()->first + 1 == own_seconds.size());
    CHECK(rig.platform.gnss().solution_period_ms == 1000);
    CHECK(rig.count_of("$GPRMC") == static_cast<int>(own_seconds.size()));
    CHECK(rig.count_of("$GPGGA") == static_cast<int>(own_seconds.size()));
    const std::vector<flight::LogRecord> records = logged(rig);
    REQUIRE(records.size() == own_seconds.size());
    for (size_t at = 1; at < records.size(); at++) {
        CAPTURE(at);
        CHECK(records[at].utc_s == records[at - 1].utc_s + 1);
    }
}
