--------------------------- MODULE UnifiedFleetRouting ---------------------------
EXTENDS FiniteSets
CONSTANT Fixes
Fix(x) == x \in Fixes

VARIABLES w, s
vars == <<w, s>>
Products == {"go", "bravo", "skypost"}
Ids == {"A", "B"}
None == "none"
World(p, q, page, known, arrivals, unassigned, old) ==
    [product |-> [i \in Ids |-> IF i = "A" THEN p ELSE q], page |-> page,
     known |-> known, arrivals |-> arrivals, unassigned |-> unassigned, old |-> old]

Worlds ==
    UNION {{World(p,q,"home",{},Ids,{},{}),
            World(p,q,"home",{"A"},{"B"},{},{}),
            World(p,q,"home",{"A"},{},{},{}),
            World(p,q,"home",{},{"B"},{},{"B"}),
            World(p,q,"home",{},{"B"},{"B"},{}),
            World(p,q,"named",{"A"},{"B"},{},{}),
            World(p,q,"named",{"A"},{"A"},{},{}),
            World(p,q,"named",{"A"},{"B"},{"B"},{}),
            World(p,q,"return",{"A"},{"A"},{},{}),
            World(p,q,"home",{},Ids,Ids,{})} : p,q \in Products}
Tag == "3F2A"
Key(i) ==
    IF i \in w.unassigned /\ w.product[i] # "bravo"
    THEN IF Fix("namespace") THEN <<w.product[i],Tag,i>> ELSE <<"activate",Tag>>
    ELSE <<w.product[i],i>>
Init ==
    /\ w \in Worlds
    /\ w.unassigned \cap {i \in Ids: w.product[i] = "bravo"} = {}
    /\ s = [phase |-> "preview", todo |-> w.arrivals, probe |-> None,
            rows |-> w.known, live |-> {}, labels |-> {}, shown |-> {},
            ignored |-> {}, waiting |-> {}, touched |-> FALSE, busy |-> TRUE,
            held |-> FALSE, lostReply |-> FALSE, stale |-> FALSE,
            destination |-> None, opened |-> None, wrote |-> None, previewConnected |-> FALSE]

Commit ==
    /\ s.phase = "preview"
    /\ s' = [s EXCEPT !.phase = "restore",
             !.previewConnected = ~Fix("preview") /\ w.arrivals # {}]
    /\ UNCHANGED w

TakeInput ==
    /\ s.phase = "restore" /\ ~s.touched
    /\ s' = [s EXCEPT !.touched = TRUE]
    /\ UNCHANGED w

Arrive(i) ==
    /\ s.phase = "restore" /\ i \in s.todo
    /\ s' = [s EXCEPT !.todo = @ \ {i},
             !.waiting = IF s.busy /\ ~Fix("queue") THEN @ ELSE @ \cup {i}]
    /\ UNCHANGED w

Release ==
    /\ s.phase = "restore" /\ s.busy
    /\ s' = [s EXCEPT !.busy = FALSE]
    /\ UNCHANGED w

Probe(i) ==
    /\ s.phase = "restore" /\ ~s.busy /\ s.probe = None /\ i \in s.waiting
    /\ s' = [s EXCEPT !.probe = i, !.held = w.product[i] = "skypost", !.waiting = @ \ {i}]
    /\ UNCHANGED w

Resume ==
    /\ s.held
    /\ s' = [s EXCEPT !.held = FALSE]
    /\ UNCHANGED w

DispatchQueued ==
    /\ s.held /\ ~Fix("drain")
    /\ s' = [s EXCEPT !.lostReply = TRUE]
    /\ UNCHANGED w

Identity(i) ==
    /\ ~s.held
    /\ s.probe = i
    /\ i \notin w.old \/ Fix("timeout")
    /\ LET keep == w.product[i] # "skypost" \/ Fix("station")
           add == IF keep THEN {i} ELSE {}
           prior == {j \in s.rows : Key(j) # Key(i)}
       IN s' = [s EXCEPT !.probe = None, !.shown = @ \cup add,
                 !.rows = prior \cup add, !.live = @ \cup add,
                 !.labels = @ \cup add]
    /\ UNCHANGED w

CanOpen == w.page = "home" /\ ~s.touched /\ ~s.busy /\
           Cardinality(s.rows) = 1 /\ s.live = s.rows
Settle ==
    /\ s.phase = "restore" /\ ~s.busy /\ s.todo = {} /\ s.waiting = {} /\ s.probe = None
    /\ LET auto == IF Fix("barrier") THEN CanOpen
                   ELSE w.page = "home" /\ Cardinality(w.known) = 1
           setup == s.live \cap w.unassigned # {}
       IN s' = [s EXCEPT !.phase = "settled",
                !.destination = IF ~auto THEN None ELSE IF setup /\ Fix("connect") THEN "connect" ELSE "device",
                !.opened = IF auto THEN (CHOOSE i \in (IF Fix("barrier") THEN s.live ELSE w.known): TRUE) ELSE None]
    /\ UNCHANGED w

NamedWrite(i) ==
    /\ s.phase = "settled" /\ w.page = "named" /\ i \in s.live
    /\ i = "A" \/ (~Fix("address") /\ i \in w.unassigned /\
                    w.product["A"] = "skypost" /\ w.product[i] = "skypost")
    /\ s' = [s EXCEPT !.wrote = i, !.phase = "end"]
    /\ UNCHANGED w

Disconnect(i,forget) ==
    /\ s.phase = "settled" /\ i \in s.live
    /\ s' = [s EXCEPT !.phase = "offline", !.live = @ \ {i}, !.opened = None, !.destination = None,
             !.labels = IF Fix("words") THEN @ \ {i} ELSE @,
             !.rows = IF forget THEN @ \ {i} ELSE @,
             !.ignored = IF forget THEN {i} ELSE {}]
    /\ UNCHANGED w

LateReply ==
    /\ s.phase = "offline"
    /\ s' = [s EXCEPT !.phase = "end", !.stale = ~Fix("epoch")]
    /\ UNCHANGED w

GrantReturns ==
    /\ s.phase = "offline"
    /\ s' = [s EXCEPT !.phase = "end",
             !.rows = IF Fix("forget") THEN @ ELSE @ \cup s.ignored]
    /\ UNCHANGED w

AddAgain(i) ==
    /\ s.phase = "offline" /\ i \in s.ignored
    /\ s' = [s EXCEPT !.ignored = {}, !.phase = "end",
             !.rows = @ \cup {i}, !.live = @ \cup {i}, !.labels = @ \cup {i}]
    /\ UNCHANGED w

Step == Resume \/ DispatchQueued \/ LateReply \/ Commit \/ TakeInput \/ Release \/ Settle \/ GrantReturns
        \/ \E i \in Ids : Arrive(i) \/ Probe(i) \/ Identity(i) \/ NamedWrite(i) \/ AddAgain(i)
                           \/ (\E f \in BOOLEAN : Disconnect(i,f))
Next == Step \/ (s.phase \in {"settled","end"} /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step /\ (s.phase' # "settled" \/ Fix("settle"))
                                /\ (s.waiting = {} \/ Fix("service")))

TypeOK == s.rows \subseteq Ids /\ s.live \subseteq Ids /\ s.probe \in Ids \cup {None}
PreviewIsInert == ~s.previewConnected
NoCrossProductMerge == s.live \subseteq s.rows
WriteRequiresTarget == s.wrote # None => s.wrote = "A" /\ s.wrote \in s.live \ w.unassigned
SoleLiveOnly == s.phase = "settled" =>
    IF CanOpen THEN s.opened \in s.live ELSE s.opened = None
OpenAtRightStep == s.opened # None =>
    s.destination = (IF s.opened \in w.unassigned THEN "connect" ELSE "device")
ForgetHolds == s.ignored \cap (s.rows \cup s.live) = {}
LiveWordsNeedALiveLink == s.labels \subseteq s.live
EveryArrivalIsShown == s.phase = "settled" => w.arrivals \subseteq s.shown
OldFirmwareNeverHangs == s.probe \in w.old => ENABLED (Identity(s.probe) \/ Resume)
ReplySlotIsSafe == ~s.lostReply
OldEpochIsInert == ~s.stale
EveryArrivalSettles == \A i \in Ids : (i \in s.waiting) ~> (i \in s.shown)
DiscoverySettles == <>(s.phase \in {"settled","offline","end"})
=============================================================================
