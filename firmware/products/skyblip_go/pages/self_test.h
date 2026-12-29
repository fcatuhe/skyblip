#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SELF_TEST_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SELF_TEST_H

#include <cstdint>

#include "core/comms/peer.h"
#include "core/settings/address.h"
#include "core/timing/transmit_gate.h"
#include "ports/gnss.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pairing.h"

namespace skyblip::go {

enum class PartState : uint8_t { Pass, Absent, Fail };

struct SelfTestPart {
    const char* name{""};
    PartState state{PartState::Absent};
    const char* detail{nullptr};
    const char* now{nullptr};
    bool no_tx{false};
};

struct SelfTestSnapshot {
    settings::AirAddress address{};
    const char* reset_reason{"UNKNOWN"};
    bool went_dark_flat{false};
    const SelfTestPart* parts{nullptr};
    int part_count{0};
    bool flyable{true};
    bool battery_valid{false};
    uint16_t battery_mv{0};
    const uint8_t* i2c_addresses{nullptr};
    const char* const* i2c_roles{nullptr};
    int i2c_address_count{0};
    bool i2c_scanned{false};
    const char* failure{nullptr};
    bool aircraft_address_warning{false};
    comms::BravoState bravo{comms::BravoState::Unpaired};
    BravoLink bravo_link{BravoLink::Down};
    uint16_t bravo_tag{0};
    CornerPatch marks[2]{};
};

constexpr int kSelfTestRows = 16;

constexpr int kSelfTestLeftX = 4;
constexpr int kSelfTestRightX = kGlassWidth - kSelfTestLeftX;
constexpr int kSelfTestRowCells = (kGlassWidth - 2 * kSelfTestLeftX) / ui::kCellWidth;
constexpr int kSelfTestRowHeight = 9;
constexpr int kSelfTestFirstRowY = 36;
constexpr int kSelfTestHeaderY = 26;

constexpr int self_test_row_y(int row) { return kSelfTestFirstRowY + row * kSelfTestRowHeight; }

constexpr int kSelfTestDividerGap = 3;
constexpr int kSelfTestFooterGap = 5;
constexpr int kSelfTestVerdictRise = 3;
constexpr int kSelfTestVerdictHeight = 13;
constexpr int kSelfTestFooterHeight =
    kSelfTestDividerGap + kSelfTestFooterGap - kSelfTestVerdictRise + kSelfTestVerdictHeight;

static_assert(self_test_row_y(kSelfTestRows) + kSelfTestFooterHeight <= kGlassHeight,
              "the last row would fall off the glass");

constexpr const char* kSelfTestAircraftAddressName = "ADS-B";
constexpr const char* kSelfTestUnsetVerdict = "UNSET";
constexpr const char* kSelfTestNoTxVerdict = "NO TX";

void draw_self_test(ui::Canvas& canvas, const SelfTestSnapshot& snapshot);

const char* radio_word(const timing::Requirements& met);
const char* receiver_word(const timing::Requirements& met, const ports::GnssHealth& health);

}

#endif
