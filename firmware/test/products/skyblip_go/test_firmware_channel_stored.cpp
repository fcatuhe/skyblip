#include <string>

#include "core/dfu/channel.h"
#include "doctest/doctest.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

common::ConfigService& config(Rig& rig) { return rig.product.config_link().config(); }

std::string say(Rig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

void back_to_defaults(Rig& rig) {
    const std::string shipped = say(rig, "{\"command\":\"defaults\"}");
    say(rig, "{\"command\":\"set\"" + shipped.substr(shipped.find(',')));
    REQUIRE(config(rig).pending() == common::Pending::Set);
    config(rig).confirm();
    rig.run_for(10000);
}

}

TEST_CASE("product: a Go with no channel record reports none, and writes none on its own") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(10000);

    CHECK(say(rig, "{\"command\":\"get\"}").find("\"firmware_channel\":\"none\",\"plot\"") !=
          std::string::npos);
    uint8_t blob[dfu::kChannelRecordBytes];
    size_t bytes = 0;
    CHECK(rig.platform.key_value().read("channel", blob, sizeof(blob), bytes) == Status::NotFound);
}

TEST_CASE(
    "product: the channel is kept in its own record, through back to defaults and a restart") {
    Rig before;
    REQUIRE(before.setup() == Status::Ok);
    say(before, "{\"command\":\"set\",\"units\":\"metric\"}");
    config(before).confirm();
    before.run_for(10000);
    CHECK(say(before,
              "{\"command\":\"set\",\"firmware_channel\":\"beta\","
              "\"firmware_channel_at\":1767225600}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    before.run_for(10000);
    back_to_defaults(before);
    CHECK(before.settings().units == go::Units::Nautical);

    uint8_t blob[dfu::kChannelRecordBytes];
    size_t bytes = 0;
    REQUIRE(before.platform.key_value().read("channel", blob, sizeof(blob), bytes) == Status::Ok);
    dfu::ChannelChoice stored;
    REQUIRE(dfu::from_blob(blob, bytes, stored));
    CHECK(stored == dfu::ChannelChoice{dfu::Channel::Beta, 1767225600});

    Rig after;
    after.platform.key_value() = before.platform.key_value();
    REQUIRE(after.setup() == Status::Ok);
    CHECK(say(after, "{\"command\":\"get\"}")
              .find("\"firmware_channel\":\"beta\",\"firmware_channel_at\":1767225600,\"plot\"") !=
          std::string::npos);
}
