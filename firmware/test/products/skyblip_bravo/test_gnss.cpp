#include "doctest/doctest.h"
#include "products/skyblip_bravo/services/diagnostics.h"
#include "test/support/bravo_rig.h"

using namespace skyblip;

TEST_CASE("bravo: the gnss group names the bands the receiver tracks") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(2000);

    bravo::DiagnosticsCollector<Bravo>().step(rig.product, rig.now_ms);
    const comms::Diagnostics& read = rig.product.config_link().config().diagnostics();
    CHECK(read.gnss_band_valid);
    CHECK(read.gnss_band == ports::GnssBand::L1L5);
}
