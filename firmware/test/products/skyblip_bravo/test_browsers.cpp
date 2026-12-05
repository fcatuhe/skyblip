#include <string>

#include "core/comms/link_registry.h"
#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

const crypto::Ed25519::Seed kBrowserSeed{0x42, 13};
const identity::Nonce kNonce{5, 6, 7, 8};

std::string id_text() {
    const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(kBrowserSeed);
    return hex_text(ConstByteSpan(key.data(), link::browser_bytes::kId));
}

std::string say(BravoRig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

}

TEST_CASE(
    "bravo: a browser one press trusted lists itself, sets with no press, and forgets itself" *
    doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.random().queue(kNonce);
    say(rig, "{\"command\":\"browser_challenge\"}");
    CHECK(say(rig, trust_browser(kBrowserSeed, kNonce, "Chrome on Android")).find("untrusted") !=
          std::string::npos);
    say(rig, "{\"command\":\"set\",\"alarm\":\"soft\"}");
    common::ConfigService& config = rig.product.config_link().config();
    REQUIRE(config.pending() == common::Pending::Set);
    config.confirm();
    rig.run_for(200);
    REQUIRE(config.trusted_browsers().count() == 1);

    CHECK(say(rig, "{\"command\":\"browsers\",\"index\":0}") ==
          "{\"command\":\"browser\",\"index\":0,\"count\":1,\"id\":\"" + id_text() +
              "\",\"label\":\"Chrome on Android\"}");
    say(rig, "{\"command\":\"set\",\"alarm\":\"loud\"}");
    CHECK(config.pending() == common::Pending::None);

    CHECK(say(rig, "{\"command\":\"forget_browser\",\"id\":\"" + id_text() + "\"}")
              .find("forgotten") != std::string::npos);
    CHECK(config.trusted_browsers().count() == 0);
}
