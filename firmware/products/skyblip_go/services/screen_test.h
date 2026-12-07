#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_SCREEN_TEST_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SERVICES_SCREEN_TEST_H

#include <cstddef>
#include <cstdint>

#include "core/comms/screen_test.h"
#include "core/diagnostics/payload.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "products/skyblip_go/glass.h"
#include "runtime/service.h"

namespace skyblip::go {

class ScreenTest {
   public:
    static constexpr int kVariants = comms::kScreenTestDrives;
    static constexpr int kPartialsPerVariant = 20;
    static constexpr int kSparseReinkPeriodPartials = 5;
    static constexpr uint32_t kPartialPeriodMs = 1000;
    static constexpr uint32_t kSplitRailsSettleMs = 100;
    static constexpr uint32_t kHoldCeilingMs = 10 * 60 * 1000;
    static constexpr int8_t kColdestLoadCelsius = -10;
    static constexpr int8_t kWarmestLoadCelsius = 50;
    static constexpr int8_t kLoadStepCelsius = 5;
    static constexpr int kWrittenTemperatures =
        (kWarmestLoadCelsius - kColdestLoadCelsius) / kLoadStepCelsius + 1;
    static constexpr int kTemperatures = kWrittenTemperatures + 1;

    ScreenTest(runtime::Context& context, parts::Ssd1681* panel)
        : context_(context), panel_(panel) {}

    bool fitted() const { return panel_ != nullptr; }
    bool running() const { return phase_ != Phase::Idle; }
    bool holding() const { return phase_ == Phase::Hold; }
    comms::ScreenTestStep step() const { return step_; }

    void start(uint32_t now_ms);
    void tick(Glass& glass, uint32_t now_ms);
    void go_on(uint32_t now_ms);
    void end(diagnostics::ScreenTestOutcome outcome, uint32_t now_ms);
    uint32_t due_in_ms(uint32_t now_ms) const;

    static const char* variant_name(int variant);

   private:
    enum class Phase : uint8_t {
        Idle,
        Registers,
        Loads,
        WaitLoad,
        Crc,
        Full,
        WaitFull,
        WaitRails,
        Partial,
        WaitPartial,
        WaitFinish,
        Hold,
    };

    void read_registers(uint32_t now_ms);
    void load_at(int temperature, uint32_t now_ms);
    void after_load(uint32_t now_ms);
    void check_crc(uint32_t now_ms);
    void begin_variant(Glass& glass, uint32_t now_ms);
    void after_full(uint32_t now_ms);
    void present_partial(Glass& glass, uint32_t now_ms);
    void after_partial(uint32_t now_ms);
    void finish_variant(uint32_t now_ms);
    void draw(Glass& glass, int counter) const;
    uint32_t busy_ms(uint32_t now_ms) const { return now_ms - activated_ms_; }
    parts::BenchDrive drive() const { return static_cast<parts::BenchDrive>(variant_); }
    int reink_every() const;

    template <class Value>
    void record(const Value& value, uint32_t now_ms) {
        context_.diagnostics.record(value, context_.instant(now_ms));
    }

    runtime::Context& context_;
    parts::Ssd1681* panel_;
    Phase phase_{Phase::Idle};
    comms::ScreenTestStep step_{comms::ScreenTestStep::None};
    uint32_t started_ms_{0};
    uint32_t result_started_ms_{0};
    uint32_t activated_ms_{0};
    uint32_t next_partial_ms_{0};
    uint32_t held_ms_{0};
    int temperature_{0};
    size_t mode_{0};
    diagnostics::PanelLoad load_{};
    int variant_{0};
    int variants_done_{0};
    diagnostics::PanelVariant result_{};
};

}

#endif
