--------------------------- MODULE TrafficLease ---------------------------
(* One airborne target inside both the advisory ring and the formation band,
   tracked across TrafficTable (core/traffic/table.cpp), formation::Tracker
   (core/traffic/formation.cpp), AlarmTracker (core/traffic/alarm.cpp), and
   AlarmGrader::grade (products/common/alarm_grader.cpp).

   Time advances in sub-second ticks (SubTicks per second) so TrafficTable's
   whole-second age_out(now_s) runs alongside AlarmGrader's millisecond
   forget_stale(now_ms). A target is heard on station, dismissed or joined into
   formation, then goes silent and may reappear closing head-on. *)
EXTENDS Integers, TLC

CONSTANTS SubTicks, LeaseSecs, HoldTicks, BreakFixes, ClosingFixes, MaxTime,
          FixedSeen, FixedStale

States == {"None", "Together", "Parting"}
LeaseTicks == LeaseSecs * SubTicks

VARIABLES now, inTable, obsAt, obsS,
          fUsed, fState, fSeen, fKey, fOnSince, fDrift, fClosing,
          aUsed, aNotified, aDismissed, aSeen, aKey,
          alarmUndismissed, quietSinceSilence, returningCloserSilenced

vars == <<now, inTable, obsAt, obsS,
          fUsed, fState, fSeen, fKey, fOnSince, fDrift, fClosing,
          aUsed, aNotified, aDismissed, aSeen, aKey,
          alarmUndismissed, quietSinceSilence, returningCloserSilenced>>

Init ==
    /\ now = 0
    /\ inTable = FALSE /\ obsAt = 0 /\ obsS = 0
    /\ fUsed = FALSE /\ fState = "None" /\ fSeen = 0 /\ fKey = -1
    /\ fOnSince = 0 /\ fDrift = 0 /\ fClosing = 0
    /\ aUsed = FALSE /\ aNotified = FALSE /\ aDismissed = FALSE
    /\ aSeen = 0 /\ aKey = -1
    /\ alarmUndismissed = FALSE
    /\ quietSinceSilence = FALSE
    /\ returningCloserSilenced = FALSE

(* formation::Tracker::observe on one pass at time t for observation (tObs, onStation, closing). *)
ObserveFormation(t, tObs, onStation, closing) ==
    IF FixedStale /\ t - tObs > LeaseTicks THEN
        [used |-> FALSE, state |-> "None", seen |-> 0, key |-> -1,
         onSince |-> 0, drift |-> 0, closing |-> 0]
    ELSE
        LET used1 == TRUE
            st0 == IF fUsed THEN fState ELSE "None"
            key0 == IF fUsed THEN fKey ELSE -1
            seen0 == IF fUsed THEN fSeen ELSE tObs
            on0 == IF fUsed THEN fOnSince ELSE t
            df0 == IF fUsed THEN fDrift ELSE 0
            cf0 == IF fUsed THEN fClosing ELSE 0
            \* AsWas: slot->seen_ms = now_ms ran before the key == reception_key check
            seenBeforeKey == IF FixedSeen THEN seen0 ELSE t
        IN
        IF fUsed /\ key0 = tObs THEN
            [used |-> used1, state |-> st0, seen |-> seenBeforeKey, key |-> key0,
             onSince |-> on0, drift |-> df0, closing |-> cf0]
        ELSE IF ~fUsed THEN
            [used |-> TRUE, state |-> "None", seen |-> tObs, key |-> tObs,
             onSince |-> t, drift |-> 0, closing |-> 0]
        ELSE
            LET cf1 == IF closing THEN cf0 + 1 ELSE 0
            IN
            IF cf1 >= ClosingFixes THEN
                [used |-> TRUE, state |-> "None", seen |-> tObs, key |-> tObs,
                 onSince |-> t, drift |-> 0, closing |-> 0]
            ELSE IF onStation THEN
                [used |-> TRUE,
                 state |-> IF st0 # "Together" /\ t - on0 >= HoldTicks THEN "Together" ELSE st0,
                 seen |-> tObs, key |-> tObs, onSince |-> on0, drift |-> 0, closing |-> cf1]
            ELSE IF st0 = "None" THEN
                [used |-> TRUE, state |-> "None", seen |-> tObs, key |-> tObs,
                 onSince |-> t, drift |-> 0, closing |-> 0]
            ELSE IF st0 = "Together" /\ df0 + 1 >= BreakFixes THEN
                [used |-> TRUE, state |-> "Parting", seen |-> tObs, key |-> tObs,
                 onSince |-> t, drift |-> df0 + 1, closing |-> cf1]
            ELSE
                [used |-> TRUE, state |-> st0, seen |-> tObs, key |-> tObs,
                 onSince |-> t, drift |-> IF st0 = "Together" THEN df0 + 1 ELSE df0, closing |-> cf1]

(* AlarmTracker::update + AlarmGrader::silenced on one pass at time t. *)
GradeTarget(t, tObs, fSt) ==
    IF FixedStale /\ t - tObs > LeaseTicks THEN
        [used |-> aUsed, notified |-> aNotified, dismissed |-> aDismissed,
         seen |-> aSeen, key |-> aKey, undismissed |-> FALSE]
    ELSE
        LET keyChanged == ~aUsed \/ aKey # tObs
            not0 == IF aUsed THEN aNotified ELSE FALSE
            dis0 == IF aUsed THEN aDismissed ELSE FALSE
            seen1 == IF keyChanged THEN tObs ELSE aSeen
            fresh == t - tObs <= SubTicks
            speak == fresh /\ ~not0
            not1 == IF speak THEN TRUE ELSE not0
            dis1 == IF speak THEN FALSE ELSE dis0
        IN
        IF fSt # "None" THEN
            [used |-> TRUE, notified |-> FALSE, dismissed |-> FALSE,
             seen |-> seen1, key |-> tObs, undismissed |-> FALSE]
        ELSE
            [used |-> TRUE, notified |-> not1, dismissed |-> dis1,
             seen |-> seen1, key |-> tObs, undismissed |-> ~dis1]

(* Apply forget_stale(t) after the target loop in AlarmGrader::grade. *)
ForgetFormation(f, t) ==
    IF f.used /\ t - f.seen > LeaseTicks THEN
        [used |-> FALSE, state |-> "None", seen |-> 0, key |-> -1,
         onSince |-> 0, drift |-> 0, closing |-> 0]
    ELSE f

ForgetAlarm(a, t) ==
    IF a.used /\ t - a.seen > LeaseTicks THEN
        [used |-> FALSE, notified |-> FALSE, dismissed |-> FALSE,
         seen |-> 0, key |-> -1, undismissed |-> a.undismissed]
    ELSE a

(* A new reception arrives at time now + 1, updates TrafficTable, then AlarmGrader ticks. *)
Hear ==
    /\ now < MaxTime
    /\ \E onStation, closing \in BOOLEAN :
       /\ ~(onStation /\ closing)
       /\ LET t == now + 1
              tS == t \div SubTicks
              f1 == ObserveFormation(t, t, onStation, closing)
              a1 == GradeTarget(t, t, f1.state)
              f2 == ForgetFormation(f1, t)
              a2 == ForgetAlarm(a1, t)
          IN
          /\ now' = t
          /\ inTable' = TRUE /\ obsAt' = t /\ obsS' = tS
          /\ fUsed' = f2.used /\ fState' = f2.state /\ fSeen' = f2.seen
          /\ fKey' = f2.key /\ fOnSince' = f2.onSince /\ fDrift' = f2.drift /\ fClosing' = f2.closing
          /\ aUsed' = a2.used /\ aNotified' = a2.notified /\ aDismissed' = a2.dismissed
          /\ aSeen' = a2.seen /\ aKey' = a2.key
          /\ alarmUndismissed' = a2.undismissed
          /\ quietSinceSilence' = FALSE
          /\ returningCloserSilenced' =
                 (returningCloserSilenced \/ (~inTable /\ closing /\ f1.state # "None"))

(* Sub-second pass with no new reception: TrafficTable::age_out(now_s) then AlarmGrader::grade(now_ms). *)
Pass ==
    /\ now < MaxTime
    /\ LET t == now + 1
           tS == t \div SubTicks
           kept == inTable /\ (tS - obsS <= LeaseSecs)
           f1 == IF kept THEN ObserveFormation(t, obsAt, TRUE, FALSE)
                 ELSE [used |-> fUsed, state |-> fState, seen |-> fSeen, key |-> fKey,
                       onSince |-> fOnSince, drift |-> fDrift, closing |-> fClosing]
           a1 == IF kept THEN GradeTarget(t, obsAt, f1.state)
                 ELSE [used |-> aUsed, notified |-> aNotified, dismissed |-> aDismissed,
                       seen |-> aSeen, key |-> aKey, undismissed |-> FALSE]
           f2 == ForgetFormation(f1, t)
           a2 == ForgetAlarm(a1, t)
           wasQuiet == inTable /\ ~alarmUndismissed /\ (aDismissed \/ fState # "None")
       IN
       /\ now' = t
       /\ inTable' = kept
       /\ fUsed' = f2.used /\ fState' = f2.state /\ fSeen' = f2.seen
       /\ fKey' = f2.key /\ fOnSince' = f2.onSince /\ fDrift' = f2.drift /\ fClosing' = f2.closing
       /\ aUsed' = a2.used /\ aNotified' = a2.notified /\ aDismissed' = a2.dismissed
       /\ aSeen' = a2.seen /\ aKey' = a2.key
       /\ alarmUndismissed' = a2.undismissed
       /\ quietSinceSilence' = (quietSinceSilence \/ wasQuiet)
       /\ UNCHANGED <<obsAt, obsS, returningCloserSilenced>>

(* Pilot dismisses an active advisory. *)
Dismiss ==
    /\ aUsed /\ aNotified /\ ~aDismissed
    /\ aDismissed' = TRUE
    /\ alarmUndismissed' = FALSE
    /\ UNCHANGED <<now, inTable, obsAt, obsS,
                   fUsed, fState, fSeen, fKey, fOnSince, fDrift, fClosing,
                   aUsed, aNotified, aSeen, aKey, quietSinceSilence, returningCloserSilenced>>

Next == Hear \/ Pass \/ Dismiss

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ now \in 0..MaxTime
    /\ inTable \in BOOLEAN
    /\ fState \in States
    /\ alarmUndismissed \in BOOLEAN

(* Once TrafficTable has aged out the aircraft, formation no longer counts it as a member. *)
FormationForgottenWithTable == ~inTable => fState # "Together"

(* An aircraft that returns closing after TrafficTable forgot it is not silenced by a stale formation slot. *)
ReturningCloserNotSilenced == ~returningCloserSilenced

(* A dismissed or formation aircraft that goes silent never flares alarm_undismissed as it ages out. *)
NoExpiryFlare == quietSinceSilence => ~alarmUndismissed
=============================================================================
