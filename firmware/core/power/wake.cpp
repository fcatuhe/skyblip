#include "core/power/wake.h"

namespace skyblip::power {

namespace {

bool below(const BootCell& cell, uint16_t floor_mv) {
    if (!cell.valid || cell.external_power) return false;
    if (cell.cell_mv <= kImplausibleFloorMv) return false;
    return cell.cell_mv < floor_mv;
}

bool too_flat_to_run(const BootCell& cell) { return below(cell, kBootLockoutMv); }

// INFO: fc 23sep26 a unit that reset itself was running a moment ago: only the cutoff may stop it
bool restarted(ResetCause causes) {
    return has_cause(causes, ResetCause::Watchdog) || has_cause(causes, ResetCause::Lockup) ||
           has_cause(causes, ResetCause::Software);
}

}  // namespace

RefusedFrame refused_frame(const BootCell& cell, CellOnGlass on_glass) {
    if (too_flat_to_run(cell))
        return on_glass == CellOnGlass::Flat ? RefusedFrame::Leave : RefusedFrame::FlatCell;
    return on_glass == CellOnGlass::None ? RefusedFrame::Leave : RefusedFrame::Wordmark;
}

BootPath boot_path(ResetCause causes, bool button_down, const BootCell& cell, Switch power_switch,
                   Underway underway, bool charges_while_off) {
    if (restarted(causes) ? below(cell, kFlatMv) : too_flat_to_run(cell))
        return BootPath::SleepAgain;
    if (button_down) return BootPath::Run;
    if (has_cause(causes, ResetCause::Pin)) return BootPath::Run;
    const BootPath off =
        charges_while_off && cell.external_power ? BootPath::Charge : BootPath::SleepAgain;
    if (restarted(causes)) {
        switch (underway) {
            case Underway::Running: return BootPath::Run;
            case Underway::SwitchingOff: return off;
            case Underway::Charging:
                return charges_while_off ? BootPath::Charge : BootPath::SleepAgain;
        }
        return BootPath::Run;
    }
    // INFO: fc 12nov26 only a VBUS wake from SYSTEM OFF sets RESETREAS.VBUS: README.md
    if (has_cause(causes, ResetCause::UsbVbus)) {
        if (power_switch == Switch::Cable) return BootPath::Run;
        return charges_while_off ? BootPath::Charge : BootPath::SleepAgain;
    }
    return BootPath::Run;
}

Underway underway_for(BootPath path) {
    switch (path) {
        case BootPath::Run: return Underway::Running;
        case BootPath::SleepAgain: return Underway::SwitchingOff;
        case BootPath::Charge: return Underway::Charging;
    }
    return Underway::Running;
}

}  // namespace skyblip::power
