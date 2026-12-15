----------------------------- MODULE AboardHold -----------------------------
(* traffic::Aboard (core/traffic/aboard.h) as the Go's TrafficService drives it
   through OwnFlarm (products/skyblip_go/services/traffic.cpp), and Bravo's
   AdsbService through OwnTransponder: a frame heard on the ground calls hear(),
   each pass calls tick() on the ground and forget() in the air, then publishes
   held() on the ground only.
   Time is in passes and kept as capped ages, so the state space is finite.
   A level is an abstract step: Floor is loud_floor_dbm, Lead is lead_db, and a
   tracked emitter's level moves one step toward each sample, the /4 damping.
   A new emitter takes its first sample whole. *)
EXTENDS Integers, FiniteSets, TLC

CONSTANTS HearsPerPass, Keys, Tracked, Levels, Floor, Lead, HoldTicks, HoldSamples, MaxAge

VARIABLES ground, used, level, age, leaderKey, leadAge, samples, leading, held,
          published, groundAge, groundHears, hears, passed

vars == <<ground, used, level, age, leaderKey, leadAge, samples, leading, held,
          published, groundAge, groundHears, hears, passed>>

None == "none"
Cap(n, c) == IF n > c THEN c ELSE n

Init ==
    /\ ground = TRUE
    /\ used = [k \in Keys |-> FALSE] /\ level = [k \in Keys |-> 0] /\ age = [k \in Keys |-> 0]
    /\ leaderKey = None /\ leadAge = 0 /\ samples = 0 /\ leading = FALSE /\ held = FALSE
    /\ published = None /\ groundAge = HoldTicks
    /\ groundHears = [k \in Keys |-> 0] /\ hears = 0 /\ passed = FALSE

Live(k) == used[k] /\ age[k] <= MaxAge

Toward(from, to) == IF to > from THEN from + 1 ELSE IF to < from THEN from - 1 ELSE from

\* admit(): a free or stale slot, else the faintest live one
Victims ==
    LET live == {k \in Keys : Live(k)}
    IN IF Cardinality(live) < Tracked THEN {}
       ELSE {CHOOSE v \in live : \A o \in live : level[v] <= level[o]}

\* hear(key, level_valid, level, now) on a frame heard on the ground
Hear(k, valid, sample) ==
    /\ ground /\ hears < HearsPerPass
    /\ IF ~used[k] /\ ~valid THEN UNCHANGED <<used, level, age, samples>>
       ELSE IF ~used[k] THEN
            /\ used' = [o \in Keys |-> IF o = k THEN TRUE ELSE IF o \in Victims THEN FALSE ELSE used[o]]
            /\ level' = [level EXCEPT ![k] = sample]
            /\ age' = [age EXCEPT ![k] = 0]
            /\ samples' = IF leading /\ k = leaderKey THEN Cap(samples + 1, HoldSamples) ELSE samples
       ELSE /\ used' = used
            /\ level' = IF valid THEN [level EXCEPT ![k] = Toward(level[k], sample)] ELSE level
            /\ age' = [age EXCEPT ![k] = 0]
            /\ samples' = IF valid /\ leading /\ k = leaderKey
                            THEN Cap(samples + 1, HoldSamples) ELSE samples
    /\ groundHears' = IF valid THEN [groundHears EXCEPT ![k] = Cap(@ + 1, HoldSamples)] ELSE groundHears
    /\ hears' = hears + 1 /\ passed' = FALSE
    /\ UNCHANGED <<ground, leaderKey, leadAge, leading, held, published, groundAge>>

\* leader(): the loudest live emitter, over the floor, clear of the runner-up by the lead
Leader(u, a) ==
    LET live == {k \in Keys : u[k] /\ a[k] <= MaxAge}
    IN IF live = {} THEN None
       ELSE LET top == CHOOSE k \in live : \A o \in live : level[o] <= level[k]
            IN IF level[top] < Floor THEN None
               ELSE IF \E o \in live \ {top} : level[top] - level[o] < Lead THEN None
               ELSE top

\* one pass: time moves on, then tick() on the ground or forget() in the air
Pass(toGround) ==
    /\ ground' = toGround
    /\ hears' = 0 /\ passed' = TRUE
    /\ LET a == [k \in Keys |-> Cap(age[k] + 1, MaxAge + 1)] IN
       /\ groundAge' = IF toGround /\ ~ground THEN 0 ELSE Cap(groundAge + 1, HoldTicks)
       /\ IF toGround THEN
            LET u == [k \in Keys |-> used[k] /\ a[k] <= MaxAge]
                top == Leader(u, a)
                restart == top # None /\ (~leading \/ top # leaderKey)
                la == IF restart THEN 0 ELSE Cap(leadAge + 1, HoldTicks)
                count == IF restart THEN 0 ELSE samples
                h == top # None /\ la >= HoldTicks /\ count >= HoldSamples
            IN /\ used' = u
               /\ age' = [k \in Keys |-> IF u[k] THEN a[k] ELSE 0]
               /\ level' = [k \in Keys |-> IF u[k] THEN level[k] ELSE 0]
               /\ leading' = (top # None)
               /\ leaderKey' = IF top # None THEN top ELSE None
               /\ leadAge' = IF top # None THEN la ELSE 0
               /\ samples' = IF top # None THEN count ELSE 0
               /\ held' = h
               /\ published' = IF h /\ u[top] THEN top ELSE None
               /\ groundHears' = IF ~ground THEN [k \in Keys |-> 0] ELSE groundHears
          ELSE
            /\ used' = [k \in Keys |-> FALSE]
            /\ age' = [k \in Keys |-> 0]
            /\ level' = [k \in Keys |-> 0]
            /\ leading' = FALSE /\ leaderKey' = None /\ leadAge' = 0 /\ samples' = 0 /\ held' = FALSE
            /\ published' = None
            /\ groundHears' = [k \in Keys |-> 0]

Next ==
    \/ \E k \in Keys, valid \in BOOLEAN, s \in Levels : Hear(k, valid, s)
    \/ \E g \in BOOLEAN : Pass(g)

Spec == Init /\ [][Next]_vars

\* a unit names what is aboard only after the hold and its readings, all on the
\* ground since the last landing
NamedOnlyAfterGroundHold ==
    published # None =>
        /\ ground
        /\ groundAge >= HoldTicks
        /\ groundHears[published] >= HoldSamples

\* what is named, as the pass names it, leads every other live emitter by the lead
NamedLeads ==
    passed /\ published # None =>
        /\ level[published] >= Floor
        /\ \A o \in Keys \ {published} : Live(o) => level[published] - level[o] >= Lead
=============================================================================
