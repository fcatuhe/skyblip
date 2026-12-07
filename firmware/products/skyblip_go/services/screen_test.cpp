#include "products/skyblip_go/services/screen_test.h"

#include <algorithm>
#include <iterator>
#include <optional>

#include "products/skyblip_go/pages/screen_test.h"

namespace skyblip::go {

namespace {
constexpr const char* kVariantNames[ScreenTest::kVariants] = {"STOCK",  "HELD",  "SPLIT", "VCOM",
                                                              "LILYGO", "REINK", "REINK5"};

constexpr parts::PanelRegister kRecordedRegisters[] = {
    parts::PanelRegister::DisplayOption, parts::PanelRegister::UserId, parts::PanelRegister::Status,
    parts::PanelRegister::Temperature};

constexpr parts::LutMode kLoadedModes[] = {parts::LutMode::Mode2, parts::LutMode::Mode1};

static_assert(diagnostics::kPanelRegisterBytes >= parts::kLongestPanelRegisterBytes);
static_assert(static_cast<int>(parts::BenchDrive::Reink5) == ScreenTest::kVariants - 1);
static_assert(static_cast<int>(comms::ScreenTestStep::Reink5) -
                  static_cast<int>(comms::ScreenTestStep::Stock) ==
              ScreenTest::kVariants - 1);

comms::ScreenTestStep step_of(int variant) {
    return static_cast<comms::ScreenTestStep>(static_cast<int>(comms::ScreenTestStep::Stock) +
                                              variant);
}

std::optional<int8_t> celsius_of(int temperature) {
    if (temperature >= ScreenTest::kWrittenTemperatures) return std::nullopt;
    return static_cast<int8_t>(ScreenTest::kColdestLoadCelsius +
                               temperature * ScreenTest::kLoadStepCelsius);
}

constexpr parts::BottomLeftCorner kReference{kScreenTestReferenceX + kScreenTestReferenceSide - 1,
                                             kScreenTestReferenceY};

bool reached(uint32_t now_ms, uint32_t at_ms) { return static_cast<int32_t>(now_ms - at_ms) >= 0; }
}

const char* ScreenTest::variant_name(int variant) { return kVariantNames[variant]; }

void ScreenTest::start(uint32_t now_ms) {
    phase_ = Phase::Registers;
    step_ = comms::ScreenTestStep::Electrical;
    started_ms_ = now_ms;
    temperature_ = 0;
    mode_ = 0;
    variant_ = 0;
    variants_done_ = 0;
    result_ = diagnostics::PanelVariant{};
}

void ScreenTest::tick(Glass& glass, uint32_t now_ms) {
    switch (phase_) {
        case Phase::Idle: return;
        case Phase::Registers: read_registers(now_ms); return;
        case Phase::Loads: load_at(temperature_, now_ms); return;
        case Phase::WaitLoad:
            if (panel_->ready(now_ms)) after_load(now_ms);
            return;
        case Phase::Crc: check_crc(now_ms); return;
        case Phase::Full: begin_variant(glass, now_ms); return;
        case Phase::WaitFull:
            if (panel_->ready(now_ms)) after_full(now_ms);
            return;
        case Phase::WaitRails:
            if (!panel_->ready(now_ms)) return;
            if (!reached(next_partial_ms_, now_ms + kSplitRailsSettleMs))
                next_partial_ms_ = now_ms + kSplitRailsSettleMs;
            phase_ = Phase::Partial;
            return;
        case Phase::Partial:
            if (reached(now_ms, next_partial_ms_)) present_partial(glass, now_ms);
            return;
        case Phase::WaitPartial:
            if (panel_->ready(now_ms)) after_partial(now_ms);
            return;
        case Phase::WaitFinish:
            if (panel_->ready(now_ms)) finish_variant(now_ms);
            return;
        case Phase::Hold:
            if (now_ms - held_ms_ >= kHoldCeilingMs) go_on(now_ms);
            return;
    }
}

uint32_t ScreenTest::due_in_ms(uint32_t now_ms) const {
    if (phase_ != Phase::Partial || reached(now_ms, next_partial_ms_))
        return runtime::kServicePassCeilingMs;
    return std::max(runtime::kServicePassCeilingMs, next_partial_ms_ - now_ms);
}

void ScreenTest::go_on(uint32_t now_ms) {
    if (!holding()) return;
    if (++variant_ < kVariants) {
        phase_ = Phase::Full;
        return;
    }
    end(diagnostics::ScreenTestOutcome::Finished, now_ms);
}

void ScreenTest::end(diagnostics::ScreenTestOutcome outcome, uint32_t now_ms) {
    if (!running()) return;
    if (phase_ == Phase::WaitLoad) record(load_, now_ms);
    if (phase_ >= Phase::WaitFull && !result_.completed) {
        result_.span_ms = now_ms - result_started_ms_;
        record(result_, now_ms);
    }
    panel_->reset_bench();
    diagnostics::ScreenTest value{};
    value.outcome = outcome;
    value.step = step_;
    value.variants = static_cast<uint8_t>(variants_done_);
    value.span_ms = now_ms - started_ms_;
    record(value, now_ms);
    context_.diagnostics.disarm();
    phase_ = Phase::Idle;
}

void ScreenTest::read_registers(uint32_t now_ms) {
    for (const parts::PanelRegister which : kRecordedRegisters) {
        diagnostics::PanelRegister value{};
        value.which = static_cast<uint8_t>(which);
        value.length = static_cast<uint8_t>(parts::register_bytes(which));
        value.answered = panel_->read_register(which, value.bytes);
        record(value, now_ms);
    }
    phase_ = Phase::Loads;
}

void ScreenTest::load_at(int temperature, uint32_t now_ms) {
    const parts::LutMode mode = kLoadedModes[mode_];
    const parts::WaveformLoad load =
        panel_->load_waveform(celsius_of(temperature), mode, context_.roles.clock);
    load_ = diagnostics::PanelLoad{};
    load_.temperature_dc = load.temperature_dc;
    load_.lut_mode = static_cast<uint8_t>(mode);
    load_.vcom = load.vcom;
    load_.lut_crc = load.crc;
    load_.busy_us = load.busy_us;
    load_.sensed = load.sensed;
    load_.settled = load.settled;
    load_.answered = load.answered;
    panel_->run_loaded_table(mode, now_ms);
    activated_ms_ = context_.roles.clock.milliseconds();
    phase_ = Phase::WaitLoad;
}

void ScreenTest::after_load(uint32_t now_ms) {
    const uint32_t took_ms = busy_ms(now_ms);
    load_.refresh_ms = took_ms;
    load_.refreshed = true;
    load_.timed_out = took_ms >= parts::Ssd1681::kBusyTimeoutMs;
    record(load_, now_ms);
    phase_ = Phase::Loads;
    if (++mode_ < std::size(kLoadedModes)) return;
    mode_ = 0;
    if (++temperature_ == kTemperatures) phase_ = Phase::Crc;
}

void ScreenTest::check_crc(uint32_t now_ms) {
    const parts::CrcCheck check = panel_->check_crc_covers_lut();
    diagnostics::PanelCrc value{};
    value.crc_before = check.before;
    value.crc_after = check.after;
    value.answered = check.answered;
    record(value, now_ms);
    panel_->restore_stock_table();
    phase_ = Phase::Full;
}

void ScreenTest::begin_variant(Glass& glass, uint32_t now_ms) {
    step_ = step_of(variant_);
    result_ = diagnostics::PanelVariant{};
    result_.variant = step_;
    result_.reink_every = static_cast<uint8_t>(reink_every());
    result_started_ms_ = now_ms;
    panel_->reset_bench();
    draw(glass, 0);
    panel_->present(glass, ports::Refresh::Full, now_ms);
    activated_ms_ = now_ms;
    phase_ = Phase::WaitFull;
}

void ScreenTest::after_full(uint32_t now_ms) {
    result_.full_busy_ms = busy_ms(now_ms);
    panel_->prepare_drive(drive(), kReference, now_ms);
    next_partial_ms_ = now_ms + kPartialPeriodMs;
    phase_ = drive() == parts::BenchDrive::Split ? Phase::WaitRails : Phase::Partial;
}

void ScreenTest::present_partial(Glass& glass, uint32_t now_ms) {
    const int partial = result_.partials + 1;
    draw(glass, partial);
    const int every = reink_every();
    panel_->present_drive(glass, drive(), every != 0 && partial % every == 0, now_ms);
    activated_ms_ = now_ms;
    next_partial_ms_ += kPartialPeriodMs;
    phase_ = Phase::WaitPartial;
}

void ScreenTest::after_partial(uint32_t now_ms) {
    const uint32_t took_ms = busy_ms(now_ms);
    result_.quickest_partial_ms =
        result_.partials == 0 ? took_ms : std::min(result_.quickest_partial_ms, took_ms);
    result_.slowest_partial_ms = std::max(result_.slowest_partial_ms, took_ms);
    result_.partials_busy_ms += took_ms;
    result_.timed_out = result_.timed_out || took_ms >= parts::Ssd1681::kBusyTimeoutMs;
    result_.partials++;
    if (result_.partials < kPartialsPerVariant) {
        phase_ = Phase::Partial;
        return;
    }
    panel_->finish_drive(drive(), now_ms);
    phase_ = Phase::WaitFinish;
}

void ScreenTest::finish_variant(uint32_t now_ms) {
    result_.completed = true;
    result_.span_ms = now_ms - result_started_ms_;
    record(result_, now_ms);
    variants_done_++;
    held_ms_ = now_ms;
    phase_ = Phase::Hold;
}

int ScreenTest::reink_every() const {
    switch (drive()) {
        case parts::BenchDrive::Reink: return 1;
        case parts::BenchDrive::Reink5: return kSparseReinkPeriodPartials;
        case parts::BenchDrive::Stock:
        case parts::BenchDrive::Held:
        case parts::BenchDrive::Split:
        case parts::BenchDrive::Vcom:
        case parts::BenchDrive::Lilygo: break;
    }
    return 0;
}

void ScreenTest::draw(Glass& glass, int counter) const {
    draw_screen_test(glass, ScreenTestFrame{variant_ + 1, kVariants, kVariantNames[variant_],
                                            counter, counter == kPartialsPerVariant});
}

}
