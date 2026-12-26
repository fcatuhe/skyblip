#include <array>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "hardware/platform/host/station_network.h"

using namespace skyblip;

namespace {

struct Polled {
    Status status;
    std::string line;
};

Polled poll(ports::FeedTransport& feed) {
    char line[16];
    size_t bytes = 0;
    const Status status = feed.poll_line(line, sizeof(line), bytes);
    return {status, std::string(line, bytes)};
}

}

TEST_CASE("wifi link: the station joins, loses and rejoins the network it was given") {
    platform::host::WifiLink wifi;
    wifi.accepted_passphrase = "gliders1";
    wifi.tick(0);
    CHECK(wifi.state().status == ports::WifiStatus::Disconnected);

    REQUIRE(wifi.configure("clubhouse", "gliders1") == Status::Ok);
    wifi.tick(100);
    CHECK(wifi.state().status == ports::WifiStatus::Connecting);
    wifi.tick(200);
    CHECK(wifi.state().status == ports::WifiStatus::Connected);
    CHECK(wifi.state().ip_v4 != 0);
    CHECK(std::string(wifi.state().ssid) == "clubhouse");

    wifi.in_range = false;
    wifi.tick(300);
    CHECK(wifi.state().status == ports::WifiStatus::Disconnected);
    CHECK(wifi.state().ip_v4 == 0);

    wifi.in_range = true;
    wifi.tick(400);
    wifi.tick(500);
    CHECK(wifi.state().status == ports::WifiStatus::Connected);
}

TEST_CASE("wifi link: a wrong passphrase never connects") {
    platform::host::WifiLink wifi;
    wifi.accepted_passphrase = "gliders1";
    REQUIRE(wifi.configure("clubhouse", "gliders2") == Status::Ok);
    for (uint32_t now_ms = 0; now_ms < 10; now_ms++) wifi.tick(now_ms);
    CHECK(wifi.state().status == ports::WifiStatus::Connecting);
}

TEST_CASE("wifi link: a name of 32 bytes fits and a longer one is refused") {
    platform::host::WifiLink wifi;
    const std::string longest(32, 's');
    REQUIRE(wifi.configure(longest.c_str(), "") == Status::Ok);
    CHECK(std::string(wifi.state().ssid) == longest);

    CHECK(wifi.configure((longest + "s").c_str(), "") == Status::Invalid);
    CHECK(wifi.configure("", "") == Status::Invalid);
    CHECK(wifi.configure("clubhouse", std::string(65, 'p').c_str()) == Status::Invalid);
}

TEST_CASE("feed transport: lines come up in order, and an empty feed does not block") {
    platform::host::FeedTransport feed;
    CHECK(poll(feed).status == Status::Down);

    REQUIRE(feed.connect("feed.test", 14580, "r/47/2/50") == Status::Ok);
    CHECK_FALSE(feed.connected());
    CHECK(poll(feed).status == Status::WouldBlock);

    feed.accept();
    CHECK(feed.connected());
    REQUIRE(feed.deliver("first"));
    REQUIRE(feed.deliver("second"));
    CHECK(poll(feed).line == "first");
    CHECK(poll(feed).line == "second");
    CHECK(poll(feed).status == Status::WouldBlock);
    CHECK(feed.send_keepalive() == Status::Ok);
}

TEST_CASE("feed transport: a line longer than the buffer is dropped whole and named") {
    platform::host::FeedTransport feed;
    REQUIRE(feed.connect("feed.test", 14580, "") == Status::Ok);
    feed.accept();
    feed.deliver(std::string(17, 'x'));
    feed.deliver("next");

    const Polled dropped = poll(feed);
    CHECK(dropped.status == Status::Full);
    CHECK(dropped.line.empty());
    CHECK(feed.last_error() == ports::FeedError::LineTooLong);
    CHECK(poll(feed).line == "next");
}

TEST_CASE("feed transport: a server that hangs up leaves its last lines, then reads as down") {
    platform::host::FeedTransport feed;
    REQUIRE(feed.connect("feed.test", 14580, "") == Status::Ok);
    feed.accept();
    feed.deliver("last");
    feed.drop(ports::FeedError::ClosedByServer);

    CHECK_FALSE(feed.connected());
    CHECK(feed.send_keepalive() == Status::Down);
    CHECK(poll(feed).line == "last");
    CHECK(poll(feed).status == Status::Down);
    CHECK(feed.last_error() == ports::FeedError::ClosedByServer);
}

TEST_CASE("feed transport: a refused connection says why") {
    platform::host::FeedTransport feed;
    feed.refuse_with = ports::FeedError::NameNotResolved;
    CHECK(feed.connect("feed.test", 14580, "") == Status::Down);
    CHECK(feed.last_error() == ports::FeedError::NameNotResolved);

    feed.refuse_with = ports::FeedError::None;
    CHECK(feed.connect("feed.test", 14580, "") == Status::Ok);
    CHECK(feed.last_error() == ports::FeedError::None);
}

TEST_CASE("ota transport: an image comes down in chunks until an empty one ends it") {
    platform::host::OtaTransport ota;
    const ports::ImageVersion running{1, 0, 0, 1};
    const ports::ImageVersion newer{1, 1, 0, 2};
    ports::UpdateManifest manifest{};
    CHECK(ota.check_update(running, manifest) == Status::NotFound);

    const std::vector<uint8_t> image{1, 2, 3, 4, 5, 6, 7};
    ota.offer(newer, image);
    ota.polls_to_block = 1;
    CHECK(ota.check_update(running, manifest) == Status::WouldBlock);
    REQUIRE(ota.check_update(running, manifest) == Status::Ok);
    CHECK(manifest.version == newer);
    CHECK(manifest.image_bytes == image.size());
    CHECK(ota.check_update(newer, manifest) == Status::NotFound);

    std::vector<uint8_t> received;
    std::array<uint8_t, 3> chunk{};
    size_t bytes = 0;
    do {
        REQUIRE(ota.download_chunk(manifest, static_cast<uint32_t>(received.size()), chunk,
                                   bytes) == Status::Ok);
        received.insert(received.end(), chunk.begin(), chunk.begin() + bytes);
    } while (bytes != 0);
    CHECK(received == image);
    CHECK(ota.download_chunk(manifest, 8, chunk, bytes) == Status::OutOfRange);
}

TEST_CASE("ota transport: the not-tracked list is read the same way, and an outage is not empty") {
    platform::host::OtaTransport ota;
    ota.not_tracked = {0xDD, 0x12, 0x34};
    std::array<uint8_t, 8> list{};
    size_t bytes = 0;

    REQUIRE(ota.fetch_not_tracked(0, list, bytes) == Status::Ok);
    CHECK(bytes == 3);
    CHECK(int(list[2]) == 0x34);

    ota.reachable = false;
    CHECK(ota.fetch_not_tracked(0, list, bytes) == Status::Down);
    CHECK(bytes == 0);
}

TEST_CASE("ota transport: metar reports are fetched by position and fail cleanly when down") {
    platform::host::OtaTransport ota;
    ports::MetarReport report{};
    CHECK(ota.fetch_metar(448283000, -7156000, report) == Status::NotFound);

    ports::MetarReport bordeaux{};
    std::strcpy(bordeaux.icao, "LFBD");
    bordeaux.distance_km = 2;
    bordeaux.observed_utc_s = 1798243200;
    bordeaux.qnh_hpa = 1034;
    ota.metar = bordeaux;
    REQUIRE(ota.fetch_metar(448283000, -7156000, report) == Status::Ok);
    CHECK(std::strcmp(report.icao, "LFBD") == 0);
    CHECK(report.qnh_hpa == 1034);
    CHECK(ota.last_metar_latitude_1e7 == 448283000);
    CHECK(ota.last_metar_longitude_1e7 == -7156000);

    ota.reachable = false;
    CHECK(ota.fetch_metar(448283000, -7156000, report) == Status::Down);
}

TEST_CASE("ota transport: callsigns are looked up by packed ID and fail cleanly when down") {
    platform::host::OtaTransport ota;
    ports::CallsignEntry entry{};
    entry.packed_id = 0x063DD123u;
    std::strcpy(entry.callsign, "F-CABC");
    ota.callsigns = {entry};

    const uint32_t ids[] = {0x063DD123u, 0x05000001u};
    ports::CallsignEntry found[2]{};
    size_t count = 0;
    REQUIRE(ota.fetch_callsigns(ids, 2, found, 2, count) == Status::Ok);
    REQUIRE(count == 1);
    CHECK(found[0].packed_id == 0x063DD123u);
    CHECK(std::strcmp(found[0].callsign, "F-CABC") == 0);

    ota.reachable = false;
    CHECK(ota.fetch_callsigns(ids, 2, found, 2, count) == Status::Down);
    CHECK(count == 0);
}
