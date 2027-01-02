----------------------- MODULE BearinglessEviction -----------------------
(* Full BearinglessTable (core/traffic/bearingless.cpp) fed by BravoService::fold
   (products/skyblip_go/services/bravo_fold.cpp) and aged out by TrafficService::tick.

   Three Mode S transponders at distinct altitude distances ("Near" < "Mid" < "Far")
   compete for a two-slot table (modelling a full 16-slot BearinglessTable).
   The UTC second can advance and fold a new reading (for example when peer_own
   advances traffic_now_s inside BravoService::tick after TrafficService::tick)
   before age_out sweeps expired slots. *)
EXTENDS Integers, FiniteSets

CONSTANTS ForgetS, MaxTime, RejectExpired, ReuseExpiredSlot

Aircraft == {"Near", "Mid", "Far"}
Rank(a) == CASE a = "Near" -> 0 [] a = "Mid" -> 1 [] OTHER -> 2
None == -1

VARIABLES now, slotAt,
          expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired

vars == <<now, slotAt, expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired>>

Init ==
    /\ now = 0
    /\ slotAt = [a \in Aircraft |-> None]
    /\ expiredAdmitted = FALSE
    /\ liveEvictedByExpired = FALSE
    /\ liveEvictedOverExpired = FALSE

Held == {a \in Aircraft : slotAt[a] # None}
Expired(t, at) == t - at > ForgetS

(* BearinglessTable::yields(a, b): TRUE when a loses to b (farther in altitude, or older). *)
Yields(a, aAt, b, bAt) ==
    IF Rank(a) # Rank(b) THEN Rank(a) > Rank(b)
    ELSE bAt > aAt

(* Worst held slot under yields (ties broken nondeterministically). *)
WorstHeld(inA, inAt) ==
    LET pool == Held
    IN {v \in pool : \A o \in pool : o = v \/ ~Yields(o, slotAt[o], v, slotAt[v])}

(* BearinglessTable::update(who, at, now) *)
Update(who, obsAt) ==
    IF RejectExpired /\ Expired(now, obsAt) THEN
        UNCHANGED <<slotAt, expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired>>
    ELSE IF who \in Held THEN
        IF slotAt[who] > obsAt THEN
            UNCHANGED <<slotAt, expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired>>
        ELSE
            /\ slotAt' = [slotAt EXCEPT ![who] = obsAt]
            /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
            /\ UNCHANGED <<liveEvictedByExpired, liveEvictedOverExpired>>
    ELSE IF Cardinality(Held) < 2 THEN
        /\ slotAt' = [slotAt EXCEPT ![who] = obsAt]
        /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
        /\ UNCHANGED <<liveEvictedByExpired, liveEvictedOverExpired>>
    ELSE
        LET expHeld == {a \in Held : Expired(now, slotAt[a])}
        IN IF ReuseExpiredSlot /\ expHeld # {} THEN
            \E v \in expHeld :
                /\ slotAt' = [slotAt EXCEPT ![v] = None, ![who] = obsAt]
                /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
                /\ UNCHANGED <<liveEvictedByExpired, liveEvictedOverExpired>>
        ELSE
            \E v \in WorstHeld(who, obsAt) :
                IF Yields(who, obsAt, v, slotAt[v]) THEN
                    /\ liveEvictedOverExpired' = (liveEvictedOverExpired \/ (~Expired(now, obsAt) /\ expHeld # {}))
                    /\ UNCHANGED <<slotAt, expiredAdmitted, liveEvictedByExpired>>
                ELSE
                    /\ slotAt' = [slotAt EXCEPT ![v] = None, ![who] = obsAt]
                    /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
                    /\ liveEvictedByExpired' =
                           (liveEvictedByExpired \/ (~Expired(now, slotAt[v]) /\ Expired(now, obsAt)))
                    /\ liveEvictedOverExpired' =
                           (liveEvictedOverExpired \/ (~Expired(now, slotAt[v]) /\ expHeld # {}))

PeerObservation(a) ==
    \E t \in 0..now :
        /\ Update(a, t)
        /\ UNCHANGED now

AgeOut ==
    /\ \E a \in Held : Expired(now, slotAt[a])
    /\ slotAt' = [a \in Aircraft |-> IF slotAt[a] # None /\ Expired(now, slotAt[a]) THEN None ELSE slotAt[a]]
    /\ UNCHANGED <<now, expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired>>

Tick ==
    /\ now < MaxTime
    /\ now' = now + 1
    /\ UNCHANGED <<slotAt, expiredAdmitted, liveEvictedByExpired, liveEvictedOverExpired>>

Next ==
    \/ \E a \in Aircraft : PeerObservation(a)
    \/ AgeOut
    \/ Tick

Spec == Init /\ [][Next]_vars

NoExpiredAdmitted == ~expiredAdmitted
LiveNeverEvictedByExpired == ~liveEvictedByExpired
LiveNeverEvictedOverExpired == ~liveEvictedOverExpired
=============================================================================
