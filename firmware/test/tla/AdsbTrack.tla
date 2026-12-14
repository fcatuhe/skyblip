---------------------------- MODULE AdsbTrack ----------------------------
(* One aircraft's position track in adsb::Assembly (protocols/adsb/assembly.cpp):
   fold_position, confirm, pairs, expire. Positions are abstracted to classes:
     "T" the true position
     "N" a ghost within the jump ceiling of T
     "F" a ghost past the jump ceiling of T but inside half a CPR zone, so a
         genuine frame decoded locally against it lands on T
     "V" a ghost past half a zone: a genuine frame decoded against it lands on V
   A half is Genuine or Corrupt (a frame that passed parity with a wrong CPR, or
   a second aircraft under the same address). Time runs in 5 s ticks: the
   airborne pair window is 2 ticks, the jump window 6, the position age 24. *)
EXTENDS Naturals, TLC

CONSTANTS MaxTime, MaxCorrupt, PairTicks, JumpTicks, PositionTicks, Fixed
\* Fixed: an unconfirmed track whose confirming pair is refused for a jump is dropped

Positions == {"T", "N", "F", "V"}
Parities == {"even", "odd"}
Other(p) == IF p = "even" THEN "odd" ELSE "even"

VARIABLES now, half, posValid, confirmed, pos, posAt, corruptions, honestPairsSince

vars == <<now, half, posValid, confirmed, pos, posAt, corruptions, honestPairsSince>>

NoHalf == [held |-> FALSE, at |-> 0, genuine |-> TRUE, founding |-> FALSE]

Init ==
    /\ now = 0
    /\ half = [p \in Parities |-> NoHalf]
    /\ posValid = FALSE
    /\ confirmed = FALSE
    /\ pos = "T"
    /\ posAt = 0
    /\ corruptions = 0
    /\ honestPairsSince = 0

Pairs(newest, other) == other.held /\ newest.at - other.at <= PairTicks

\* cpr_local of a half against a reference position
LocalOf(genuine, ref) ==
    IF genuine THEN (IF ref = "V" THEN {"V"} ELSE {"T"})
    ELSE {"F", "V"}   \* a corrupt single frame lands past the jump ceiling (a near one is undetectable by design)

\* cpr_global of a pair
GlobalOf(g1, g2) == IF g1 /\ g2 THEN {"T"} ELSE {"N", "F", "V"}

Far(a, b) == a # b /\ ~({a, b} = {"T", "N"})   \* distance past the jump ceiling

Tick ==
    /\ now < MaxTime
    /\ now' = now + 1
    \* expire(): a half past its pair window, a position past 120 s
    /\ half' = [p \in Parities |->
                  IF half[p].held /\ now + 1 - half[p].at > PairTicks
                  THEN [half[p] EXCEPT !.held = FALSE] ELSE half[p]]
    /\ IF posValid /\ now + 1 - posAt > PositionTicks
       THEN posValid' = FALSE /\ confirmed' = FALSE
       ELSE UNCHANGED <<posValid, confirmed>>
    /\ UNCHANGED <<pos, posAt, corruptions, honestPairsSince>>

Frame(p, genuine) ==
    /\ genuine \/ corruptions < MaxCorrupt
    /\ corruptions' = IF genuine THEN corruptions ELSE corruptions + 1
    /\ LET h == [held |-> TRUE, at |-> now, genuine |-> genuine, founding |-> FALSE]
           o == half[Other(p)]
           inWindow == posValid /\ now - posAt <= JumpTicks
       IN
       /\ honestPairsSince' =
              IF ~genuine THEN 0
              ELSE IF Pairs(h, o) /\ o.genuine /\ ~o.founding /\ honestPairsSince < 3 THEN honestPairsSince + 1 ELSE honestPairsSince
       /\ IF inWindow THEN
            \E local \in LocalOf(genuine, pos) :
              LET independent == Pairs(h, o) /\ ~o.founding
                  checks == ~confirmed /\ independent
              IN
              \E global \in (IF checks THEN GlobalOf(genuine, o.genuine) ELSE {"T"}) :
                LET agree == global = local
                    confirmed1 == IF checks THEN agree ELSE confirmed
                IN
                IF ~confirmed /\ checks /\ ~agree THEN
                    \* the track is dropped
                    /\ half' = [half EXCEPT ![p] = h]
                    /\ posValid' = FALSE
                    /\ confirmed' = confirmed1
                    /\ UNCHANGED <<pos, posAt>>
                ELSE IF Fixed /\ ~confirmed /\ checks /\ Far(pos, local) THEN
                    /\ half' = [half EXCEPT ![p] = h]
                    /\ posValid' = FALSE
                    /\ confirmed' = FALSE
                    /\ UNCHANGED <<pos, posAt>>
                ELSE IF Far(pos, local) THEN
                    \* the jump is refused, after confirm() has written confirmed
                    /\ half' = [half EXCEPT ![p] = h]
                    /\ confirmed' = IF ~confirmed THEN confirmed1 ELSE confirmed
                    /\ UNCHANGED <<posValid, pos, posAt>>
                ELSE
                    /\ half' = [half EXCEPT ![p] = h]
                    /\ confirmed' = IF ~confirmed THEN confirmed1 ELSE confirmed
                    /\ pos' = local
                    /\ posAt' = now
                    /\ UNCHANGED posValid
          ELSE IF Pairs(h, o) THEN
            \E global \in GlobalOf(genuine, o.genuine) :
              /\ half' = [half EXCEPT ![p] = [h EXCEPT !.founding = TRUE],
                                      ![Other(p)] = [o EXCEPT !.founding = TRUE]]
              /\ posValid' = TRUE
              /\ confirmed' = FALSE
              /\ pos' = global
              /\ posAt' = now
          ELSE
            /\ half' = [half EXCEPT ![p] = h]
            /\ UNCHANGED <<posValid, confirmed, pos, posAt>>
    /\ UNCHANGED now

Next == Tick \/ \E p \in Parities, g \in BOOLEAN : Frame(p, g)

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ posValid \in BOOLEAN /\ confirmed \in BOOLEAN /\ pos \in Positions
    /\ confirmed => posValid

\* A.1.7.10.2: a track is confirmed only where an independent pair lands
ConfirmedIsTrue == posValid /\ confirmed => pos = "T"

\* README: the track is dropped and the next frame founds a new one, so two honest
\* pairs after the last corrupt frame leave no ghost on the track
GhostCleared == honestPairsSince >= 2 => (posValid => pos = "T")
=============================================================================
