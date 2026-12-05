#include <string>

#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/install_trust.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

const crypto::Ed25519::Seed kBrowserSeed{0x42, 21};
const identity::Nonce kNonce{2, 7, 1, 8};

std::string say(BravoRig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

}

TEST_CASE(
    "bravo: the browser whose record the .uf2 carried sets with no press from the first boot") {
    BravoRig rig;
    rig.platform.dfu().running_slot = InstalledSlot::slot(
        InstalledSlot::record(crypto::Ed25519::public_key_of(kBrowserSeed), "Firefox"));
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(10000);
    common::ConfigService& config = rig.product.config_link().config();
    REQUIRE(config.trusted_browsers().count() == 1);
    CHECK(rig.platform.dfu().page_erases == 1);

    rig.platform.random().queue(kNonce);
    say(rig, "{\"command\":\"browser_challenge\"}");
    CHECK(say(rig, trust_browser(kBrowserSeed, kNonce)).find("\"trusted\"") != std::string::npos);
    say(rig, "{\"command\":\"set\",\"alarm\":\"soft\"}");
    CHECK(config.pending() == common::Pending::None);
    CHECK(rig.product.settings().alarm == bravo::Alarm::Soft);
}
