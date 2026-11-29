#include <string>

#include "core/comms/config.h"
#include "core/comms/diagnostics.h"
#include "core/comms/link_registry.h"
#include "doctest/doctest.h"
#include "test/support/diagnostics_report.h"

using namespace skyblip;
using namespace skyblip::comms;

TEST_CASE("diagnostics: the link form is frames the negotiated payload can carry, whole") {
    const Diagnostics diagnostics = widest_device();
    const Frames iphone = frames(diagnostics, kSmallestSupportedPayloadBytes);
    CHECK(iphone.widest <= kSmallestSupportedPayloadBytes);
    CHECK(iphone.count == DiagnosticsReport::kGroupCount);
    const Frames narrow = frames(diagnostics, 64);
    CHECK(narrow.widest <= 64);
    CHECK(narrow.count > DiagnosticsReport::kGroupCount);
    CHECK(has(narrow.last, "\"more\":false"));
    size_t at = 0;
    int finals = 0;
    while ((at = narrow.joined.find("\"more\":false", at)) != std::string::npos) {
        finals++;
        at += 1;
    }
    CHECK(finals == 1);

    const Frames wide = frames(busy_device(), 512);
    CHECK(wide.count == DiagnosticsReport::kGroupCount);
    CHECK(has(wide.joined, "\"group\":\"system\""));
    CHECK(has(wide.joined, "\"group\":\"radio\""));
    CHECK(has(wide.joined, "\"group\":\"traffic\""));
    CHECK(has(wide.joined, "\"group\":\"gnss\""));
    CHECK(has(wide.joined, "\"group\":\"power\""));
}

TEST_CASE("diagnostics: a frame never mixes two subsystems") {
    DiagnosticsReport report(widest_device(), link::Command::Diagnostics);
    uint8_t buffer[DiagnosticsReport::kFrameBytes];
    while (!report.exhausted()) {
        const int written =
            report.next_frame(kSmallestSupportedPayloadBytes, buffer, sizeof(buffer));
        REQUIRE(written > 0);
        const std::string body = text(buffer, written);
        if (has(body, "\"group\":\"gnss\"")) {
            CHECK_FALSE(has(body, "rx_ok"));
            CHECK_FALSE(has(body, "noise_dbm"));
        }
        if (has(body, "\"group\":\"radio\"")) {
            CHECK_FALSE(has(body, "firmware"));
            CHECK_FALSE(has(body, "\"baud\""));
        }
    }
}

TEST_CASE("diagnostics: a link too narrow for one field is refused, not answered short") {
    const Diagnostics diagnostics = widest_device();
    DiagnosticsReport report(diagnostics, link::Command::Diagnostics);
    CHECK(report.fits(kSmallestSupportedPayloadBytes));
    CHECK_FALSE(report.fits(20));

    uint8_t buffer[DiagnosticsReport::kFrameBytes];
    DiagnosticsReport narrow(diagnostics, link::Command::Diagnostics);
    CHECK(narrow.next_frame(12, buffer, sizeof(buffer)) == 0);
    CHECK_FALSE(narrow.exhausted());
}

TEST_CASE("diagnostics: the widest radio frame is 179 bytes, one frame on an iPhone's link") {
    for (link::Command command : {link::Command::Diagnostics, link::Command::Radio}) {
        DiagnosticsReport report(widest_device(), command, DiagnosticsReport::Group::Radio);
        uint8_t buffer[DiagnosticsReport::kFrameBytes];
        CHECK(report.next_frame(kSmallestSupportedPayloadBytes, buffer, sizeof(buffer)) == 179);
        CHECK(report.exhausted());
    }
}

TEST_CASE("diagnostics: one subsystem can be asked for on its own, under its own name") {
    const Diagnostics diagnostics = busy_device();
    DiagnosticsReport report(diagnostics, link::Command::Radio, DiagnosticsReport::Group::Radio);
    uint8_t buffer[DiagnosticsReport::kFrameBytes];
    std::string body;
    while (!report.exhausted()) {
        const int written =
            report.next_frame(kSmallestSupportedPayloadBytes, buffer, sizeof(buffer));
        REQUIRE(written > 0);
        body += text(buffer, written);
    }
    CHECK(has(body, "\"command\":\"radio\""));
    CHECK(has(body, "\"group\":\"radio\""));
    CHECK(has(body, "\"range_refused\":5"));
    CHECK_FALSE(has(body, "uptime_s"));
    CHECK_FALSE(has(body, "firmware"));
}

TEST_CASE("diagnostics: the widest dump keeps every field, and stays under the report's cap") {
    const Frames wide = frames(widest_device(), 512);
    int keys = 0;
    for (size_t at = wide.joined.find("\":"); at != std::string::npos;
         at = wide.joined.find("\":", at + 2))
        keys++;
    const int fields = keys - 4 * wide.count;
    CHECK(has(wide.joined, "\"keeps_power_run_s\""));
    CHECK(fields < DiagnosticsReport::kMaxFields);
}
