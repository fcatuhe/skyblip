#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/confirm.h"
#include "test/support/glass_text.h"
#include "test/support/product_rig.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

const crypto::Ed25519::Seed kBrowserSeed{0x42, 9};
const identity::Nonce kNonce{4, 3, 2, 1};

void say(Rig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(2000);
}

bool reads_trust(Rig& rig) {
    return reads_in(rig.product.screen().framebuffer(), go::kConfirmTrustsBrowser, 0, 0,
                    go::kGlassWidth, go::kGlassHeight, go::kFrameScale);
}

}

TEST_CASE("product: a prompt from a browser that proved a key says the press trusts it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.random().queue(kNonce);
    say(rig, "{\"command\":\"browser_challenge\"}");
    say(rig, trust_browser(kBrowserSeed, kNonce));
    say(rig, "{\"command\":\"set\",\"units\":\"metric\"}");
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Set);
    CHECK(reads_trust(rig));
}

TEST_CASE("product: a prompt from a browser with no proven key says nothing of trust") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    say(rig, "{\"command\":\"set\",\"units\":\"metric\"}");
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Set);
    CHECK_FALSE(reads_trust(rig));
}
