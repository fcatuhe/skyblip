--------------------------- MODULE AircraftNotices ---------------------------
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS Rules, Max, Addresses, Calls, Flarms

Unset == 0
NoCall == ""
Addr == {Unset} \cup Addresses
Call == {NoCall} \cup Calls
Flarm == {Unset} \cup Flarms
Ids == 1..(Max + 2)
NoTx == [adsb |-> Unset, call |-> NoCall]
Heard == [adsb : Addresses, call : Call]
Closed == [kind |-> "none", tx |-> NoTx, flarm |-> Unset]
Nothing == [verb |-> "none", index |-> 0]
Blank == [verb |-> "none", replaced |-> <<>>]

VARIABLES list, order, tx, fl, notice, shown, glass, last

vars == <<list, order, tx, fl, notice, shown, glass, last>>

IdsOf(l) == {l[i].id : i \in 1..Len(l)}
Fresh(l) == CHOOSE id \in Ids \ IdsOf(l) : \A o \in Ids \ IdsOf(l) : id <= o
Remove(s, i) == [j \in 1..(Len(s) - 1) |-> IF j < i THEN s[j] ELSE s[j + 1]]
Position(o, i) == CHOOSE k \in 1..Len(o) : o[k] = i
UseFirst(o, i) == <<i>> \o Remove(o, Position(o, i))
Name(a) ==
    CASE a.call # NoCall -> <<"call", a.call>>
      [] a.adsb # Unset -> <<"adsb", a.adsb>>
      [] a.flarm # Unset -> <<"flarm", a.flarm>>
      [] OTHER -> <<"new", 0>>
Taken(l, a, except) == a # Unset /\ \E j \in 1..Len(l) : j # except /\ l[j].adsb = a
Unique(l) == \A i \in 1..Len(l) : ~Taken(l, l[i].adsb, i)
Flown == list[order[1]]
WithAddress(a) == {i \in 1..Len(list) : list[i].adsb = a}
WithFlarm(f) == {i \in 1..Len(list) : list[i].flarm = f}

Oldest == IF "oldest" \in Rules THEN order[Len(order)] ELSE 1

AddOrReplace ==
    IF Len(list) < Max THEN [verb |-> "add", index |-> 0]
    ELSE IF "replace" \in Rules THEN [verb |-> "replace", index |-> Oldest]
    ELSE Nothing

CallsignFits(h) == "callsign" \notin Rules \/ Flown.call = NoCall \/ Flown.call = h.call

TxOffer(h) ==
    CASE h.adsb = Flown.adsb -> Nothing
      [] "switch" \notin Rules -> [verb |-> "set", index |-> order[1]]
      [] WithAddress(h.adsb) # {} ->
             [verb |-> "use", index |-> CHOOSE i \in WithAddress(h.adsb) : TRUE]
      [] Flown.adsb = Unset /\ CallsignFits(h) -> [verb |-> "set", index |-> order[1]]
      [] OTHER -> AddOrReplace

FlarmOffer(f) ==
    CASE f = Flown.flarm -> Nothing
      [] "switch" \notin Rules -> [verb |-> "set", index |-> order[1]]
      [] "transponder" \in Rules /\ tx # NoTx ->
             IF tx.adsb = Flown.adsb /\ Flown.flarm = Unset
             THEN [verb |-> "set", index |-> order[1]] ELSE Nothing
      [] Cardinality(WithFlarm(f)) = 1 ->
             [verb |-> "use", index |-> CHOOSE i \in WithFlarm(f) : TRUE]
      [] Flown.flarm = Unset -> [verb |-> "set", index |-> order[1]]
      [] Cardinality(WithFlarm(f)) > 1 -> Nothing
      [] OTHER -> AddOrReplace

Offer ==
    CASE notice.kind = "tx" -> TxOffer(notice.tx)
      [] notice.kind = "flarm" -> FlarmOffer(notice.flarm)
      [] OTHER -> Nothing

Shown(o) == [verb |-> o.verb, replaced |-> IF o.verb = "replace" THEN Name(list[o.index]) ELSE <<>>]

HeardAircraft(id) ==
    IF notice.kind = "tx"
    THEN [id |-> id, adsb |-> notice.tx.adsb, call |-> notice.tx.call, flarm |-> Unset]
    ELSE [id |-> id, adsb |-> Unset, call |-> NoCall, flarm |-> notice.flarm]

Adopted(a) ==
    IF notice.kind = "tx"
    THEN [a EXCEPT !.adsb = notice.tx.adsb,
                   !.call = IF notice.tx.call # NoCall THEN notice.tx.call
                            ELSE IF notice.tx.adsb # a.adsb THEN NoCall ELSE a.call]
    ELSE [a EXCEPT !.flarm = notice.flarm]

Taking(o) ==
    LET h == HeardAircraft(Fresh(list)) IN
    CASE o.verb = "use" -> <<list, UseFirst(order, o.index)>>
      [] o.verb = "set" -> <<[list EXCEPT ![order[1]] = Adopted(list[order[1]])], order>>
      [] o.verb = "add" -> <<Append(list, h), <<Len(list) + 1>> \o order>>
      [] o.verb = "replace" -> <<[list EXCEPT ![o.index] = h], UseFirst(order, o.index)>>
      [] OTHER -> <<list, order>>

Init ==
    /\ \E a \in Addr, c \in Call, f \in Flarm :
           list = <<[id |-> 1, adsb |-> a, call |-> c, flarm |-> f]>>
    /\ order = <<1>>
    /\ tx = NoTx /\ fl = Unset
    /\ notice = Closed /\ shown = {} /\ glass = Blank /\ last = {}

-----------------------------------------------------------------------------

Hear ==
    /\ \E h \in Heard \cup {NoTx} : tx' = h /\ h # tx
    /\ last' = {}
    /\ UNCHANGED <<list, order, fl, notice, shown, glass>>

HearFlarm ==
    /\ \E f \in Flarm : fl' = f /\ f # fl
    /\ last' = {}
    /\ UNCHANGED <<list, order, tx, notice, shown, glass>>

Others(l, o) ==
    /\ Unique(l)
    /\ list' = l /\ order' = o
    /\ last' = {}
    /\ UNCHANGED <<tx, fl, notice, shown, glass>>

BriefingUse == \E i \in 1..Len(list) \ {order[1]} : Others(list, UseFirst(order, i))

BriefingAdd ==
    /\ Len(list) < Max
    /\ \E a \in Addr, c \in Call, f \in Flarm :
           Others(Append(list, [id |-> Fresh(list), adsb |-> a, call |-> c, flarm |-> f]),
                  Append(order, Len(list) + 1))

BriefingDelete ==
    /\ Len(list) > 1
    /\ \E i \in 1..Len(list) :
           LET kept == Remove(order, Position(order, i))
           IN  Others(Remove(list, i),
                      [k \in 1..Len(kept) |-> IF kept[k] > i THEN kept[k] - 1 ELSE kept[k]])

Open ==
    /\ notice = Closed
    /\ \/ /\ "tx" \notin shown /\ tx # NoTx
          /\ TxOffer(tx) # Nothing
          /\ notice' = [Closed EXCEPT !.kind = "tx", !.tx = tx] /\ shown' = shown \cup {"tx"}
       \/ /\ "flarm" \notin shown /\ fl # Unset
          /\ FlarmOffer(fl) # Nothing
          /\ notice' = [Closed EXCEPT !.kind = "flarm", !.flarm = fl]
          /\ shown' = shown \cup {"flarm"}
    /\ glass' = Blank /\ last' = {}
    /\ UNCHANGED <<list, order, tx, fl>>

Render ==
    /\ notice # Closed
    /\ glass' = Shown(Offer) /\ glass' # glass
    /\ last' = {}
    /\ UNCHANGED <<list, order, tx, fl, notice, shown>>

Gone ==
    /\ notice # Closed
    /\ \/ notice.kind = "tx" /\ (tx # notice.tx \/ TxOffer(notice.tx) = Nothing)
       \/ notice.kind = "flarm" /\ (fl # notice.flarm \/ FlarmOffer(notice.flarm) = Nothing)
    /\ notice' = Closed /\ glass' = Blank /\ last' = {}
    /\ UNCHANGED <<list, order, tx, fl, shown>>

Press ==
    /\ notice # Closed /\ glass # Blank
    /\ notice.kind = "tx" => tx = notice.tx
    /\ notice.kind = "flarm" => fl = notice.flarm
    /\ LET o == Offer
           next == Taking(o)
       IN  IF "onglass" \in Rules /\ Shown(o) # glass
           THEN /\ glass' = Blank /\ last' = {}
                /\ UNCHANGED <<list, order, notice>>
           ELSE /\ IF o # Nothing /\ Unique(next[1])
                   THEN /\ list' = next[1] /\ order' = next[2]
                        /\ last' = {[kind |-> notice.kind, verb |-> o.verb, glass |-> glass,
                                     replaced |-> Shown(o).replaced,
                                     heard |-> tx, before |-> list, used |-> order[1],
                                     after |-> next[1], using |-> next[2][1]]}
                   ELSE UNCHANGED <<list, order>> /\ last' = {}
                /\ notice' = Closed /\ glass' = Blank
    /\ UNCHANGED <<tx, fl, shown>>

Dismiss ==
    /\ notice # Closed
    /\ notice' = Closed /\ glass' = Blank /\ last' = {}
    /\ UNCHANGED <<list, order, tx, fl, shown>>

Next ==
    \/ Hear \/ HearFlarm \/ BriefingUse \/ BriefingAdd \/ BriefingDelete
    \/ Open \/ Render \/ Gone \/ Press \/ Dismiss

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------

InUseExists ==
    /\ Len(list) \in 1..Max
    /\ Len(order) = Len(list)
    /\ \A i \in 1..Len(list) : \E k \in 1..Len(order) : order[k] = i

AddressesUnique == Unique(list)

NoticeNeverOverwrites ==
    \A d \in last :
        \A i \in 1..Len(d.before), j \in 1..Len(d.after) :
            d.before[i].id = d.after[j].id =>
                /\ d.before[i].adsb # Unset => d.after[j].adsb = d.before[i].adsb
                /\ d.before[i].call # NoCall => d.after[j].call = d.before[i].call
                /\ d.before[i].flarm # Unset => d.after[j].flarm = d.before[i].flarm

ReplaceSparesInUse ==
    \A d \in last : d.verb = "replace" => d.after[d.used].id = d.before[d.used].id

TransponderDecides ==
    \A d \in last : d.kind = "flarm" /\ d.heard # NoTx => d.before[d.used].id = d.after[d.using].id

NoticeDoesWhatItSays ==
    \A d \in last : d.verb = d.glass.verb /\ d.replaced = d.glass.replaced

FullIsNoDeadEnd ==
    notice.kind = "tx" /\ notice.tx = tx /\ notice.tx.adsb # Flown.adsb
        => TxOffer(notice.tx) # Nothing

=============================================================================
