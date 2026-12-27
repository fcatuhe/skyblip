#include <cstring>

#include "core/uplink/callsign_directory.h"
#include "doctest/doctest.h"

using namespace skyblip;

TEST_CASE("callsign directory: formats packed IDs into the server query path" *
          doctest::test_suite("main")) {
    const uint32_t ids[] = {0x063DD123u, 0x053C6586u};
    char path[uplink::kCallsignsPathBytes];
    const size_t bytes = uplink::format_callsigns_path(path, sizeof(path), ids, 2);
    REQUIRE(bytes > 0);
    CHECK(std::strcmp(path, "/briefing/skypost/callsigns?ids=063DD123,053C6586") == 0);
    CHECK(uplink::format_callsigns_path(path, 16, ids, 2) == 0);
    CHECK(uplink::format_callsigns_path(path, sizeof(path), ids, 0) == 0);
}

TEST_CASE("callsign directory: parses valid server JSON and skips malformed entries" *
          doctest::test_suite("main")) {
    const char json[] =
        R"({"063DD123":"F-CABC","053C6586":"D-EABC","BAD":"X","07AABBCC":"bad/reg"})";
    ports::CallsignEntry entries[4]{};
    size_t count = 0;
    REQUIRE(uplink::parse_callsigns_response(json, sizeof(json) - 1, entries, 4, count) ==
            Status::Ok);
    REQUIRE(count == 2);
    CHECK(entries[0].packed_id == 0x063DD123u);
    CHECK(std::strcmp(entries[0].callsign, "F-CABC") == 0);
    CHECK(entries[1].packed_id == 0x053C6586u);
    CHECK(std::strcmp(entries[1].callsign, "D-EABC") == 0);

    size_t empty_count = 9;
    REQUIRE(uplink::parse_callsigns_response("{}", 2, entries, 4, empty_count) == Status::Ok);
    CHECK(empty_count == 0);
    CHECK(uplink::parse_callsigns_response("not-json", 8, entries, 4, empty_count) ==
          Status::Invalid);
}
