-------------------------- MODULE FormationAlarm --------------------------
(* One target through formation::Tracker::observe (core/traffic/formation.cpp)
   and AlarmTracker::update / withdraw / dismiss as AlarmGrader::grade drives
   them (products/common/alarm_grader.cpp). One step is one reception, one
   second apart, graded on the pass it lands. The geometry is abstracted to what
   the code tests: inside the band (1 km, 100 m, also inside the 3 km advisory
   ring), on the station it was anchored at (60 m, 30 m), and closing at
   kClosingMps or more. kTogetherHoldMs is HoldTicks receptions. *)
EXTENDS Integers, TLC

CONSTANTS HoldTicks, ClosingFixes, BreakFixes, MaxTime, Fixed

States == {"None", "Joining", "Together", "Parting"}

VARIABLES now, anchored, state, onSince, driftFixes, closingFixes,
          notified, dismissed, announcements, closingRun, ownGround, liftoffAt, allClosing

vars == <<now, anchored, state, onSince, driftFixes, closingFixes,
          notified, dismissed, announcements, closingRun, ownGround, liftoffAt, allClosing>>

Init ==
    /\ now = 0 /\ anchored = FALSE /\ state = "None" /\ onSince = 0
    /\ driftFixes = 0 /\ closingFixes = 0
    /\ notified = FALSE /\ dismissed = FALSE /\ announcements = 0
    /\ closingRun = 0 /\ ownGround = FALSE /\ liftoffAt = -100 /\ allClosing = TRUE

Lifting == now - liftoffAt < HoldTicks

\* the formation slot after one reception inside the band
Observe(onStation, closing, s, a, os, df, cf) ==
    IF ~anchored THEN
        /\ a = TRUE /\ os = now /\ df = 0 /\ cf = 0
        /\ s = IF Lifting THEN "Joining" ELSE state
    ELSE
      LET countsClosure == Fixed \/ state # "None"
          cf1 == IF countsClosure /\ closing THEN closingFixes + 1 ELSE 0
      IN
      IF cf1 >= ClosingFixes THEN
          \* closure confirmed: anchor here, graded like other traffic
          /\ a = TRUE /\ os = now /\ df = 0 /\ cf = 0 /\ s = "None"
      ELSE IF onStation THEN
          /\ a = TRUE /\ os = onSince /\ df = 0 /\ cf = cf1
          /\ s = IF state # "Together" /\ now - onSince >= HoldTicks THEN "Together" ELSE state
      ELSE IF state \in {"None", "Joining"} THEN
          /\ a = TRUE /\ os = now /\ df = 0 /\ cf = 0 /\ s = "None"
      ELSE IF state = "Together" /\ driftFixes + 1 >= BreakFixes THEN
          /\ a = TRUE /\ os = now /\ df = driftFixes + 1 /\ cf = cf1 /\ s = "Parting"
      ELSE
          /\ a = TRUE /\ os = now /\ df = driftFixes + 1 /\ cf = cf1 /\ s = state

\* AlarmTracker::update then AlarmGrader::silenced, for a target inside the ring
Grade(s) ==
    LET speak == ~notified
    IN IF s # "None" THEN
          \* withdraw(): the formation silences it and forgets its announcement
          /\ notified' = FALSE /\ dismissed' = FALSE /\ UNCHANGED announcements
       ELSE
          /\ notified' = TRUE
          /\ dismissed' = IF speak THEN FALSE ELSE dismissed
          /\ announcements' = IF speak /\ announcements < 9 THEN announcements + 1 ELSE announcements

Reception ==
    /\ now < MaxTime
    /\ ~ownGround
    /\ now' = now + 1
    /\ \E onStation, closing \in BOOLEAN :
       \E s \in States, a \in BOOLEAN, os \in 0..MaxTime, df \in 0..BreakFixes, cf \in 0..ClosingFixes :
         /\ Observe(onStation, closing, s, a, os, df, cf)
         /\ state' = s /\ anchored' = a /\ onSince' = os /\ driftFixes' = df /\ closingFixes' = cf
         /\ closingRun' = IF closing THEN (IF closingRun < 9 THEN closingRun + 1 ELSE 9) ELSE 0
         /\ Grade(s)
         /\ allClosing' = (allClosing /\ closing)
    /\ UNCHANGED <<ownGround, liftoffAt>>

\* Tracker::observe_own: on the ground every membership is forgotten
Land ==
    /\ ~ownGround /\ now < MaxTime
    /\ ownGround' = TRUE /\ now' = now + 1
    /\ anchored' = FALSE /\ state' = "None" /\ onSince' = 0 /\ driftFixes' = 0 /\ closingFixes' = 0
    /\ closingRun' = 0 /\ allClosing' = FALSE
    /\ UNCHANGED <<notified, dismissed, announcements, liftoffAt>>

TakeOff ==
    /\ ownGround /\ now < MaxTime
    /\ ownGround' = FALSE /\ now' = now + 1 /\ liftoffAt' = now + 1
    /\ UNCHANGED <<anchored, state, onSince, driftFixes, closingFixes, notified, dismissed,
                   announcements, closingRun, allClosing>>

Dismiss ==
    /\ notified /\ ~dismissed
    /\ dismissed' = TRUE
    /\ UNCHANGED <<now, anchored, state, onSince, driftFixes, closingFixes, notified,
                   announcements, closingRun, ownGround, liftoffAt, allClosing>>

Next == Reception \/ Land \/ TakeOff \/ Dismiss

Spec == Init /\ [][Next]_vars

\* README, Formation: a member closing on kClosingFixes receptions in a row is graded
\* like other traffic, so no member is closing on that many fixes
MemberNotClosing == state = "Together" => closingRun < ClosingFixes

\* README, Dismissal: a dismissed aircraft is announced again only by arriving again.
\* It never leaves the band here, so it is announced at most once per takeoff.
AnnouncedOnce == announcements <= 1
\* A target that closes on every reception and never leaves the band is announced once
SteadyCloserAnnouncedOnce == allClosing => announcements <= 1
=============================================================================
