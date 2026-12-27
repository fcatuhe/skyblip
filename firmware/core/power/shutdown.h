#ifndef SKYBLIP_CORE_POWER_SHUTDOWN_H
#define SKYBLIP_CORE_POWER_SHUTDOWN_H

#include <cstdint>

#include "core/power/cable.h"

namespace skyblip::power {

enum class ShutdownReason : uint8_t {
    None,
    LongPress,
    Stow,
    LowBattery,
    LinkRequest,
    Install,
    Recovery,
    CableGone,
    PeerPowerOff
};
enum class ShutdownPhase : uint8_t { Running, Parking, AwaitRelease, Off };

constexpr bool ends_switched_off(ShutdownReason reason, bool recovery_powers_off) {
    switch (reason) {
        case ShutdownReason::None:
        case ShutdownReason::Install: return false;
        case ShutdownReason::Recovery: return recovery_powers_off;
        case ShutdownReason::LongPress:
        case ShutdownReason::Stow:
        case ShutdownReason::LowBattery:
        case ShutdownReason::LinkRequest:
        case ShutdownReason::CableGone:
        case ShutdownReason::PeerPowerOff: return true;
    }
    return true;
}

constexpr bool asks_peer_to_power_off(ShutdownReason reason) {
    switch (reason) {
        case ShutdownReason::LongPress:
        case ShutdownReason::Stow: return true;
        case ShutdownReason::None:
        case ShutdownReason::LowBattery:
        case ShutdownReason::LinkRequest:
        case ShutdownReason::Install:
        case ShutdownReason::Recovery:
        case ShutdownReason::CableGone:
        case ShutdownReason::PeerPowerOff: return false;
    }
    return false;
}

enum class PowerDownStep : uint8_t {
    RadioSleep,
    ExternalFlashDeepPowerDown,
    ExternalFlashLinesReleased,
    PanelLinesReleased,
    SensorBusReleased,
    GnssStandby,
    GnssLinesReleased,
    PeripheralRailOff,
    WakePinArmed,
};

constexpr int kPowerDownStepCount = 9;

inline constexpr PowerDownStep kPowerDownOrder[kPowerDownStepCount] = {
    PowerDownStep::RadioSleep,
    PowerDownStep::ExternalFlashDeepPowerDown,
    PowerDownStep::ExternalFlashLinesReleased,
    PowerDownStep::PanelLinesReleased,
    PowerDownStep::SensorBusReleased,
    PowerDownStep::GnssStandby,
    PowerDownStep::GnssLinesReleased,
    PowerDownStep::PeripheralRailOff,
    PowerDownStep::WakePinArmed,
};

constexpr int step_order(PowerDownStep step) {
    for (int i = 0; i < kPowerDownStepCount; i++)
        if (kPowerDownOrder[i] == step) return i;
    return -1;
}

constexpr bool order_lists_each_step_once() {
    for (int i = 0; i < kPowerDownStepCount; i++)
        for (int j = i + 1; j < kPowerDownStepCount; j++)
            if (kPowerDownOrder[i] == kPowerDownOrder[j]) return false;
    return true;
}

static_assert(static_cast<int>(PowerDownStep::WakePinArmed) == kPowerDownStepCount - 1,
              "a step was added to the enum and not to the order");
static_assert(order_lists_each_step_once(), "a step listed twice is a step performed twice");
static_assert(step_order(PowerDownStep::WakePinArmed) == kPowerDownStepCount - 1,
              "the wake pin is armed last, after the rails it would otherwise race");
static_assert(step_order(PowerDownStep::ExternalFlashDeepPowerDown) <
                  step_order(PowerDownStep::PeripheralRailOff),
              "0xB9 sent to a flash whose rail is already down is a no-op");
static_assert(step_order(PowerDownStep::ExternalFlashDeepPowerDown) <
                  step_order(PowerDownStep::ExternalFlashLinesReleased),
              "the flash cannot be commanded over lines that have been released");
static_assert(step_order(PowerDownStep::GnssStandby) < step_order(PowerDownStep::GnssLinesReleased),
              "the GNSS is in standby before its reset line is let go");
static_assert(step_order(PowerDownStep::GnssLinesReleased) <
                  step_order(PowerDownStep::PeripheralRailOff),
              "a GNSS line left driven high back-feeds the receiver through its protection diodes");
static_assert(step_order(PowerDownStep::PanelLinesReleased) <
                  step_order(PowerDownStep::PeripheralRailOff),
              "a panel line left driven high back-feeds the panel through its protection diodes");
static_assert(step_order(PowerDownStep::ExternalFlashLinesReleased) <
                  step_order(PowerDownStep::PeripheralRailOff),
              "a flash line left driven high back-feeds the flash through its protection diodes");
static_assert(step_order(PowerDownStep::SensorBusReleased) <
                  step_order(PowerDownStep::PeripheralRailOff),
              "the sensor bus lets go of its lines while the parts on them still have a supply");
static_assert(step_order(PowerDownStep::PeripheralRailOff) == kPowerDownStepCount - 2,
              "the rail drops once every part behind it has been told and every line let go");

constexpr uint32_t kRailSettleMs = 20;

class PowerDownSink {
   public:
    virtual ~PowerDownSink() = default;
    virtual void perform(PowerDownStep step) = 0;
};

void power_down(PowerDownSink& sink);

constexpr uint8_t kNoBootloaderMagic = 0x00;
constexpr uint8_t kSkipBootloaderMagic = 0x6d;
constexpr uint8_t kUf2MassStorageMagic = 0x57;

enum class DfuButton : uint8_t { PressEntersDfu, HoldEntersDfu };

constexpr uint8_t boot_magic_for_system_off(DfuButton button, bool recovery_armed,
                                            Switch power_switch) {
    if (recovery_armed) return kUf2MassStorageMagic;
    if (power_switch == Switch::Cable) return kNoBootloaderMagic;
    if (button == DfuButton::PressEntersDfu) return kSkipBootloaderMagic;
    return kNoBootloaderMagic;
}

constexpr bool button_wakes(DfuButton button, bool recovery_armed, Switch power_switch) {
    return recovery_armed || power_switch == Switch::Button || button == DfuButton::HoldEntersDfu;
}

constexpr uint32_t kLongPressHoldMs = 2000;

constexpr uint32_t kParkSettleMs = 3000;

constexpr uint32_t kReleaseSettleMs = 100;

class ButtonRelease {
   public:
    bool settled(uint32_t now_ms, bool button_down);

   private:
    bool released_{false};
    uint32_t released_at_ms_{0};
};

class ShutdownSequencer {
   public:
    void tick(uint32_t now_ms, bool button_down, bool pad_down = false);

    void request(ShutdownReason reason, uint32_t now_ms);

    ShutdownPhase phase() const { return phase_; }
    ShutdownReason reason() const { return reason_; }
    bool going_down() const { return phase_ != ShutdownPhase::Running; }
    bool ready_to_power_off() const { return phase_ == ShutdownPhase::Off && released_; }

    uint32_t held_ms(uint32_t now_ms) const;

   private:
    void enter(ShutdownPhase phase, uint32_t now_ms);

    ShutdownPhase phase_{ShutdownPhase::Running};
    ShutdownReason reason_{ShutdownReason::None};
    uint32_t phase_since_ms_{0};
    uint32_t hold_since_ms_{0};
    ButtonRelease release_{};
    bool released_{false};
    bool holding_{false};
    bool stowing_{false};
    bool hold_armed_{false};
    bool pad_armed_{false};
};

}

#endif
