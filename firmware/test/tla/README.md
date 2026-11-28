# firmware/test/tla

TLA+ specifications of state machines, checked with TLC. They model the code as it runs, not a design, so a change to the code they name changes them too. CI does not run them, because TLC needs Java.

| Spec | What it models | What TLC checks |
|---|---|---|
| `ChargeLamp.tla` | Bravo's power states on the X1: `power::boot_path`, `power::ChargePath`, `common::Shell`'s way down and `main_loop`, with the cable, the charger line, the button and a fault moving between any two steps | the lamp is dark in SYSTEM OFF and red only in the charge path, a cable never brings the device up by itself, no unit sits in SYSTEM OFF while its cell charges, and the charge path turns red, switches off when unplugged and switches off when full |

`ChargeLamp.cfg` and `ChargeLampCableMode.cfg` hold the code's rules. Each other config drops one, and TLC finds a counterexample within eight steps, which a host test now holds:

| Config | Rule dropped | Counterexample | Host test |
|---|---|---|---|
| `ChargeLampNoRecheck.cfg` | read the cable in the step that enters SYSTEM OFF | a cable put back during the park finds the unit in SYSTEM OFF, dark while the cell charges | `bravo: a switch-off with the cable in restarts into the charge path` |
| `ChargeLampNoRetain.cfg` | keep `power::Underway` through a reset | a fault in the charge path, or while switching off, restarts into a running device | `wake: a restart in the charge path goes back to it, never to a running device` |
| `ChargeLampShortSettle.cfg` | wait longer than the charger takes to assert its line | a cable wake reads full first and goes dark while the cell charges | `charge: a cell the charger has not started on yet is not read as full` |
| `ChargeLampNoResettle.cfg` | start that wait again on every VBUS rising | a cable pulled and put back inside the charge path reads full on its return | `charge: a cable put back starts the wait for the charger again` |

The model leaves out a top-up on the cable after the charge ended, which shows nothing by design, and the instant between the last VBUS read and `sys_poweroff`, which the bench checks (#169).

Run from this folder, with the jar from [github.com/tlaplus/tlaplus/releases](https://github.com/tlaplus/tlaplus/releases):

```
java -cp tla2tools.jar tlc2.TLC -workers auto -config ChargeLamp.cfg ChargeLamp.tla
```

On 28 November 2026, with TLC 2.19, `ChargeLamp` explored 832 distinct states and `ChargeLampCableMode` 976, with no error.
