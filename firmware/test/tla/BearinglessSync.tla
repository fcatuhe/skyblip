--------------------------- MODULE BearinglessSync ---------------------------
(***************************************************************************)
(* Bravo's BearinglessPacer against the Go's BearinglessTable, below the   *)
(* second: Transponders readings, PeerService::send_bearingless at passes  *)
(* that come at any time but at most PassMax quanta apart, the at_s that   *)
(* serve_bearingless computes with two truncations, BravoService::fold     *)
(* (which drops a frame while the Go cannot time or take it), and          *)
(* BearinglessTable::update, its newer check, its capacity and allocate.   *)
(* Q quanta make a second. Ages are in quanta, Go entries age in seconds.  *)
(***************************************************************************)
EXTENDS Integers, FiniteSets

CONSTANTS Aircraft, Altitudes, Q, ForgetS, RefreshS, Cap, PassMax, GoDrops, Evict, FixedHeights

ForgetQ == ForgetS * Q
None == ForgetQ + 1
NoEntry == [alt |-> 0, ago |-> -1]

VARIABLES held, age, alt, newer, sent, sentAlt, sentAge, sinceSent, phase, sincePass,
          entry, goTakes

vars == <<held, age, alt, newer, sent, sentAlt, sentAge, sinceSent, phase, sincePass,
          entry, goTakes>>

Cap1(x, c) == IF x < c THEN x + 1 ELSE c

Init ==
    /\ held = [a \in Aircraft |-> FALSE]
    /\ age = [a \in Aircraft |-> None]
    /\ alt \in [Aircraft -> Altitudes]
    /\ newer = [a \in Aircraft |-> FALSE]
    /\ sent = [a \in Aircraft |-> FALSE]
    /\ sentAlt = [a \in Aircraft |-> 0]
    /\ sentAge = [a \in Aircraft |-> None]
    /\ sinceSent = [a \in Aircraft |-> Q]
    /\ phase \in 0..(Q - 1)
    /\ sincePass = 0
    /\ entry = [a \in Aircraft |-> NoEntry]
    /\ goTakes = TRUE

Holds(a) == entry[a].ago >= 0

(* Transponders::hear with an altitude: at most one reading a quantum *)
Hear(a, v) ==
    /\ age[a] > 0
    /\ FixedHeights => v = alt[a]
    /\ held' = [held EXCEPT ![a] = TRUE]
    /\ age' = [age EXCEPT ![a] = 0]
    /\ alt' = [alt EXCEPT ![a] = v]
    /\ newer' = [newer EXCEPT ![a] = TRUE]
    /\ UNCHANGED <<sent, sentAlt, sentAge, sinceSent, phase, sincePass, entry, goTakes>>

(* PeerService::bearingless, with the settle, own and placed filters left to Bearingless.tla *)
Eligible(a) == held[a] /\ age[a] <= ForgetQ

(* BearinglessPacer::owed *)
Owed(a) ==
    \/ ~sent[a]
    \/ /\ newer[a]
       /\ IF alt[a] # sentAlt[a] THEN sinceSent[a] >= Q ELSE sentAge[a] >= RefreshS * Q

(* serve_bearingless: at_s = traffic_now_s - age_ms / 1000, kept as seconds before now's second *)
AgoOf(a) == age[a] \div Q

Count == Cardinality({b \in Aircraft : Holds(b)})

(* BearinglessTable::allocate: a free slot, else the oldest at_s (largest ago), or by height *)
Victims(a, v, ago) ==
    IF Evict = "oldest"
    THEN {b \in Aircraft : Holds(b) /\ \A c \in Aircraft : Holds(c) => entry[c].ago <= entry[b].ago}
    ELSE LET far(b) == IF b = a THEN v ELSE entry[b].alt
             old(b) == IF b = a THEN ago ELSE entry[b].ago
             pool == {b \in Aircraft : Holds(b)} \union {a}
             farthest == {b \in pool : \A c \in pool : far(c) <= far(b)}
         IN {b \in farthest : \A c \in farthest : old(c) <= old(b)}

Update(a, v, ago) ==
    IF Holds(a) THEN
        IF entry[a].ago < ago THEN entry ELSE [entry EXCEPT ![a] = [alt |-> v, ago |-> ago]]
    ELSE IF Count < Cap THEN [entry EXCEPT ![a] = [alt |-> v, ago |-> ago]]
    ELSE {[entry EXCEPT ![b] = NoEntry, ![a] = IF b = a THEN NoEntry
                                                  ELSE [alt |-> v, ago |-> ago]]
          : b \in Victims(a, v, ago)}

Send(a) ==
    /\ Eligible(a) /\ Owed(a)
    /\ sent' = [sent EXCEPT ![a] = TRUE]
    /\ sentAlt' = [sentAlt EXCEPT ![a] = alt[a]]
    /\ sentAge' = [sentAge EXCEPT ![a] = age[a]]
    /\ sinceSent' = [sinceSent EXCEPT ![a] = 0]
    /\ newer' = [newer EXCEPT ![a] = FALSE]
    /\ sincePass' = 0
    /\ IF ~goTakes THEN entry' = entry
       ELSE IF Holds(a) \/ Count < Cap THEN entry' = Update(a, alt[a], AgoOf(a))
       ELSE entry' \in Update(a, alt[a], AgoOf(a))
    /\ UNCHANGED <<held, age, alt, phase, goTakes>>

(* The Go loses its time or its link to Bravo goes back to Down, and back *)
GoGate ==
    /\ GoDrops
    /\ goTakes' = ~goTakes
    /\ UNCHANGED <<held, age, alt, newer, sent, sentAlt, sentAge, sinceSent, phase, sincePass,
                   entry>>

(* Bravo's passes come at most PassMax quanta apart while it owes a frame *)
Tick ==
    /\ (\E a \in Aircraft : Eligible(a) /\ Owed(a)) => sincePass < PassMax
    /\ phase' = (phase + 1) % Q
    /\ sincePass' = Cap1(sincePass, PassMax)
    /\ LET aged == [a \in Aircraft |-> Cap1(age[a], None)]
       IN /\ age' = aged
          /\ held' = [a \in Aircraft |-> held[a] /\ aged[a] <= ForgetQ]
    /\ sentAge' = [a \in Aircraft |-> Cap1(sentAge[a], None)]
    /\ sinceSent' = [a \in Aircraft |-> Cap1(sinceSent[a], Q)]
    /\ entry' = IF phase' # 0 THEN entry
                ELSE [a \in Aircraft |->
                        IF ~Holds(a) THEN NoEntry
                        ELSE IF entry[a].ago + 1 > ForgetS THEN NoEntry
                        ELSE [alt |-> entry[a].alt, ago |-> entry[a].ago + 1]]
    /\ UNCHANGED <<alt, newer, sent, sentAlt, goTakes>>

Next ==
    \/ \E a \in Aircraft, v \in Altitudes : Hear(a, v)
    \/ \E a \in Aircraft : Send(a)
    \/ GoGate
    \/ Tick

Spec == Init /\ [][Next]_vars

(* The pacer's belief: while Bravo holds the reading it last sent, less than ForgetS - 1 *)
(* old, the Go holds that same altitude                                                   *)
GoHoldsSent ==
    \A a \in Aircraft :
        (sent[a] /\ held[a] /\ sentAge[a] < (ForgetS - 1) * Q) =>
            Holds(a) /\ entry[a].alt = sentAlt[a]

(* The closest in height of Bravo's fresh transponders stands on the Go *)
Lowest == CHOOSE v \in Altitudes : \A w \in Altitudes : v <= w
ClosestHeld ==
    \A a \in Aircraft :
        (sent[a] /\ held[a] /\ sentAlt[a] = Lowest /\ sentAge[a] < (ForgetS - 1) * Q) =>
            Holds(a) \/ Cardinality({b \in Aircraft : Holds(b) /\ entry[b].alt = Lowest}) >= Cap

=============================================================================
