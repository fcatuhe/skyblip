# firmware/test/tla

TLA+ specifications of firmware state machines, checked with TLC. Each one models the code as it runs, not a design, so a change to the files it names changes it too. CI does not run them, because TLC needs Java.

| Spec | What it models | What TLC checks |
|---|---|---|
| `Lr2021Receiver.tla` | Bravo's 1090 MHz receiver as it recovers: `Lr2021::poll()`, `screened()`, `service()` and `sample()` in `hardware/parts/lr2021/lr2021.cpp`, one wake of the Zephyr thread a second, against a part that browns out, falls back to standby, loses its setup with no reset or holds a FIFO the framing law missed, a bus that fails a transfer, and a sky that is quiet, noise, or traffic | no fault leaves the part deaf longer than `MaxDeafTicks` (`DeafBounded`), a part out of Rx is back in it within `LossTicks` (`StandbyBounded`), and once the faults stop the part hears again for good (`HearsAgain`) |

`Lr2021Receiver` explores 660 distinct states with no error, with every recovery rule on and two faults. The constants shrink time: `LossTicks` 1 for the 1 s out-of-Rx ceiling, `SilenceTicks` 3 for the 30 s silence ceiling, and `UnsoundTicks` 2 for the 1000 frames and 2 s with no sound one, counted in seconds that brought noise. `MaxDeafTicks` 8 is the tightest bound that holds, two silence ceilings and two seconds.

Two configurations run the code as it stood. TLC finds a gap in each, one per invariant when each is checked alone:

- `Lr2021ReceiverAsWas.cfg`, main before #623, with none of its rules:
  - `StandbyBounded`, in four states: a part that falls back to standby on its own stays there until the silence ceiling, 30 s on the unit.
  - `DeafBounded`, in eleven states: a part that loses its setup with no reset and hands up nothing is re-armed at every silence ceiling, on the setup it lost, for good.
  - `HearsAgain`, in thirteen states: a FIFO shifted in a way the framing law missed, with noise often enough to reset the silence count, decodes nothing for good. That is the shape of the latch bravo-d582 kept after the flood of #550 until a reboot.
- `Lr2021ReceiverNoLadder.cfg`, #623 as first pushed, with the out-of-Rx check and the noise watchdog but no ladder:
  - `DeafBounded`, in eleven states, and `HearsAgain`: the same lost setup that hands up nothing. Neither rule sees it: the part reads Rx, and no frame arrives to count. Only the silence re-arm acts, and it keeps the lost setup.

The code now escalates as ADSBee does: a re-arm due while no sound frame came since the last re-arm is a bring-up from NRESET (`rearm_unproven_`). Dropping any one rule from `Lr2021Receiver.cfg` breaks an invariant: without `"mode"`, `StandbyBounded`; without `"watchdog"`, `DeafBounded`, with noise every third second, so the silence ceiling never comes; without `"ladder"`, `DeafBounded` as above.

The framing law itself is not modelled byte by byte: a stray byte it sees is fixed on the same snapshot, so the spec keeps only the misalignment it can miss.

Run from this folder, with the jar from [github.com/tlaplus/tlaplus/releases](https://github.com/tlaplus/tlaplus/releases):

```
java -cp tla2tools.jar tlc2.TLC -workers auto -config Lr2021Receiver.cfg Lr2021Receiver.tla
java -cp tla2tools.jar tlc2.TLC -workers auto -config Lr2021ReceiverAsWas.cfg Lr2021Receiver.tla
java -cp tla2tools.jar tlc2.TLC -workers auto -config Lr2021ReceiverNoLadder.cfg Lr2021Receiver.tla
```

On 28 November 2026, with TLC 2.19, `Lr2021Receiver` explored 660 distinct states in two seconds on four cores with no error.
