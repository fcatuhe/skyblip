---------------------------- MODULE AdslSchedule ----------------------------
EXTENDS Naturals, FiniteSets

CONSTANTS Rules, PositionTurns, StatusTurns, CallsignTurns, RetryStep, Named, Excuses

Cycle == 20
Seconds == 0..(Cycle - 1)
Payloads == {"position", "status", "callsign"}
Broadcast == {"position", "status"}
Slots == {0, 1}
None == 2
Cap == [p \in Payloads |-> IF p = "status" THEN Cycle + 2 ELSE 13]

VARIABLES s, air, since, ago, lastCh, lost, rated, missed, repeated

vars == <<s, air, since, ago, lastCh, lost, rated, missed, repeated>>

Min(a, b) == IF a < b THEN a ELSE b

Back(n, d) == (n + Cycle - d) % Cycle

Turns(p) ==
    CASE p = "position" -> PositionTurns
      [] p = "status" -> StatusTurns
      [] OTHER -> CallsignTurns

Turn(p, n, a) == IF p = "position" /\ a THEN TRUE ELSE n \in Turns(p)

ChannelOf(p, n) ==
    CASE p = "position" -> n % 2
      [] p = "status" -> 1 - (n % 2)
      [] OTHER -> 1

TurnBack ==
    [p \in Payloads, n \in Seconds, a \in BOOLEAN |->
        IF \E d \in Seconds : Turn(p, Back(n, d), a)
        THEN CHOOSE d \in Seconds :
                Turn(p, Back(n, d), a) /\ \A e \in Seconds : e < d => ~Turn(p, Back(n, e), a)
        ELSE 0]

TurnChannel == [p \in Payloads, n \in Seconds, a \in BOOLEAN |->
                   ChannelOf(p, Back(n, TurnBack[p, n, a]))]

ScheduledOn == [slot \in Slots, n \in Seconds, a \in BOOLEAN |->
                   \E p \in Payloads : Turn(p, n, a) /\ ChannelOf(p, n) = slot]

Earlier(p) ==
    CASE p = "position" -> {}
      [] p = "status" -> {"position"}
      [] OTHER -> {"position", "status"}

Never(p) == ago[p] = Cap[p]

SentSince(p, d) == ~Never(p) /\ ago[p] <= d

RECURSIVE Retry(_, _, _)
Retry(p, n, a) ==
    LET d == TurnBack[p, n, a]
        slot == TurnChannel[p, n, a]
    IN /\ d # 0
       /\ d <= since
       /\ d % RetryStep = 0
       /\ ~SentSince(p, d)
       /\ ~("scheduled" \in Rules /\ ScheduledOn[slot, n, a])
       /\ ~("earlier" \in Rules /\
            \E q \in Earlier(p) : Retry(q, n, a) /\ TurnChannel[q, n, a] = slot)

Due(p, slot) ==
    /\ p = "callsign" => Named
    /\ ChannelOf(p, s) = slot
    /\ Turn(p, s, air) \/ Retry(p, s, air)

DueOn(slot) == {p \in Payloads : Due(p, slot)}

Init ==
    /\ s \in Seconds
    /\ air \in BOOLEAN
    /\ since = 0
    /\ ago = Cap
    /\ lastCh = [p \in Broadcast |-> None]
    /\ lost = [p \in Broadcast |-> FALSE]
    /\ rated = FALSE
    /\ missed = FALSE
    /\ repeated = FALSE

Second ==
    LET due == DueOn(0) \cup DueOn(1)
    IN
    \E sent \in SUBSET due, a \in BOOLEAN :
        LET n == (s + 1) % Cycle
            ago1 == [p \in Payloads |->
                        IF p \in sent THEN 1
                        ELSE IF Never(p) THEN Cap[p] ELSE Min(ago[p] + 1, Cap[p])]
            Lost(p) ==
                LET d == 1 + TurnBack[p, s, air]
                IN /\ Turn(p, n, a)
                   /\ d <= since + 1
                   /\ ~(ago1[p] # Cap[p] /\ ago1[p] <= d)
            Repeats(p) ==
                /\ p \in sent
                /\ lastCh[p] = ChannelOf(p, s)
                /\ ~(Excuses /\ (lost[p] \/ (p = "position" /\ rated)))
        IN
        /\ s' = n
        /\ air' = a
        /\ since' = Min(since + 1, 12)
        /\ ago' = ago1
        /\ lastCh' = [p \in Broadcast |-> IF p \in sent THEN ChannelOf(p, s) ELSE lastCh[p]]
        /\ lost' = [p \in Broadcast |-> (p \notin sent /\ lost[p]) \/ Lost(p)]
        /\ rated' = (("position" \notin sent /\ rated) \/ a # air)
        /\ missed' = IF "position" \in sent THEN FALSE ELSE missed \/ "position" \in due
        /\ repeated' = (repeated \/ \E p \in Broadcast : Repeats(p))

Spec == Init /\ [][Second]_vars

TypeOK ==
    /\ s \in Seconds /\ air \in BOOLEAN /\ since \in 0..12
    /\ \A p \in Payloads : ago[p] \in 1..Cap[p]
    /\ lastCh \in [Broadcast -> {0, 1, None}]

OneBurstPerDwell == \A slot \in Slots : Cardinality(DueOn(slot)) <= 1

Alternates == ~repeated

PositionCadence ==
    (~Never("position") /\ ~missed /\ ~rated) => ago["position"] <= (IF air THEN 1 ELSE 11)

StatusWithin20 == (~Never("status") /\ ~lost["status"]) => ago["status"] <= 20
=============================================================================
