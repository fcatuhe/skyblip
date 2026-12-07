---------------------------- MODULE AircraftMenu ----------------------------
EXTENDS Naturals, Sequences

CONSTANTS Rules, Max, Addresses

Unset == 0
Addr == {Unset} \cup Addresses
NoPin == <<>>

VARIABLES list, order, mode, focus, pin, drafting, typed, last

vars == <<list, order, mode, focus, pin, drafting, typed, last>>
menu == <<mode, focus, pin, drafting, typed>>

Remove(s, i) == [j \in 1..(Len(s) - 1) |-> IF j < i THEN s[j] ELSE s[j + 1]]
Position(o, i) == CHOOSE k \in 1..Len(o) : o[k] = i
UseFirst(o, i) == <<i>> \o Remove(o, Position(o, i))
OrderAfterDelete(o, i) ==
    LET kept == Remove(o, Position(o, i))
    IN  [k \in 1..Len(kept) |-> IF kept[k] > i THEN kept[k] - 1 ELSE kept[k]]
Taken(l, a, except) == a # Unset /\ \E j \in 1..Len(l) : j # except /\ l[j].adsb = a
Revision(l, o) == <<[i \in 1..Len(l) |-> l[i].adsb], o>>
Flown == list[order[1]]
Still == "pinned" \notin Rules \/ pin = Revision(list, order)
ShownAt(i) == IF i <= Len(pin[1]) THEN <<pin[1][i]>> ELSE <<>>
ShownInUse == ShownAt(pin[2][1])

Init ==
    /\ \E a \in Addr : list = <<[adsb |-> a]>>
    /\ order = <<1>>
    /\ mode = "closed" /\ focus = 1 /\ pin = NoPin /\ drafting = FALSE
    /\ typed = Unset /\ last = {}

-----------------------------------------------------------------------------

Menu(m) == m /\ last' = {} /\ UNCHANGED <<list, order>>

OpenList ==
    Menu(/\ mode = "closed"
         /\ mode' = "list" /\ focus' = 1 /\ pin' = Revision(list, order)
         /\ UNCHANGED <<drafting, typed>>)

Focus ==
    Menu(/\ mode = "list" /\ Still
         /\ \E i \in 1..(Len(list) + 1) :
                /\ focus' = i /\ i # focus
                /\ i <= Len(list) \/ Len(list) < Max
         /\ UNCHANGED <<mode, pin, drafting, typed>>)

PressListed ==
    /\ mode = "list" /\ Still /\ focus <= Len(list)
    /\ IF focus # order[1]
       THEN /\ order' = UseFirst(order, focus) /\ mode' = "closed" /\ pin' = NoPin
            /\ last' = {[kind |-> "use", shown |-> ShownAt(focus), hit |-> <<list[focus].adsb>>]}
       ELSE /\ order' = order /\ mode' = "editor" /\ pin' = pin
            /\ last' = {}
    /\ UNCHANGED <<list, focus, drafting, typed>>

PressNew ==
    Menu(/\ mode = "list" /\ Still /\ focus = Len(list) + 1 /\ Len(list) < Max
         /\ mode' = "editor" /\ drafting' = TRUE
         /\ UNCHANGED <<focus, pin, typed>>)

StartTyping ==
    Menu(/\ mode = "editor" /\ Still
         /\ mode' = "typing" /\ typed' = IF drafting THEN Unset ELSE Flown.adsb
         /\ UNCHANGED <<focus, pin, drafting>>)

Type ==
    Menu(/\ mode = "typing" /\ Still
         /\ \E a \in Addr : typed' = a /\ a # typed
         /\ UNCHANGED <<mode, focus, pin, drafting>>)

Store ==
    /\ mode = "typing" /\ Still
    /\ mode' = "editor"
    /\ LET refused == \/ typed = Unset /\ drafting
                      \/ Taken(list, typed, IF drafting THEN 0 ELSE order[1])
                      \/ drafting /\ Len(list) = Max
       IN  IF refused
           THEN UNCHANGED <<list, order, pin, drafting>> /\ last' = {}
           ELSE IF drafting
           THEN LET l == Append(list, [adsb |-> typed])
                    o == <<Len(list) + 1>> \o order
                IN  /\ list' = l /\ order' = o /\ pin' = Revision(l, o)
                    /\ drafting' = FALSE /\ last' = {}
           ELSE LET l == [list EXCEPT ![order[1]].adsb = typed]
                IN  /\ list' = l /\ pin' = Revision(l, order)
                    /\ UNCHANGED <<order, drafting>>
                    /\ last' = {[kind |-> "store", shown |-> ShownInUse, hit |-> <<Flown.adsb>>]}
    /\ UNCHANGED <<focus, typed>>

StartDelete ==
    Menu(/\ mode = "editor" /\ Still /\ ~drafting /\ Len(list) > 1
         /\ mode' = "deleting"
         /\ UNCHANGED <<focus, pin, drafting, typed>>)

ConfirmDelete ==
    /\ mode = "deleting" /\ Still /\ Len(list) > 1
    /\ LET l == Remove(list, order[1])
           o == OrderAfterDelete(order, order[1])
       IN  /\ list' = l /\ order' = o /\ pin' = Revision(l, o)
           /\ mode' = "list" /\ focus' = o[1]
    /\ last' = {[kind |-> "delete", shown |-> ShownInUse, hit |-> <<Flown.adsb>>]}
    /\ UNCHANGED <<drafting, typed>>

Unpin ==
    Menu(/\ mode \in {"list", "editor", "typing", "deleting"} /\ ~Still
         /\ mode' = "list" /\ focus' = order[1]
         /\ pin' = Revision(list, order) /\ drafting' = FALSE
         /\ UNCHANGED typed)

Leave ==
    Menu(/\ mode # "closed"
         /\ mode' = "closed" /\ pin' = NoPin /\ drafting' = FALSE
         /\ UNCHANGED <<focus, typed>>)

Briefing(l, o) ==
    /\ \A i \in 1..Len(l) : ~Taken(l, l[i].adsb, i)
    /\ list' = l /\ order' = o
    /\ last' = {}
    /\ UNCHANGED menu

BriefingUse == \E i \in 1..Len(list) \ {order[1]} : Briefing(list, UseFirst(order, i))

BriefingEdit == \E i \in 1..Len(list), a \in Addr : Briefing([list EXCEPT ![i].adsb = a], order)

BriefingAdd ==
    /\ Len(list) < Max
    /\ \E a \in Addr :
           Briefing(Append(list, [adsb |-> a]), Append(order, Len(list) + 1))

BriefingDelete ==
    /\ Len(list) > 1
    /\ \E i \in 1..Len(list) : Briefing(Remove(list, i), OrderAfterDelete(order, i))

Next ==
    \/ OpenList \/ Focus \/ PressListed \/ PressNew \/ StartTyping \/ Type \/ Store
    \/ StartDelete \/ ConfirmDelete \/ Unpin \/ Leave
    \/ BriefingUse \/ BriefingEdit \/ BriefingAdd \/ BriefingDelete

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------

InUseExists ==
    /\ Len(list) \in 1..Max
    /\ Len(order) = Len(list)
    /\ \A i \in 1..Len(list) : \E k \in 1..Len(order) : order[k] = i

AddressesUnique == \A i \in 1..Len(list) : ~Taken(list, list[i].adsb, i)

MenuHitsWhatItShows == \A d \in last : d.hit = d.shown

=============================================================================
