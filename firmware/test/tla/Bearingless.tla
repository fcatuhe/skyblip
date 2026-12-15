------------------------------ MODULE Bearingless ------------------------------
(***************************************************************************)
(* A transponder Bravo hears with no position, from its altitude reply to  *)
(* the corner of the Go's radar: Transponders, PeerService and its         *)
(* BearinglessPacer on Bravo, the peer link, then BearinglessTable and     *)
(* rank_bearingless on the Go.                                             *)
(*                                                                         *)
(* One tick is a second. Bravo's passes run many times a second, so a tick *)
(* waits until Bravo has sent all it owes and the link has delivered it.   *)
(* Ages count ticks and stop one past Forget, which reads as no reading.   *)
(* Rules switches each rule the code keeps, so a configuration that drops *)
(* one shows which property it holds up.                                   *)
(***************************************************************************)
EXTENDS Integers, Sequences, FiniteSets

CONSTANTS Aircraft, Own, Adsb, Altitudes, Rules, Forget, Refresh, Settle, PlaceDelay

ASSUME Own \in Aircraft /\ Adsb \subseteq Aircraft \ {Own}
ASSUME PlaceDelay <= Settle

None == Forget + 1
Ages == 0..None
DefaultAlt == CHOOSE v \in Altitudes : TRUE
Up(age, ceiling) == IF age < ceiling THEN age + 1 ELSE ceiling

VARIABLES held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge, sinceSent,
          placedB, addressKnown, link, entry, placedG, heard

vars == <<held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge, sinceSent,
          placedB, addressKnown, link, entry, placedG, heard>>

Init ==
    /\ held = [a \in Aircraft |-> FALSE]
    /\ admitted = [a \in Aircraft |-> 0]
    /\ reading = [a \in Aircraft |-> None]
    /\ altitude = [a \in Aircraft |-> DefaultAlt]
    /\ newer = [a \in Aircraft |-> FALSE]
    /\ sent = [a \in Aircraft |-> FALSE]
    /\ sentAltitude = altitude
    /\ sentAge = [a \in Aircraft |-> None]
    /\ sinceSent = [a \in Aircraft |-> 0]
    /\ placedB = [a \in Aircraft |-> FALSE]
    /\ addressKnown \in BOOLEAN
    /\ link = <<>>
    /\ entry = [a \in Aircraft |-> None]
    /\ placedG = [a \in Aircraft |-> FALSE]
    /\ heard = [a \in Aircraft |-> None]

(* Transponders::hear: an altitude reply admits the address and is its newest reading *)
Hear(a, v) ==
    /\ held' = [held EXCEPT ![a] = TRUE]
    /\ admitted' = [admitted EXCEPT ![a] = IF held[a] THEN @ ELSE 0]
    /\ reading' = [reading EXCEPT ![a] = 0]
    /\ altitude' = [altitude EXCEPT ![a] = v]
    /\ newer' = [newer EXCEPT ![a] = TRUE]
    /\ heard' = [heard EXCEPT ![a] = 0]
    /\ UNCHANGED <<sent, sentAltitude, sentAge, sinceSent, placedB, addressKnown, link, entry,
                   placedG>>

(* An ADS-B aircraft's CPR pair places it on Bravo within PlaceDelay of its first frame *)
PlaceOnBravo(a) ==
    /\ a \in Adsb /\ held[a] /\ ~placedB[a]
    /\ placedB' = [placedB EXCEPT ![a] = TRUE]
    /\ UNCHANGED <<held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge,
                   sinceSent, addressKnown, link, entry, placedG, heard>>

(* Whatever the Go places, from Bravo's ADS-B, ADS-L, FLARM or the uplink, comes and goes *)
PlaceOnGo(a) ==
    /\ a # Own
    /\ placedG' = [placedG EXCEPT ![a] = ~@]
    /\ UNCHANGED <<held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge,
                   sinceSent, placedB, addressKnown, link, entry, heard>>

LearnAddress ==
    /\ ~addressKnown
    /\ addressKnown' = TRUE
    /\ entry' = IF "ownFilter" \in Rules THEN [entry EXCEPT ![Own] = None] ELSE entry
    /\ UNCHANGED <<held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge,
                   sinceSent, placedB, link, placedG, heard>>

(* PeerService::bearingless *)
Eligible(a) ==
    /\ held[a] /\ reading[a] <= Forget /\ ~placedB[a]
    /\ "ownFilter" \in Rules => (addressKnown /\ a # Own)
    /\ "settle" \in Rules => admitted[a] >= Settle

(* BearinglessPacer::owed: a new altitude a second after the last send, the same one once *)
(* the reading the Go holds is Refresh old, or Refresh after the send as first written    *)
Owed(a) ==
    \/ ~sent[a]
    \/ /\ newer[a]
       /\ IF altitude[a] # sentAltitude[a] THEN sinceSent[a] >= 1
          ELSE /\ "refresh" \in Rules
               /\ IF "refreshByReading" \in Rules THEN sentAge[a] >= Refresh
                  ELSE sinceSent[a] >= Refresh

Due(a) == "send" \in Rules /\ Eligible(a) /\ Owed(a)

Send(a) ==
    /\ Due(a)
    /\ link' = Append(link, [who |-> a, age |-> reading[a]])
    /\ sent' = [sent EXCEPT ![a] = TRUE]
    /\ sentAltitude' = [sentAltitude EXCEPT ![a] = altitude[a]]
    /\ sentAge' = [sentAge EXCEPT ![a] = reading[a]]
    /\ sinceSent' = [sinceSent EXCEPT ![a] = 0]
    /\ newer' = [newer EXCEPT ![a] = FALSE]
    /\ UNCHANGED <<held, admitted, reading, altitude, placedB, addressKnown, entry, placedG, heard>>

(* BravoService::fold, then BearinglessTable::update: the newer reading wins, ours is refused *)
Deliver ==
    /\ link # <<>>
    /\ LET frame == Head(link)
           a == frame.who
           refused == "ownFilter" \in Rules /\ addressKnown /\ a = Own
       IN entry' = IF refused \/ entry[a] < frame.age THEN entry
                   ELSE [entry EXCEPT ![a] = frame.age]
    /\ link' = Tail(link)
    /\ UNCHANGED <<held, admitted, reading, altitude, newer, sent, sentAltitude, sentAge,
                   sinceSent, placedB, addressKnown, placedG, heard>>

CaughtUp ==
    /\ link = <<>>
    /\ \A a \in Aircraft : ~Due(a)
    /\ \A a \in Adsb : (held[a] /\ admitted[a] >= PlaceDelay) => placedB[a]

(* A second: every age grows, Bravo frees a transponder whose reading is past Forget, *)
(* and the Go forgets an entry past Forget                                           *)
Tick ==
    /\ CaughtUp
    /\ LET aged == [a \in Aircraft |-> Up(reading[a], None)]
           gone(a) == aged[a] > Forget
       IN /\ reading' = aged
          /\ held' = [a \in Aircraft |-> held[a] /\ ~gone(a)]
          /\ placedB' = [a \in Aircraft |-> placedB[a] /\ ~gone(a)]
          /\ sent' = [a \in Aircraft |-> sent[a] /\ ~gone(a)]
          /\ newer' = [a \in Aircraft |-> newer[a] /\ ~gone(a)]
          /\ admitted' = [a \in Aircraft |-> IF gone(a) THEN 0 ELSE Up(admitted[a], Settle)]
          /\ sinceSent' = [a \in Aircraft |-> IF gone(a) THEN 0 ELSE Up(sinceSent[a], Refresh)]
          /\ sentAge' = [a \in Aircraft |-> IF gone(a) THEN None ELSE Up(sentAge[a], None)]
          /\ altitude' = [a \in Aircraft |-> IF gone(a) THEN DefaultAlt ELSE altitude[a]]
          /\ sentAltitude' = [a \in Aircraft |-> IF gone(a) THEN DefaultAlt ELSE sentAltitude[a]]
    /\ entry' = [a \in Aircraft |-> Up(entry[a], None)]
    /\ heard' = [a \in Aircraft |-> Up(heard[a], None)]
    /\ UNCHANGED <<addressKnown, link, placedG>>

Next ==
    \/ \E a \in Aircraft, v \in Altitudes : Hear(a, v)
    \/ \E a \in Aircraft : PlaceOnBravo(a) \/ PlaceOnGo(a) \/ Send(a)
    \/ LearnAddress
    \/ Deliver
    \/ Tick

Spec == Init /\ [][Next]_vars

(* rank_bearingless: what the corner and nearby show *)
Shown(a) ==
    /\ entry[a] <= Forget
    /\ "goDedup" \in Rules => ~placedG[a]

(* An aircraft the radar places never stands in the corner too *)
NeverTwice == \A a \in Aircraft : Shown(a) => ~placedG[a]

(* Our own transponder never stands in the corner *)
NeverOwn == ~Shown(Own)

(* The corner shows nothing Bravo has not heard within Forget *)
NeverStale == \A a \in Aircraft : Shown(a) => heard[a] <= Forget

(* An ADS-B aircraft about to be placed never flashes in the corner first *)
NoFlash == \A a \in Adsb : entry[a] = None

(* Once Bravo has settled on a transponder it cannot place, the corner shows it at the *)
(* end of every second for as long as Bravo holds a reading of it                      *)
ShownWhileHeard ==
    CaughtUp =>
        \A a \in Aircraft \ ({Own} \union Adsb) :
            (held[a] /\ addressKnown /\ admitted[a] >= Settle /\ ~placedG[a] /\
             reading[a] <= Forget) => Shown(a)

TypeOK ==
    /\ held \in [Aircraft -> BOOLEAN]
    /\ admitted \in [Aircraft -> 0..Settle]
    /\ reading \in [Aircraft -> Ages]
    /\ entry \in [Aircraft -> Ages]
    /\ heard \in [Aircraft -> Ages]
    /\ sinceSent \in [Aircraft -> 0..Refresh]
    /\ sentAge \in [Aircraft -> Ages]
    /\ Len(link) <= Cardinality(Aircraft)

=============================================================================
