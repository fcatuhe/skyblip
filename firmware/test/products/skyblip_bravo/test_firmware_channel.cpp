#include <string>

#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"

using namespace skyblip;

namespace {

std::string say(BravoRig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

}

TEST_CASE("bravo: a channel set alone is taken with no press, and kept through a restart") {
    BravoRig before;
    REQUIRE(before.setup() == Status::Ok);
    CHECK(say(before, "{\"command\":\"get\"}").find("\"firmware_channel\":\"none\"}") !=
          std::string::npos);

    CHECK(say(before,
              "{\"command\":\"set\",\"firmware_channel\":\"release\","
              "\"firmware_channel_at\":1767225600}") ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
    CHECK(before.product.config_link().config().pending() == common::Pending::None);
    before.run_for(10000);

    BravoRig after;
    after.platform.key_value() = before.platform.key_value();
    REQUIRE(after.setup() == Status::Ok);
    CHECK(say(after, "{\"command\":\"get\"}")
              .find("\"firmware_channel\":\"release\",\"firmware_channel_at\":1767225600}") !=
          std::string::npos);
}
