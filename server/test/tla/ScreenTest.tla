----------------------------- MODULE ScreenTest -----------------------------
EXTENDS Naturals, Sequences

CONSTANTS Rules, FixedFirmware, CountedFirmware, Ways, PageWays, Runs, Drops

NoStep == 0
Electrical == 1
Drive(k) == k + 1
DriveOf(s) == s - 1
Steps == 1..(Ways + 1)
Unknown == Ways + 2
AllWays == 1..Ways

VARIABLES d, p, down, up, linked, runs, drops

vars == <<d, p, down, up, linked, runs, drops>>

Init ==
    /\ d = [ds |-> "idle", way |-> 0, shown |-> 0, armed |-> FALSE, snap |-> FALSE,
            prompt |-> "none", rep |-> NoStep, last |-> NoStep]
    /\ p = [status |-> NoStep, cap |-> "no", phase |-> "ready", task |-> "none",
            notice |-> "none", started |-> FALSE, watched |-> FALSE, reached |-> 0,
            answers |-> {}, sent |-> FALSE, ways |-> PageWays]
    /\ down = <<>> /\ up = <<>> /\ linked = TRUE
    /\ runs = Runs /\ drops = Drops

-----------------------------------------------------------------------------

Step == IF p.status = Unknown THEN NoStep ELSE p.status
Testing == Step \in Steps
Panel == linked /\ p.status # Unknown /\ p.cap # "unknown"

Ended ==
    IF "ended" \in Rules THEN p.watched /\ ~Testing
    ELSE p.watched /\ ~Testing /\ p.cap = "no"

Busy ==
    IF "ended" \in Rules
    THEN ~Ended /\ \/ Testing
                   \/ IF "granted" \in Rules THEN p.started /\ p.notice = "armed" ELSE p.cap = "yes"
                   \/ "settle" \in Rules /\ p.cap = "yes"
    ELSE p.cap = "yes"

StartShown == Panel /\ ~Busy /\ ~("ended" \in Rules /\ Ended /\ ~p.sent)
StopShown == Panel /\ Busy
SendShown == Panel /\ Ended
WaysShown ==
    IF Ended THEN IF "shown" \in Rules THEN 1..p.reached ELSE 1..p.ways
    ELSE IF Testing /\ Step # Electrical THEN 1..DriveOf(Step)
    ELSE {}

AllAnswered == WaysShown \subseteq p.answers

Say ==
    IF ~Panel THEN "connect"
    ELSE IF p.phase # "ready" THEN "confirm"
    ELSE IF Ended /\ p.sent THEN "sent"
    ELSE IF Ended THEN IF AllAnswered THEN "send" ELSE "answer"
    ELSE IF Testing
         THEN IF Step = Electrical THEN "wait"
              ELSE IF "press" \in Rules /\ DriveOf(Step) \in p.answers
                   THEN IF DriveOf(Step) = p.ways THEN "press_end" ELSE "press"
                   ELSE "watch"
    ELSE IF Busy THEN "wait"
    ELSE "start"

Glass ==
    IF d.prompt # "none" THEN "confirm"
    ELSE CASE d.ds \in {"opened", "electrical"} -> "wait"
           [] d.ds = "running" -> "watch"
           [] d.ds = "holding" -> "press"
           [] d.ds = "closing" -> "closing"
           [] OTHER -> "none"

Settled == linked /\ down = <<>> /\ up = <<>>

Draining == d.ds = "closing"

-----------------------------------------------------------------------------

Said(armed) == IF armed THEN "yes" ELSE "no"

Tell(m) == IF linked THEN Append(down, m) ELSE down

Reads == IF "settle" \in Rules THEN <<[k |-> "read"], [k |-> "late"]>> ELSE <<[k |-> "read"]>>

Snapshot == IF FixedFirmware THEN d.armed ELSE d.snap

Counted(r) == IF CountedFirmware /\ r \in Steps THEN Ways ELSE 0

Status(r) == [k |-> "status", v |-> r, n |-> Counted(r)]

Report(r) ==
    IF r # d.rep THEN Tell(Status(r)) ELSE down

TestStates == {"electrical", "running", "holding"}

Serve ==
    /\ up # <<>>
    /\ LET m == Head(up) IN
       CASE m.k = "read" ->
                /\ down' = Append(down, [k |-> "dump", v |-> Said(Snapshot)])
                /\ UNCHANGED d
         [] m.k = "late" ->
                /\ Snapshot = d.armed /\ ~Draining
                /\ down' = Append(down, [k |-> "dump", v |-> Said(Snapshot)])
                /\ UNCHANGED d
         [] m.k = "screen" ->
                IF d.armed \/ d.prompt # "none"
                THEN /\ down' = Append(down, [k |-> "ack", v |-> "capturing"])
                     /\ UNCHANGED d
                ELSE /\ d' = [d EXCEPT !.prompt = "start"]
                     /\ down' = Append(down, [k |-> "ack", v |-> "pending"])
         [] m.k = "stop" ->
                IF ~d.armed \/ d.prompt # "none"
                THEN /\ down' = Append(down, [k |-> "ack", v |-> "not_capturing"])
                     /\ UNCHANGED d
                ELSE /\ d' = [d EXCEPT !.prompt = "stop",
                                       !.ds = IF d.ds = "idle" THEN "idle" ELSE "closing"]
                     /\ down' = Append(down, [k |-> "ack", v |-> "pending"])
    /\ up' = Tail(up)
    /\ UNCHANGED <<p, linked, runs, drops>>

Accept ==
    /\ d.prompt = "start"
    /\ LET r == IF FixedFirmware THEN Electrical ELSE d.last IN
       /\ d' = [d EXCEPT !.prompt = "none", !.ds = "opened", !.armed = TRUE, !.rep = r,
                         !.shown = 0]
       /\ down' = IF linked /\ r # d.rep
                  THEN down \o <<[k |-> "ack", v |-> "granted"], Status(r)>>
                  ELSE Tell([k |-> "ack", v |-> "granted"])
    /\ UNCHANGED <<p, up, linked, runs, drops>>

Release ==
    /\ d.prompt = "stop"
    /\ d' = [d EXCEPT !.prompt = "none"]
    /\ down' = Tell([k |-> "ack", v |-> "granted"])
    /\ UNCHANGED <<p, up, linked, runs, drops>>

Refuse ==
    /\ d.prompt # "none"
    /\ d' = [d EXCEPT !.prompt = "none"]
    /\ down' = Tell([k |-> "ack", v |-> "cancelled"])
    /\ UNCHANGED <<p, up, linked, runs, drops>>

Moved(ds, way, r) ==
    /\ d' = [d EXCEPT !.ds = ds, !.way = way, !.rep = r,
                      !.shown = IF ds = "running" THEN way ELSE d.shown]
    /\ down' = Report(r)
    /\ UNCHANGED <<p, up, linked, runs, drops>>

Begin == d.ds = "opened" /\ d.prompt = "none" /\ Moved("electrical", 0, Electrical)

ReadSettings == d.ds = "electrical" /\ d.prompt = "none" /\ Moved("running", 1, Drive(1))

Twenty == d.ds = "running" /\ d.prompt = "none" /\ Moved("holding", d.way, d.rep)

Press ==
    /\ d.ds = "holding" /\ d.prompt = "none"
    /\ IF d.way < Ways THEN Moved("running", d.way + 1, Drive(d.way + 1))
       ELSE Moved("closing", d.way, d.rep)

Halt == d.ds \in TestStates /\ Moved("closing", d.way, d.rep)

Close ==
    /\ d.ds = "closing"
    /\ d' = [d EXCEPT !.ds = "idle", !.way = 0, !.armed = FALSE, !.rep = NoStep, !.last = d.rep]
    /\ down' = Report(NoStep)
    /\ UNCHANGED <<p, up, linked, runs, drops>>

Refresh ==
    /\ ~FixedFirmware /\ d.snap # d.armed
    /\ d' = [d EXCEPT !.snap = d.armed]
    /\ UNCHANGED <<p, down, up, linked, runs, drops>>

-----------------------------------------------------------------------------

Receive ==
    /\ linked /\ down # <<>>
    /\ LET m == Head(down) IN
       CASE m.k = "status" ->
                /\ p' = [p EXCEPT !.status = m.v, !.watched = p.watched \/ m.v \in Steps,
                                  !.ways = IF m.v \in Steps
                                           THEN IF "count" \in Rules /\ m.n # 0 THEN m.n ELSE PageWays
                                           ELSE p.ways,
                                  !.reached = CASE m.v = Electrical -> 0
                                                [] m.v \in Steps /\ DriveOf(m.v) > p.reached -> DriveOf(m.v)
                                                [] OTHER -> p.reached]
                /\ up' = IF p.status \in Steps /\ m.v = NoStep THEN up \o Reads ELSE up
         [] m.k = "dump" -> p' = [p EXCEPT !.cap = m.v] /\ up' = up
         [] m.k = "ack" /\ m.v = "pending" -> p' = [p EXCEPT !.phase = "confirming"] /\ up' = up
         [] m.k = "ack" /\ m.v = "granted" ->
                /\ p' = [p EXCEPT !.phase = "ready", !.task = "none",
                                  !.notice = IF p.task = "screen" THEN "armed" ELSE "stopped"]
                /\ up' = up \o Reads
         [] m.k = "ack" ->
                /\ p' = [p EXCEPT !.phase = "ready", !.task = "none", !.notice = m.v]
                /\ up' = IF "settle" \in Rules THEN up \o Reads ELSE up
    /\ down' = Tail(down)
    /\ UNCHANGED <<d, linked, runs, drops>>

Lost(page) ==
    /\ linked /\ drops > 0 /\ d.prompt = "none" /\ p.phase = "ready"
    /\ linked' = FALSE /\ down' = <<>> /\ up' = <<>> /\ drops' = drops - 1
    /\ p' = [page EXCEPT !.status = Unknown, !.cap = "unknown", !.started = FALSE]
    /\ UNCHANGED <<d, runs>>

Drop == Lost(p)

Reload == Lost([p EXCEPT !.notice = "none", !.watched = FALSE, !.reached = 0, !.answers = {},
                         !.sent = FALSE, !.ways = PageWays])

Connect ==
    /\ ~linked
    /\ linked' = TRUE
    /\ down' = <<Status(d.rep)>>
    /\ up' = <<[k |-> "read"]>>
    /\ UNCHANGED <<d, p, runs, drops>>

Clicked(task) ==
    /\ p.phase = "ready" /\ linked
    /\ up' = Append(up, [k |-> task])
    /\ UNCHANGED <<d, down, linked, drops>>

Start ==
    /\ StartShown /\ runs > 0
    /\ p' = [p EXCEPT !.phase = "asking", !.task = "screen", !.notice = "none", !.started = TRUE,
                      !.watched = FALSE, !.reached = 0, !.answers = {}, !.sent = FALSE,
                      !.ways = PageWays]
    /\ runs' = runs - 1
    /\ Clicked("screen")

Stop ==
    /\ StopShown
    /\ p' = [p EXCEPT !.phase = "asking", !.task = "stop", !.notice = "none"]
    /\ UNCHANGED runs
    /\ Clicked("stop")

Answer ==
    /\ Panel
    /\ \E k \in WaysShown \ p.answers : p' = [p EXCEPT !.answers = p.answers \cup {k}]
    /\ UNCHANGED <<d, down, up, linked, runs, drops>>

Send ==
    /\ SendShown /\ AllAnswered /\ ~p.sent /\ p.phase = "ready"
    /\ p' = [p EXCEPT !.sent = TRUE]
    /\ UNCHANGED <<d, down, up, linked, runs, drops>>

Rest == runs = 0 /\ d.ds = "idle" /\ d.prompt = "none" /\ Settled /\ UNCHANGED vars

Next ==
    \/ Rest
    \/ Serve \/ Accept \/ Release \/ Refuse
    \/ Begin \/ ReadSettings \/ Twenty \/ Press \/ Halt \/ Close \/ Refresh
    \/ Receive \/ Drop \/ Reload \/ Connect
    \/ Start \/ Stop \/ Answer \/ Send

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------

TypeOK ==
    /\ d.ds \in {"idle", "opened", "electrical", "running", "holding", "closing"}
    /\ d.prompt \in {"none", "start", "stop"}
    /\ d.rep \in {NoStep} \cup Steps /\ d.last \in {NoStep} \cup Steps
    /\ p.status \in {NoStep, Unknown} \cup Steps
    /\ p.phase \in {"ready", "asking", "confirming"}
    /\ p.answers \subseteq AllWays
    /\ p.ways \in {PageWays, Ways}
    /\ runs \in 0..Runs /\ drops \in 0..Drops

StopOnlyWhileArmed == Settled /\ StopShown /\ p.phase = "ready" => d.armed

StartOnlyWhenIdle == Settled /\ StartShown /\ p.phase = "ready" => ~d.armed \/ Draining

SendOnceEnded == Settled /\ d.ds = "idle" /\ p.watched /\ ~p.sent => SendShown

PageFollowsGlass ==
    Settled =>
        CASE Glass = "confirm" -> Say = "confirm"
          [] Glass = "wait" -> Say = "wait"
          [] Glass \in {"watch", "press"} ->
                 Say \in {"watch", "press", "press_end"} /\ DriveOf(Step) = d.way
          [] Glass = "none" -> Say \in {"start", "answer", "send", "sent"}
          [] OTHER -> TRUE

RefusalShowsStop ==
    Settled /\ p.phase = "ready" /\ p.notice = "capturing" /\ d.armed /\ ~Draining => ~StartShown

RefusalShowsStart ==
    Settled /\ p.phase = "ready" /\ p.notice = "not_capturing" /\ ~d.armed => ~StopShown

AskOnlyShown == Settled => WaysShown \subseteq 1..d.shown

StoppedRunSends == Settled /\ p.phase = "ready" /\ Ended /\ ~p.sent /\ 1..d.shown \subseteq p.answers => Say = "send"

PressIsSaid ==
    Settled /\ Glass = "press" /\ d.way \in p.answers
        => Say = IF d.way = Ways THEN "press_end" ELSE "press"

OneAction ==
    Panel /\ p.phase = "ready" =>
        /\ StartShown = (Say \in {"start", "sent"})
        /\ StopShown = (Say \in {"wait", "watch", "press", "press_end"})
        /\ SendShown = (Say \in {"answer", "send", "sent"})

=============================================================================
