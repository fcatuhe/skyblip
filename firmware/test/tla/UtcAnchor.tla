----------------------------- MODULE UtcAnchor -----------------------------
(* The UTC anchor of timing::ClockState (core/timing/slot.cpp carry_utc_to_edge,
   take_edge) as OwnshipService keeps it (products/common/services/ownship.cpp:
   solution_instant, anchor_utc_s, relabels, withdraw_stale_utc), against an
   L76K that marks a relabel (hardware/parts/l76k/l76k_solutions.cpp).

   Everything is relative to the receiver's own labels, in tenths of a second:
     aErr  the anchor's label minus the receiver's label of the anchored edge
     d     the uptime clock's drift since the anchored edge
     age   stretches of about 1000 s since the anchored edge, capped
   A Second is one PPS edge and the fixed whole-second solution after it, Lat
   after the edge. A Stretch is about 1000 s with no pulse and no fix, the
   uptime clock drifting at most DriftPerStretch, the receiver either naming
   time without a fix or silent. Bound is kUtcReferenceMaxAgeMs in stretches. *)
EXTENDS Integers, TLC

CONSTANTS Lat, DriftPerStretch, Bound, MaxD, MaxStretches, AllowLeap, Fixed

VARIABLES anchored, aErr, d, k, age, fixedA,
          ppsLocked, fix, mark, ownRelabeled, offUnmarked, labelStep,
          utcValid, solRef, solAge, fixDated, lastOff, settled, stretches, leaped

vars == <<anchored, aErr, d, k, age, fixedA, ppsLocked, fix, mark, ownRelabeled,
          offUnmarked, labelStep, utcValid, solRef, solAge, fixDated, lastOff,
          settled, stretches, leaped>>

Cap(x, lo, hi) == IF x < lo THEN lo ELSE IF x > hi THEN hi ELSE x
Min(a, b) == IF a < b THEN a ELSE b

Init ==
    /\ anchored = FALSE /\ aErr = 0 /\ d = 0 /\ k = 0 /\ age = 0 /\ fixedA = FALSE
    /\ ppsLocked = FALSE /\ fix = FALSE /\ mark = FALSE /\ ownRelabeled = FALSE
    /\ offUnmarked = FALSE /\ labelStep = 0 /\ utcValid = FALSE /\ solRef = FALSE
    /\ solAge = 0 /\ fixDated = FALSE /\ lastOff = 0 /\ settled = 0 /\ stretches = 0
    /\ leaped = FALSE

(* One PPS edge, carried by take_edge, then the fixed whole second after it. *)
Second ==
    LET kk == Min(k + 1, 3)
        s  == (kk * 10 + d + 5) \div 10
        carried == anchored /\ s # 0
        \* after carry_utc_to_edge
        aErr1 == IF carried THEN aErr + s - kk ELSE aErr
        d1    == IF carried THEN 0 ELSE d
        k1    == IF carried THEN 0 ELSE kk
        age1  == IF carried THEN 0 ELSE age
        \* solution_instant for a fixed solution
        throughAnchor == anchored /\ fixedA
        late  == d1 + Lat + 10 * aErr1
        dropped == throughAnchor /\ late < 0
        anchored2 == anchored /\ ~dropped
        fixedA2 == fixedA /\ ~dropped
        off   == IF throughAnchor /\ ~dropped THEN Lat - late ELSE 0
        dated == throughAnchor /\ ~dropped
        \* relabels(off, fixed) inside anchor_utc_s
        rel1  == ownRelabeled \/ mark
        ou    == offUnmarked \/ ~rel1
        stepped == rel1 /\ ~ou /\ off % 10 = 0
        conf  == IF off = 0 THEN TRUE ELSE stepped /\ labelStep = off
    IN
    /\ ppsLocked' = TRUE
    /\ fix' = TRUE
    /\ mark' = FALSE
    /\ IF off = 0
         THEN /\ labelStep' = 0 /\ ownRelabeled' = FALSE /\ offUnmarked' = FALSE
         ELSE /\ offUnmarked' = ou
              /\ ownRelabeled' = rel1
              /\ labelStep' = IF stepped /\ ~conf THEN off ELSE 0
    /\ IF conf
         THEN /\ anchored' = TRUE /\ aErr' = 0 /\ d' = 0 /\ k' = 0 /\ age' = 0
              /\ fixedA' = TRUE
         ELSE /\ anchored' = anchored2 /\ aErr' = aErr1 /\ d' = d1 /\ k' = k1
              /\ age' = age1 /\ fixedA' = fixedA2
    /\ utcValid' = TRUE /\ solRef' = TRUE /\ solAge' = 0
    /\ fixDated' = dated /\ lastOff' = off
    /\ settled' = Min(settled + 1, 3)
    /\ UNCHANGED <<stretches, leaped>>

(* About 1000 s with no pulse and no fix. *)
Stretch ==
    /\ stretches < MaxStretches
    /\ \E delta \in -DriftPerStretch..DriftPerStretch, flowing \in BOOLEAN :
        LET d1   == IF anchored THEN Cap(d + delta, -MaxD, MaxD) ELSE d
            age1 == IF anchored THEN Min(age + 1, Bound + 1) ELSE age
            \* a time-only solution goes through the anchor and drops it if late
            late == d1 + Lat + 10 * aErr
            dropped == flowing /\ anchored /\ late < 0
            anchored1 == anchored /\ ~dropped
            fixedA1 == fixedA /\ ~dropped
            utc1 == utcValid \/ flowing
            solRef1 == solRef \/ flowing
            solAge1 == IF flowing THEN 0 ELSE IF solRef THEN Min(solAge + 1, Bound + 1) ELSE solAge
            \* the fix under test: take_edge forgets an anchored edge past the bound
            anchored2 == anchored1 /\ ~(Fixed /\ age1 > Bound)
            fixedA2 == fixedA1 /\ anchored2
            \* withdraw_stale_utc: the fresher reference is past the bound
            freshest == IF anchored2 /\ solRef1 THEN Min(age1, solAge1)
                        ELSE IF anchored2 THEN age1
                        ELSE IF solRef1 THEN solAge1 ELSE 0
            withdraw == utc1 /\ (anchored2 \/ solRef1) /\ freshest > Bound
        IN
        /\ d' = d1 /\ age' = age1
        /\ k' = IF anchored THEN 3 ELSE k
        /\ anchored' = anchored2 /\ ~withdraw
        /\ fixedA' = fixedA2 /\ ~withdraw
        /\ utcValid' = utc1 /\ ~withdraw
        /\ solRef' = solRef1 /\ ~withdraw
        /\ solAge' = solAge1
        /\ mark' = IF flowing THEN FALSE ELSE mark
        /\ ownRelabeled' = IF flowing THEN ownRelabeled \/ mark ELSE ownRelabeled
    /\ ppsLocked' = FALSE /\ fix' = FALSE
    /\ settled' = 0 /\ stretches' = stretches + 1
    /\ UNCHANGED <<aErr, offUnmarked, labelStep, fixDated, lastOff, leaped>>

(* A positive leap second or a cold start's GPS-UTC correction steps the
   receiver's labels back one second; the driver marks the next solution. *)
Leap ==
    /\ AllowLeap /\ ~leaped
    /\ leaped' = TRUE
    /\ aErr' = IF anchored THEN aErr + 1 ELSE aErr
    /\ mark' = TRUE
    /\ settled' = 0
    /\ UNCHANGED <<anchored, d, k, age, fixedA, ppsLocked, fix, ownRelabeled, offUnmarked,
                   labelStep, utcValid, solRef, solAge, fixDated, lastOff, stretches>>

Next == Second \/ Stretch \/ Leap

Spec == Init /\ [][Next]_vars

TypeOK == aErr \in -3..3 /\ d \in -MaxD..MaxD

(* Three fixed seconds after the last disturbance, the anchor names each edge
   with the receiver's label. *)
SettledRight == settled >= 3 => anchored /\ fixedA /\ aErr = 0

(* Past the two marked seconds a relabel takes, a fix the anchor dates is
   dated within half a second of its edge. *)
DatedRight == fix /\ fixDated /\ settled >= 3 => lastOff > -5 /\ lastOff < 5
=============================================================================
