---------------------------- MODULE CutoffLadder ----------------------------
(* Battery cutoff ladder across products/common/services/power.cpp
   (PowerService::tick) and core/power/cutoff.cpp (CutoffMonitor::apply):
   - External power clears Unknown, Low and Critical to Normal regardless of
     the battery divider reading (including a removed or dead cell <= 1800 mV).
   - Implausible off-cable readings (<= 1800 mV or > 4700 mV) reset every
     pending below/cleared run so glitches never bridge non-consecutive sags
     into a Flat cutoff.
   - Once Flat latches, it stays latched. *)
EXTENDS Naturals

CONSTANTS ExternalFirst, FeedImplausible, MaxSteps

Levels == {"Unknown", "Normal", "Low", "Critical", "Flat"}
Readings == {"ImplLow", "Flat", "Crit", "Low", "Norm", "ImplHigh"}

Plausible(r) == r \in {"Flat", "Crit", "Low", "Norm"}
BelowFloor(r) == r = "ImplLow"

Depth(lv) ==
  CASE lv = "Low" -> 1
    [] lv = "Critical" -> 2
    [] lv = "Flat" -> 3
    [] OTHER -> 0

LevelAt(s) ==
  CASE s = 1 -> "Low"
    [] s = 2 -> "Critical"
    [] OTHER -> "Flat"

BelowStep(r, s) ==
  CASE s = 1 -> r \in {"Flat", "Crit", "Low"}
    [] s = 2 -> r \in {"Flat", "Crit"}
    [] OTHER -> r = "Flat"

ClearedStep(r, s) ==
  CASE s = 1 -> r = "Norm"
    [] s = 2 -> r \in {"Low", "Norm"}
    [] OTHER -> r \in {"Crit", "Low", "Norm"}

Inc(n) == IF n < 3 THEN n + 1 ELSE 3

ZeroRuns == [s \in 1..3 |-> 0]

VARIABLES level, below, cleared, lastExt, prevLevel, trueFlatRun, steps

vars == <<level, below, cleared, lastExt, prevLevel, trueFlatRun, steps>>

Init ==
  /\ level = "Unknown"
  /\ below = ZeroRuns
  /\ cleared = ZeroRuns
  /\ lastExt = FALSE
  /\ prevLevel = "Unknown"
  /\ trueFlatRun = 0
  /\ steps = 0

Settled(lv, b, c, r) ==
  LET cur == Depth(lv)
  IN IF cur <= 2 /\ b[3] >= 3 THEN "Flat"
     ELSE IF cur <= 1 /\ b[2] >= 3 THEN "Critical"
     ELSE IF cur = 0 /\ b[1] >= 3 THEN "Low"
     ELSE IF lv = "Unknown" THEN IF r = "Norm" THEN "Normal" ELSE "Unknown"
     ELSE IF cur = 2 /\ c[2] >= 3 /\ c[1] >= 3 THEN "Normal"
     ELSE IF cur = 2 /\ c[2] >= 3 THEN "Low"
     ELSE IF cur = 1 /\ c[1] >= 3 THEN "Normal"
     ELSE lv

Sample(r, ext) ==
  /\ steps < MaxSteps
  /\ LET
       \* Ghost: true consecutive plausible off-cable Flat samples
       nextTrueFlat == IF ~ext /\ r = "Flat" THEN Inc(trueFlatRun) ELSE 0
       \* PowerService::tick gate before calling CutoffMonitor::apply
       delivered == FeedImplausible \/ ext \/ Plausible(r)
       \* CutoffMonitor::apply when delivered
       applyResult ==
         IF ~delivered THEN <<level, below, cleared>>
         ELSE IF level = "Flat" THEN <<"Flat", below, cleared>>
         ELSE IF ExternalFirst THEN
           IF ext THEN <<"Normal", ZeroRuns, ZeroRuns>>
           ELSE IF ~Plausible(r) THEN <<level, ZeroRuns, ZeroRuns>>
           ELSE LET b1 == [s \in 1..3 |-> IF BelowStep(r, s) THEN Inc(below[s]) ELSE 0]
                    c1 == [s \in 1..3 |-> IF ClearedStep(r, s) THEN Inc(cleared[s]) ELSE 0]
                IN <<Settled(level, b1, c1, r), b1, c1>>
         ELSE
           IF BelowFloor(r) THEN <<level, ZeroRuns, ZeroRuns>>
           ELSE IF ext THEN <<"Normal", ZeroRuns, ZeroRuns>>
           ELSE LET b1 == [s \in 1..3 |-> IF BelowStep(r, s) THEN Inc(below[s]) ELSE 0]
                    c1 == [s \in 1..3 |-> IF ClearedStep(r, s) THEN Inc(cleared[s]) ELSE 0]
                IN <<Settled(level, b1, c1, r), b1, c1>>
     IN
     /\ prevLevel' = level
     /\ lastExt' = ext
     /\ trueFlatRun' = nextTrueFlat
     /\ level' = applyResult[1]
     /\ below' = applyResult[2]
     /\ cleared' = applyResult[3]
     /\ steps' = steps + 1

Next == \E r \in Readings, ext \in BOOLEAN : Sample(r, ext)

Spec == Init /\ [][Next]_vars

TypeOK ==
  /\ level \in Levels
  /\ prevLevel \in Levels
  /\ lastExt \in BOOLEAN
  /\ trueFlatRun \in 0..3

ExternalPowerIsNormal ==
  (steps > 0 /\ lastExt /\ prevLevel # "Flat") => level = "Normal"

CutoffNeedsConsecutiveSags ==
  (level = "Flat" /\ prevLevel # "Flat") => trueFlatRun = 3

FlatLatches ==
  prevLevel = "Flat" => level = "Flat"

=============================================================================
