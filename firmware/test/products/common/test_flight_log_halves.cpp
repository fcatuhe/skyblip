#include <cstdint>
#include <map>
#include <vector>

#include "core/flight/log_record.h"
#include "doctest/doctest.h"
#include "test/support/half_second_feed.h"
#include "test/support/log_event_read.h"
#include "test/support/log_record_write.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

std::vector<flight::LogRecord> logged(Rig& rig) {
    return flight::flight_records(rig.platform.log_flash());
}

}

TEST_CASE(
    "flight log: a record holds its whole second's position, and a second with no .000 none") {
    Rig rig{kBarometerByHand};
    REQUIRE(rig.setup() == Status::Ok);
    uint32_t updates = 0;
    constexpr int32_t kFlyingMmS = 30000;
    std::map<uint32_t, int32_t> whole_latitude_1e7;
    for (uint32_t second = 1; second <= 90; second++) {
        for (uint32_t half = 0; half < 2; half++) {
            if (half == 0 && second % 10 == 7) continue;
            solve(rig, second, half, kFlyingMmS, updates);
            if (half == 0) whole_latitude_1e7[kBaseUtcS + second] = rig.state().own.latitude_1e7;
            const uint32_t landed_ms = second * 1000 + half * kHalfSecondFeedMs + kFeedLatencyMs;
            rig.run(landed_ms + 50, landed_ms + kHalfSecondFeedMs - 50);
        }
    }

    const std::vector<flight::LogRecord> records = logged(rig);
    REQUIRE(records.size() >= 40);
    std::map<uint32_t, int> per_second;
    for (const flight::LogRecord& record : records) per_second[record.utc_s]++;
    for (const auto& second : per_second) {
        CAPTURE(second.first);
        CHECK(second.second == 1);
    }
    for (const flight::LogRecord& record : records) {
        CAPTURE(record.utc_s);
        REQUIRE(whole_latitude_1e7.count(record.utc_s) == 1);
        flight::LogRecord expected{};
        expected.latitude_1e7 = whole_latitude_1e7[record.utc_s];
        uint8_t raw[flight::kLogRecordBytes];
        flight::encode_log_record(expected, record.utc_s, raw);
        flight::LogRecord read_back{};
        REQUIRE(flight::decode_log_record(raw, record.utc_s, read_back) == Status::Ok);
        CHECK(record.latitude_1e7 == read_back.latitude_1e7);
    }
}
