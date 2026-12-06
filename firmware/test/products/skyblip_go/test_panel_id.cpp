#include <string>

#include "doctest/doctest.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

std::string update_frame(Rig& rig) {
    rig.raise_link();
    rig.run(0, 200);
    rig.send("{\"command\":\"update\"}");
    rig.run(200, 300);
    return rig.last_on(events::Endpoint::Config);
}

}

TEST_CASE("panel: the phone is told the 21 bytes of a panel the self test can only call unlisted") {
    Rig rig;
    parts::PanelId unlisted{{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA},
                            {0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x01, 0x02, 0x03, 0x04, 0x05},
                            true};
    rig.platform.chips().epd.panel_id = unlisted;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.board().display().panel() == parts::Panel::Unlisted);

    CHECK(update_frame(rig).find("\"panel\":\"00112233445566778899aabbccddeeff0102030405\"") !=
          std::string::npos);
}

TEST_CASE("panel: a listed panel is named by its bytes too") {
    Rig rig;
    rig.platform.chips().epd.panel_id = parts::panels::kGdeh0154D67Syx2118;
    REQUIRE(rig.setup() == Status::Ok);

    CHECK(update_frame(rig).find("\"panel\":\"000000ff000040010000000005009a00553537140c\"") !=
          std::string::npos);
}

TEST_CASE("panel: a panel that answered nothing leaves the key out") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);

    const std::string frame = update_frame(rig);
    CHECK(frame.find("\"command\":\"update\"") != std::string::npos);
    CHECK(frame.find("\"panel\"") == std::string::npos);
}

TEST_CASE(
    "panel: a Go whose panel fades unpowered starts on the held drive, and one that does not on "
    "the standard") {
    Rig cafe;
    cafe.platform.chips().epd.panel_id = {
        {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
        {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x00, 0x67, 0x01, 0x00, 0x8E},
        true};
    REQUIRE(cafe.setup() == Status::Ok);
    CHECK(cafe.product.settings().panel_drive == ports::PanelDrive::Held);

    Rig listed;
    listed.platform.chips().epd.panel_id = parts::panels::kGdeh0154D67Syx2118;
    REQUIRE(listed.setup() == Status::Ok);
    CHECK(listed.product.settings().panel_drive == ports::PanelDrive::Standard);
}
