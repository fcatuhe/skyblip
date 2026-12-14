---------------------------- MODULE AircraftSets ----------------------------
EXTENDS Naturals, Sequences

CONSTANTS Rules, Ops, Max, Addresses

NoRevision == <<>>
Unset == 0
Addr == {Unset} \cup Addresses
Ids == 1..(Max + 1)

VARIABLES list, order, phase, seen, wire, staged, last

vars == <<list, order, phase, seen, wire, staged, last>>

Content(l) == [i \in 1..Len(l) |-> l[i].adsb]
Revision(l, o) == <<Content(l), o>>
IdsOf(l) == {l[i].id : i \in 1..Len(l)}
Fresh(l) == CHOOSE id \in Ids \ IdsOf(l) : \A o \in Ids \ IdsOf(l) : id <= o
Remove(s, i) == [j \in 1..(Len(s) - 1) |-> IF j < i THEN s[j] ELSE s[j + 1]]
Position(o, i) == CHOOSE k \in 1..Len(o) : o[k] = i
Taken(l, a, except) == a # Unset /\ \E j \in 1..Len(l) : j # except /\ l[j].adsb = a

UseFirst(o, i) == <<i>> \o Remove(o, Position(o, i))
OrderAfterDelete(o, i) ==
    LET kept == Remove(o, Position(o, i))
    IN  [k \in 1..Len(kept) |-> IF kept[k] > i /\ "shift" \in Rules THEN kept[k] - 1 ELSE kept[k]]
Added(l, o, a, inUse) ==
    <<Append(l, [id |-> Fresh(l), adsb |-> a]),
      IF inUse THEN <<Len(l) + 1>> \o o ELSE Append(o, Len(l) + 1)>>
Replaced(l, o, a) ==
    LET i == o[Len(o)] IN <<[l EXCEPT ![i] = [id |-> Fresh(l), adsb |-> a]], UseFirst(o, i)>>

Target(m, o) ==
    CASE m.op \in {"use", "edit", "delete"} -> m.i
      [] m.op = "legacy" -> o[1]
      [] OTHER -> 0

Verdict(m, l, o) ==
    CASE m.rev # NoRevision /\ "revision" \in Rules /\ m.rev # Revision(l, o) -> "changed"
      [] m.op \in {"use", "edit", "delete"} /\ m.i > Len(l) -> "range"
      [] m.op = "delete" /\ Len(l) = 1 -> "range"
      [] m.op \in {"add", "adduse"} /\ Len(l) = Max -> "full"
      [] m.op = "adduse" /\ m.i # Len(l) + 1 -> "invalid"
      [] "taken" \in Rules /\ m.op \in {"edit", "legacy", "add", "adduse"}
             /\ Taken(l, m.a, Target(m, o)) -> "taken"
      [] OTHER -> "ok"

Apply(m, l, o) ==
    CASE m.op = "use" -> <<l, UseFirst(o, m.i)>>
      [] m.op = "edit" -> <<[l EXCEPT ![m.i].adsb = m.a], o>>
      [] m.op = "legacy" -> <<[l EXCEPT ![o[1]].adsb = m.a], o>>
      [] m.op = "add" -> Added(l, o, m.a, FALSE)
      [] m.op = "adduse" -> Added(l, o, m.a, TRUE)
      [] m.op = "delete" -> <<Remove(l, m.i), OrderAfterDelete(o, m.i)>>

Describe(m, l, o) ==
    LET after == Apply(m, l, o) IN
    CASE m.op = "use" -> {<<"use", l[m.i].adsb>>}
      [] m.op = "edit" -> {<<"edit", m.a>>}
      [] m.op = "legacy" -> IF m.a = l[o[1]].adsb THEN {} ELSE {<<"edit", m.a>>}
      [] m.op = "add" -> {<<"new", m.a>>}
      [] m.op = "adduse" -> {<<"new", m.a>>, <<"use", m.a>>}
      [] m.op = "delete" ->
             {<<"delete", l[m.i].adsb>>}
             \cup (IF m.i = o[1] /\ "nameuse" \in Rules
                   THEN {<<"use", after[1][after[2][1]].adsb>>} ELSE {})

Effects(b, a) ==
    LET At(l, id) == l[CHOOSE i \in 1..Len(l) : l[i].id = id].adsb
        bl == b[1] al == a[1]
    IN  {<<"delete", At(bl, id)>> : id \in IdsOf(bl) \ IdsOf(al)}
        \cup {<<"new", At(al, id)>> : id \in IdsOf(al) \ IdsOf(bl)}
        \cup {<<"edit", At(al, id)>> :
                 id \in {k \in IdsOf(al) \cap IdsOf(bl) : At(bl, k) # At(al, k)}}
        \cup (IF al[a[2][1]].id # bl[b[2][1]].id THEN {<<"use", al[a[2][1]].adsb>>} ELSE {})

Init ==
    /\ \E a \in Addr : list = <<[id |-> 1, adsb |-> a]>>
    /\ order = <<1>>
    /\ phase = "ready" /\ seen = Revision(list, order)
    /\ wire = {} /\ staged = {} /\ last = {}

-----------------------------------------------------------------------------

GoChange(next) ==
    /\ staged = {}
    /\ list' = next[1] /\ order' = next[2]
    /\ <<list', order'>> # <<list, order>>
    /\ last' = {}
    /\ UNCHANGED <<phase, seen, wire, staged>>

GoUse == \E i \in 1..Len(list) : GoChange(<<list, UseFirst(order, i)>>)

GoAdd ==
    \E a \in Addr :
        /\ ~Taken(list, a, 0)
        /\ GoChange(IF Len(list) < Max THEN Added(list, order, a, TRUE)
                    ELSE Replaced(list, order, a))

GoEdit ==
    \E a \in Addr :
        /\ ~Taken(list, a, order[1])
        /\ GoChange(<<[list EXCEPT ![order[1]].adsb = a], order>>)

GoDelete ==
    /\ Len(list) > 1
    /\ GoChange(<<Remove(list, order[1]), OrderAfterDelete(order, order[1])>>)

Read ==
    /\ phase = "ready"
    /\ seen' = Revision(list, order)
    /\ last' = {}
    /\ UNCHANGED <<list, order, phase, wire, staged>>

Send(op, i, a) ==
    /\ phase = "ready"
    /\ phase' = "sent"
    /\ wire' = {[op |-> op, i |-> i, a |-> a, built |-> seen,
                 rev |-> IF op = "legacy" THEN NoRevision ELSE seen]}
    /\ last' = {}
    /\ UNCHANGED <<list, order, seen, staged>>

Briefing ==
    LET c == seen[1] u == seen[2][1] IN
    \/ "use" \in Ops /\ \E i \in 1..Len(c) \ {u} : Send("use", i, Unset)
    \/ "edit" \in Ops /\ \E i \in 1..Len(c) : \E a \in Addr \ {c[i]} : Send("edit", i, a)
    \/ "legacy" \in Ops /\ \E a \in Addr \ {c[u]} : Send("legacy", 0, a)
    \/ "add" \in Ops /\ Len(c) < Max /\ \E a \in Addr : Send("add", 0, a)
    \/ "adduse" \in Ops /\ Len(c) < Max /\ \E a \in Addr : Send("adduse", Len(c) + 1, a)
    \/ "delete" \in Ops /\ Len(c) > 1 /\ \E i \in 1..Len(c) : Send("delete", i, Unset)

Stage ==
    /\ staged = {}
    /\ \E m \in wire :
           IF Verdict(m, list, order) = "ok"
           THEN staged' = {[m |-> m, shown |-> Describe(m, list, order)]} /\ phase' = phase
           ELSE staged' = {} /\ phase' = "ready"
    /\ wire' = {}
    /\ last' = {}
    /\ UNCHANGED <<list, order, seen>>

Accept ==
    /\ \E s \in staged :
           LET after == Apply(s.m, list, order) IN
           /\ list' = after[1] /\ order' = after[2]
           /\ last' = {[m |-> s.m, before |-> <<list, order>>, after |-> after, shown |-> s.shown]}
    /\ staged' = {} /\ phase' = "ready"
    /\ UNCHANGED <<seen, wire>>

Decline ==
    /\ staged # {}
    /\ staged' = {} /\ phase' = "ready"
    /\ last' = {}
    /\ UNCHANGED <<list, order, seen, wire>>

Next == GoUse \/ GoAdd \/ GoEdit \/ GoDelete \/ Read \/ Briefing \/ Stage \/ Accept \/ Decline

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------

InUseExists ==
    /\ Len(list) \in 1..Max
    /\ Len(order) = Len(list)
    /\ \A i \in 1..Len(list) : \E k \in 1..Len(order) : order[k] = i

AddressesUnique ==
    \A i, j \in 1..Len(list) : i # j /\ list[i].adsb # Unset => list[i].adsb # list[j].adsb

SeenAircraft(m) ==
    IF m.op = "legacy" THEN m.built[1][m.built[2][1]] ELSE m.built[1][m.i]

SetsHitWhatWasSeen ==
    \A d \in last :
        d.m.op \in {"use", "edit", "legacy", "delete"}
            => d.before[1][Target(d.m, d.before[2])].adsb = SeenAircraft(d.m)

ConfirmShowsChange == \A d \in last : Effects(d.before, d.after) = d.shown

=============================================================================
