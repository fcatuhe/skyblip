---------------------------- MODULE TangoPairing ----------------------------
CONSTANTS Rereads, ReadsOld

None == "none"
Units == {"bravo", "old", "new"}
Watched == IF ReadsOld THEN {"bravo", "old"} ELSE {"bravo"}

VARIABLES pin, offered, shown, reading, page

vars == <<pin, offered, shown, reading, page>>

Init ==
    /\ pin = [bravo |-> "old", old |-> "bravo", new |-> None]
    /\ offered = FALSE
    /\ shown = pin
    /\ reading = {}
    /\ page = "idle"

Expected(u, tag) ==
    CASE u = "bravo" -> tag = "new"
      [] u = "old" -> tag # "bravo"
      [] OTHER -> TRUE

Pair ==
    /\ page = "idle"
    /\ page' = "pairing" /\ offered' = TRUE
    /\ UNCHANGED <<pin, shown, reading>>

NewCommits ==
    /\ offered /\ pin.new = None
    /\ pin' = [pin EXCEPT !.new = "bravo"]
    /\ page' = "reading"
    /\ reading' = reading \cup {"new"} \cup Watched
    /\ UNCHANGED <<offered, shown>>

BravoCommits ==
    /\ offered /\ pin.new = "bravo"
    /\ pin' = [pin EXCEPT !.bravo = "new"] /\ offered' = FALSE
    /\ UNCHANGED <<shown, reading, page>>

OldDrops ==
    /\ pin.bravo # "old" /\ pin.old = "bravo"
    /\ pin' = [pin EXCEPT !.old = None]
    /\ UNCHANGED <<offered, shown, reading, page>>

Reply(u) ==
    /\ u \in reading
    /\ shown' = [shown EXCEPT ![u] = pin[u]]
    /\ reading' = IF Rereads /\ page = "reading" /\ u \in Watched /\ ~Expected(u, pin[u])
                  THEN reading ELSE reading \ {u}
    /\ UNCHANGED <<pin, offered, page>>

Settle ==
    /\ page = "reading" /\ \A u \in Watched : Expected(u, shown[u])
    /\ page' = "done"
    /\ UNCHANGED <<pin, offered, shown, reading>>

TimeOut ==
    /\ page = "reading" /\ Watched \cap reading = {}
    /\ page' = "done"
    /\ UNCHANGED <<pin, offered, shown, reading>>

Rest == page = "done" /\ reading = {} /\ UNCHANGED vars

Next ==
    \/ Pair \/ NewCommits \/ BravoCommits \/ OldDrops \/ Settle \/ TimeOut \/ Rest
    \/ \E u \in Units : Reply(u)

Spec ==
    /\ Init /\ [][Next]_vars
    /\ WF_vars(Pair) /\ WF_vars(NewCommits) /\ WF_vars(BravoCommits) /\ WF_vars(OldDrops)
    /\ WF_vars(Settle) /\ WF_vars(TimeOut) /\ \A u \in Units : WF_vars(Reply(u))

TypeOK ==
    /\ pin \in [Units -> Units \cup {None}]
    /\ shown \in [Units -> Units \cup {None}]
    /\ reading \subseteq Units
    /\ page \in {"idle", "pairing", "reading", "done"}

ShownWhenDone == page = "done" /\ reading = {} => shown = pin

ShownBecomesTrue == <>[](shown = pin)

=============================================================================
