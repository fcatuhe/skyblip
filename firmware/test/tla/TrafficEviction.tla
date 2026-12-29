-------------------------- MODULE TrafficEviction --------------------------
(* Full TrafficTable (core/traffic/table.cpp) fed by adsb::Assembly and
   AdsbService::fold (products/skyblip_bravo/services/adsb.cpp) and by
   BravoService::fold (products/skyblip_go/services/bravo_fold.cpp).

   Two airborne aircraft compete for a single table slot (modelling a full
   48-target table): "Near" is closer than "Far". TrafficTable forgets an
   airborne aircraft after TableForget seconds, while adsb::Assembly keeps a
   position for AssemblyForget (> TableForget) seconds so non-position ADS-B
   messages (Velocity, Identification, OperationalStatus) still observe the
   last decoded position. *)
EXTENDS Integers, TLC

CONSTANTS TableForget, AssemblyForget, MaxTime, WeightExpired, FilterFold

Aircraft == {"Near", "Far"}
None == "None"

VARIABLES now, asmValid, asmAt,
          slotWho, slotAt,
          liveEvictedByExpired, expiredAdmitted

vars == <<now, asmValid, asmAt, slotWho, slotAt, liveEvictedByExpired, expiredAdmitted>>

Init ==
    /\ now = 0
    /\ asmValid = [a \in Aircraft |-> FALSE]
    /\ asmAt = [a \in Aircraft |-> 0]
    /\ slotWho = None
    /\ slotAt = 0
    /\ liveEvictedByExpired = FALSE
    /\ expiredAdmitted = FALSE

Expired(t, at) == t - at > TableForget

(* TrafficTable::allocate_slot + matters_less(existing, incoming): TRUE when existing loses. *)
ExistingLoses(exWho, exAt, inWho, inAt) ==
    LET exExp == Expired(now, exAt)
        inExp == Expired(now, inAt)
    IN IF WeightExpired /\ ~exExp /\ inExp THEN FALSE
       ELSE IF exWho # inWho THEN exWho = "Far"
       ELSE (now - exAt) > (now - inAt)

(* TrafficTable::update(who, obsAt, now) *)
TableUpdate(who, obsAt) ==
    IF slotWho = who THEN
        IF obsAt >= slotAt THEN
            /\ slotAt' = obsAt
            /\ UNCHANGED <<slotWho, liveEvictedByExpired, expiredAdmitted>>
        ELSE
            UNCHANGED <<slotWho, slotAt, liveEvictedByExpired, expiredAdmitted>>
    ELSE IF slotWho = None THEN
        /\ slotWho' = who /\ slotAt' = obsAt
        /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
        /\ UNCHANGED liveEvictedByExpired
    ELSE IF ExistingLoses(slotWho, slotAt, who, obsAt) THEN
        /\ liveEvictedByExpired' =
               (liveEvictedByExpired \/ (~Expired(now, slotAt) /\ Expired(now, obsAt)))
        /\ expiredAdmitted' = (expiredAdmitted \/ Expired(now, obsAt))
        /\ slotWho' = who /\ slotAt' = obsAt
    ELSE
        UNCHANGED <<slotWho, slotAt, liveEvictedByExpired, expiredAdmitted>>

(* ADS-B position pair updates Assembly at now and feeds TrafficTable::update. *)
AdsbPosition(a) ==
    /\ asmValid' = [asmValid EXCEPT ![a] = TRUE]
    /\ asmAt' = [asmAt EXCEPT ![a] = now]
    /\ TableUpdate(a, now)
    /\ UNCHANGED now

(* Non-position ADS-B frame (Velocity, Identification, OperationalStatus) observes
   Assembly's held position at asmAt[a] and feeds TrafficTable::update unless filtered. *)
AdsbOther(a) ==
    /\ asmValid[a]
    /\ IF FilterFold /\ Expired(now, asmAt[a]) THEN
          UNCHANGED <<slotWho, slotAt, liveEvictedByExpired, expiredAdmitted>>
       ELSE
          TableUpdate(a, asmAt[a])
    /\ UNCHANGED <<now, asmValid, asmAt>>

(* Bravo->Go peer link delivers a delayed observation dated t <= now. *)
PeerDelayed(a) ==
    \E t \in 0..now :
        /\ IF FilterFold /\ Expired(now, t) THEN
              UNCHANGED <<slotWho, slotAt, liveEvictedByExpired, expiredAdmitted>>
           ELSE
              TableUpdate(a, t)
        /\ UNCHANGED <<now, asmValid, asmAt>>

(* Direct TrafficTable::update with an already-expired observation (checks weight ordering). *)
TableUpdateStale(a) ==
    \E t \in 0..now :
        /\ Expired(now, t)
        /\ TableUpdate(a, t)
        /\ UNCHANGED <<now, asmValid, asmAt>>

(* Second advances: TrafficTable::age_out and Assembly::age_out run. *)
Tick ==
    /\ now < MaxTime
    /\ LET t == now + 1
       IN /\ now' = t
          /\ asmValid' = [a \in Aircraft |-> asmValid[a] /\ (t - asmAt[a] <= AssemblyForget)]
          /\ IF slotWho # None /\ t - slotAt > TableForget THEN
                /\ slotWho' = None /\ slotAt' = 0
             ELSE
                UNCHANGED <<slotWho, slotAt>>
    /\ UNCHANGED <<asmAt, liveEvictedByExpired, expiredAdmitted>>

Next ==
    \/ \E a \in Aircraft : AdsbPosition(a) \/ AdsbOther(a) \/ PeerDelayed(a)
    \/ Tick

NextWithStale ==
    Next \/ \E a \in Aircraft : TableUpdateStale(a)

Spec == Init /\ [][Next]_vars
SpecWithStale == Init /\ [][NextWithStale]_vars

LiveNeverEvictedByExpired == ~liveEvictedByExpired
NoExpiredAdmitted == ~expiredAdmitted
=============================================================================
