--------------------------- MODULE FirmwareStretch ---------------------------
EXTENDS Naturals, Sequences

CONSTANTS Fixes, Versions, MaxTime

Boots == {"prod", "dev"}
None == "none"

VARIABLES now, ver, boot, readSince, unheard, rows

vars == <<now, ver, boot, readSince, unheard, rows>>

Init ==
    /\ now = 1
    /\ ver \in Versions
    /\ boot \in Boots
    /\ readSince = FALSE
    /\ unheard = {}
    /\ rows = <<>>

Max(a, b) == IF a >= b THEN a ELSE b
Last == rows[Len(rows)]
Row(v, at, b, readAt) == [v |-> v, created |-> at, updated |-> at, boot |-> b, readAt |-> readAt]

Continues(v) == rows # <<>> /\ Last.v = v
Opens(at) ==
    \/ rows = <<>>
    \/ "guard" \notin Fixes
    \/ at >= Last.created /\ ("newest" \in Fixes => at >= Last.readAt)
Fresh(e) == "order" \notin Fixes \/ e.at >= Last.readAt

Continue(e) ==
    [rows EXCEPT ![Len(rows)] =
        [@ EXCEPT !.updated = Max(@, e.at),
                  !.boot = IF Fresh(e) THEN e.b ELSE @,
                  !.readAt = IF Fresh(e) THEN e.at ELSE @]]

Record(e) == IF Continues(e.v) THEN Continue(e) ELSE Append(rows, Row(e.v, e.at, e.b, e.at))

Heard(e) ==
    IF "keep" \in Fixes
    THEN IF Continues(e.v) THEN Continue(e)
         ELSE IF Opens(e.at) THEN Record(e)
         ELSE rows
    ELSE IF Opens(e.at) THEN Record(e) ELSE rows

Read ==
    /\ unheard' = unheard \cup {[at |-> now, v |-> ver, b |-> boot]}
    /\ readSince' = TRUE
    /\ UNCHANGED <<now, ver, boot, rows>>

Attest ==
    /\ rows' = IF Continues(ver)
               THEN [rows EXCEPT ![Len(rows)].updated = Max(@, now)]
               ELSE Append(rows, Row(ver, now, None, 0))
    /\ UNCHANGED <<now, ver, boot, readSince, unheard>>

Hear ==
    \E e \in unheard :
        /\ unheard' = unheard \ {e}
        /\ rows' = Heard(e)
        /\ UNCHANGED <<now, ver, boot, readSince>>

Tick ==
    /\ now < MaxTime
    /\ now' = now + 1
    /\ UNCHANGED <<ver, boot, readSince, unheard, rows>>

Move(v, b) ==
    /\ now < MaxTime
    /\ v # ver \/ b # boot
    /\ now' = now + 1
    /\ ver' = v /\ boot' = b
    /\ readSince' = FALSE
    /\ UNCHANGED <<unheard, rows>>

Next ==
    \/ Read
    \/ Attest
    \/ Hear
    \/ Tick
    \/ \E v \in Versions, b \in Boots : Move(v, b)

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ now \in 1..MaxTime
    /\ ver \in Versions
    /\ boot \in Boots
    /\ \A i \in 1..Len(rows) : rows[i].boot \in Boots \cup {None}

BootloaderIsRead ==
    unheard = {} /\ readSince =>
        /\ rows # <<>>
        /\ Last.v = ver
        /\ Last.boot = boot

StretchesInOrder == \A i \in 1..Len(rows) - 1 : rows[i].created <= rows[i + 1].created

=============================================================================
