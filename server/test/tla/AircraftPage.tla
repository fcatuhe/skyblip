---------------------------- MODULE AircraftPage ----------------------------
EXTENDS Naturals, Sequences

CONSTANTS Rules, Keeps, Labels, Max, Changes, Clicks

NoRevision == <<>>
Blank == "blank"
Unknown == [list |-> <<>>, use |-> 0, rev |-> NoRevision]
Idle == [on |-> FALSE, count |-> 0, use |-> 0, rev |-> NoRevision, got |-> <<>>]
Closed == [open |-> FALSE, i |-> 0, rev |-> NoRevision, label |-> Blank, sent |-> FALSE]

VARIABLES go, told, left, fleet, reading, req, wire, staged, ack, phase, editor, clicks, refused, last

vars ==
    <<go, told, left, fleet, reading, req, wire, staged, ack, phase, editor, clicks, refused, last>>
page == <<fleet, reading, req, phase, editor, clicks, refused>>

Revision(g) == IF Keeps THEN <<g.list, g.use>> ELSE NoRevision
Several == Keeps /\ "list" \in Rules
Remove(s, i) == [j \in 1..(Len(s) - 1) |-> IF j < i THEN s[j] ELSE s[j + 1]]
Unused(l) == {x \in Labels : \A k \in 1..Len(l) : l[k] # x}
Known == fleet # Unknown
Fresh == Known /\ fleet.list = go.list /\ fleet.use = go.use

Shown(f) ==
    /\ fleet' = f
    /\ editor' = IF "opened" \in Rules /\ editor.open /\ ~editor.sent /\ f.rev # editor.rev
                 THEN Closed ELSE editor

Init ==
    /\ \E x \in Labels : go = [list |-> <<x>>, use |-> 1]
    /\ told = NoRevision /\ left = Changes
    /\ fleet = Unknown /\ reading = Idle /\ req = "get"
    /\ wire = {} /\ staged = {} /\ ack = {}
    /\ phase = "ready" /\ editor = Closed /\ clicks = Clicks /\ refused = FALSE
    /\ last = {}

-----------------------------------------------------------------------------

GoChange(g) ==
    /\ staged = {} /\ left > 0
    /\ go' = g /\ left' = left - 1
    /\ last' = {}
    /\ UNCHANGED <<told, page, wire, staged, ack>>

GoUse == Keeps /\ \E i \in 1..Len(go.list) \ {go.use} : GoChange([go EXCEPT !.use = i])

GoAdd ==
    /\ Several /\ Len(go.list) < Max
    /\ \E x \in Unused(go.list) :
           GoChange([list |-> Append(go.list, x), use |-> Len(go.list) + 1])

GoDelete ==
    /\ Several /\ Len(go.list) > 1
    /\ GoChange([list |-> Remove(go.list, go.use), use |-> 1])

GoEdit ==
    \E x \in Unused(go.list) : GoChange([go EXCEPT !.list[go.use] = x])

AnswerGet ==
    /\ req = "get"
    /\ IF Several
       THEN /\ reading' = [on |-> TRUE, count |-> Len(go.list), use |-> go.use,
                           rev |-> Revision(go), got |-> <<>>]
            /\ req' = "item"
            /\ UNCHANGED <<fleet, editor, refused>>
       ELSE /\ Shown([list |-> <<go.list[go.use]>>, use |-> 1, rev |-> NoRevision])
            /\ reading' = Idle /\ req' = "none" /\ refused' = FALSE
    /\ told' = Revision(go)
    /\ last' = {}
    /\ UNCHANGED <<go, left, wire, staged, ack, phase, clicks>>

AnswerItem ==
    /\ req = "item"
    /\ LET k == Len(reading.got) + 1
           changed == Revision(go) # reading.rev \/ Len(go.list) # reading.count
           got == Append(reading.got, IF k <= Len(go.list) THEN go.list[k] ELSE Blank)
       IN  IF "check" \in Rules /\ changed
           THEN /\ reading' = Idle /\ req' = "get"
                /\ UNCHANGED <<fleet, editor, refused>>
           ELSE IF Len(got) < reading.count
           THEN /\ reading' = [reading EXCEPT !.got = got]
                /\ UNCHANGED <<req, fleet, editor, refused>>
           ELSE /\ Shown([list |-> got, use |-> reading.use, rev |-> reading.rev])
                /\ reading' = Idle /\ req' = "none" /\ refused' = FALSE
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, wire, staged, ack, phase, clicks>>

Send(m) ==
    /\ phase = "ready" /\ Known /\ clicks > 0
    /\ wire' = {m} /\ phase' = "asking" /\ clicks' = clicks - 1
    /\ last' = {}

Use ==
    /\ Several
    /\ \E i \in 1..Len(fleet.list) \ {fleet.use} :
           Send([op |-> "use", i |-> i, label |-> Blank, rev |-> fleet.rev,
                 meant |-> fleet.list[i]])
    /\ UNCHANGED <<go, told, left, fleet, reading, req, staged, ack, editor, refused>>

Add ==
    /\ Several /\ Len(fleet.list) < Max /\ ~editor.open
    /\ \E x \in Labels :
           Send([op |-> "add", i |-> 0, label |-> x, rev |-> fleet.rev, meant |-> Blank])
    /\ UNCHANGED <<go, told, left, fleet, reading, req, staged, ack, editor, refused>>

Open ==
    /\ phase = "ready" /\ Known /\ ~editor.open /\ clicks > 0
    /\ \E i \in 1..Len(fleet.list) :
           editor' = [open |-> TRUE, i |-> i, rev |-> fleet.rev, label |-> fleet.list[i],
                      sent |-> FALSE]
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, fleet, reading, req, wire, staged, ack, phase, clicks, refused>>

Quoted == IF "opened" \in Rules THEN editor.rev ELSE fleet.rev

Save ==
    /\ editor.open /\ ~editor.sent
    /\ \E x \in Labels \ {editor.label} :
           Send(IF Several
                THEN [op |-> "edit", i |-> editor.i, label |-> x, rev |-> Quoted,
                      meant |-> editor.label]
                ELSE [op |-> "legacy", i |-> 0, label |-> x, rev |-> NoRevision,
                      meant |-> editor.label])
    /\ editor' = [editor EXCEPT !.sent = TRUE]
    /\ UNCHANGED <<go, told, left, fleet, reading, req, staged, ack, refused>>

Delete ==
    /\ Several /\ editor.open /\ ~editor.sent /\ Len(fleet.list) > 1
    /\ Send([op |-> "delete", i |-> editor.i, label |-> Blank, rev |-> Quoted,
             meant |-> editor.label])
    /\ editor' = [editor EXCEPT !.sent = TRUE]
    /\ UNCHANGED <<go, told, left, fleet, reading, req, staged, ack, refused>>

Cancel ==
    /\ editor.open /\ ~editor.sent
    /\ editor' = Closed
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, fleet, reading, req, wire, staged, ack, phase, clicks, refused>>

Verdict(m) ==
    CASE m.rev # NoRevision /\ m.rev # Revision(go) -> "aircraft_changed"
      [] m.op \in {"use", "edit", "delete"} /\ m.i > Len(go.list) -> "out_of_range"
      [] m.op = "delete" /\ Len(go.list) = 1 -> "out_of_range"
      [] m.op = "add" /\ Len(go.list) = Max -> "aircraft_full"
      [] Keeps /\ m.op \in {"edit", "legacy", "add"}
             /\ m.label \in {go.list[k] : k \in 1..Len(go.list)} -> "aircraft_taken"
      [] OTHER -> "ok"

Stage ==
    /\ staged = {}
    /\ \E m \in wire :
           IF Verdict(m) = "ok" THEN staged' = {m} /\ ack' = ack
           ELSE staged' = {} /\ ack' = {Verdict(m)}
    /\ wire' = {}
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, page>>

Applied(m) ==
    CASE m.op = "use" -> [go EXCEPT !.use = m.i]
      [] m.op = "edit" -> [go EXCEPT !.list[m.i] = m.label]
      [] m.op = "legacy" -> [go EXCEPT !.list[go.use] = m.label]
      [] m.op = "add" -> [go EXCEPT !.list = Append(go.list, m.label)]
      [] m.op = "delete" ->
             [list |-> Remove(go.list, m.i),
              use |-> IF m.i = go.use THEN 1 ELSE IF m.i < go.use THEN go.use - 1 ELSE go.use]

Accept ==
    /\ \E m \in staged :
           /\ IF Verdict(m) = "ok"
              THEN go' = Applied(m) /\ ack' = {"saved"} /\ last' = {[m |-> m, before |-> go]}
              ELSE go' = go /\ ack' = {Verdict(m)} /\ last' = {}
    /\ staged' = {}
    /\ UNCHANGED <<told, left, page, wire>>

Decline ==
    /\ staged # {}
    /\ staged' = {} /\ ack' = {"cancelled"}
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, page, wire>>

Acked ==
    /\ \E reason \in ack :
           /\ phase' = "ready"
           /\ editor' = IF reason = "saved" THEN Closed
                        ELSE IF ("drop" \in Rules \/ "narrow" \in Rules) /\ "opened" \in Rules /\ editor.open /\ Known /\ fleet.rev # editor.rev
                        THEN Closed
                        ELSE [editor EXCEPT !.sent = FALSE]
           /\ IF reason \in {"saved", "aircraft_changed"}
              THEN req' = "get" /\ reading' = Idle
              ELSE UNCHANGED <<req, reading>>
           /\ refused' = (refused \/ reason = "aircraft_changed")
    /\ ack' = {}
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, fleet, wire, staged, clicks>>

Drop ==
    /\ "drop" \in Rules
    /\ phase = "asking"
    /\ wire' = {} /\ ack' = {}
    /\ phase' = "ready"
    /\ fleet' = Unknown /\ reading' = Idle /\ req' = "get"
    /\ editor' = IF "reset_sent" \in Rules /\ editor.open
                 THEN [editor EXCEPT !.sent = FALSE]
                 ELSE editor
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, staged, clicks, refused>>

Narrow ==
    /\ "narrow" \in Rules
    /\ phase = "asking" /\ wire # {}
    /\ wire' = {} /\ ack' = {}
    /\ phase' = "ready"
    /\ editor' = IF "reset_sent" \in Rules /\ editor.open
                 THEN IF "opened" \in Rules /\ Known /\ fleet.rev # editor.rev
                      THEN Closed
                      ELSE [editor EXCEPT !.sent = FALSE]
                 ELSE editor
    /\ last' = {}
    /\ UNCHANGED <<go, told, left, fleet, reading, req, staged, clicks, refused>>

Push ==
    /\ Keeps /\ "push" \in Rules
    /\ told # NoRevision /\ Revision(go) # told
    /\ told' = Revision(go)
    /\ IF Several /\ Known /\ ~reading.on /\ Revision(go) # fleet.rev
       THEN req' = "get" /\ reading' = Idle
       ELSE UNCHANGED <<req, reading>>
    /\ last' = {}
    /\ UNCHANGED <<go, left, fleet, wire, staged, ack, phase, editor, clicks, refused>>

Rest == left = 0 /\ clicks = 0 /\ UNCHANGED vars

Next ==
    \/ Rest
    \/ GoUse \/ GoAdd \/ GoDelete \/ GoEdit
    \/ AnswerGet \/ AnswerItem \/ Push
    \/ Use \/ Add \/ Open \/ Save \/ Delete \/ Cancel
    \/ Stage \/ Accept \/ Decline \/ Acked \/ Drop \/ Narrow

Spec ==
    /\ Init /\ [][Next]_vars
    /\ WF_vars(AnswerGet) /\ WF_vars(AnswerItem) /\ WF_vars(Push) /\ WF_vars(Stage)
    /\ WF_vars(Accept \/ Decline) /\ WF_vars(Acked)

-----------------------------------------------------------------------------

TypeOK ==
    /\ Len(go.list) \in 1..Max /\ go.use \in 1..Len(go.list)
    /\ req \in {"none", "get", "item"} /\ phase \in {"ready", "asking"}
    /\ left \in 0..Changes /\ clicks \in 0..Clicks /\ refused \in BOOLEAN

SetsHitWhatWasShown ==
    Keeps => \A d \in last :
        d.m.op \in {"use", "edit", "delete", "legacy"}
            => (IF d.m.op = "legacy" THEN d.before.list[d.before.use]
                ELSE d.before.list[d.m.i]) = d.m.meant

PageShowsOneList == Several /\ Known => fleet.rev = <<fleet.list, fleet.use>>

OldFirmwareShowsOne ==
    ~Keeps => /\ Known => Len(fleet.list) = 1
              /\ \A m \in wire \cup staged : m.op = "legacy"

RefusalRereads == refused ~> Fresh

Converges == <>[]Fresh

EditorMatchesList ==
    phase = "ready" /\ wire = {} /\ staged = {} /\ ack = {} /\ req = "none" /\ Fresh /\ editor.open =>
        /\ ~editor.sent
        /\ editor.rev = fleet.rev
        /\ editor.i <= Len(fleet.list)

=============================================================================
