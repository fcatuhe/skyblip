---------------------------- MODULE PeerPairing ----------------------------
\* One Go (products/skyblip_go/services/bravo.cpp) and one Bravo
\* (products/skyblip_bravo/services/peer.cpp, pairing.cpp) over the central link
\* (hardware/platform/zephyr/central.cpp). The Go's pass reads every central
\* event, then every peer frame, then runs its timers, connect and claim.
EXTENDS Naturals, Sequences

CONSTANTS MaxReboot, LagSave, MaxFail, MaxLoss, MaxPilot, MaxQueue, LossyEvents

VARIABLES
  \* Go
  gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
  asking, heard, forgotten, phase,
  \* physical central connection
  conn, cid, closing, cev,
  \* frames
  toBravo, toGo,
  \* Bravo
  bPin, req, offer, entry,
  \* bounds and ghosts
  losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots, gStored, bStored

goVars == <<gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
            asking, heard, forgotten, phase>>
linkVars == <<conn, cid, closing, cev>>
bravoVars == <<bPin, req, offer, entry>>
vars == <<goVars, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots, gStored, bStored>>

NoEntry == [used |-> FALSE, asked |-> FALSE, claimed |-> FALSE, cid |-> 0]

Init ==
  /\ gPin = FALSE /\ step = "Idle" /\ refusal = "None" /\ glink = "Down"
  /\ connecting = FALSE /\ up = FALSE /\ leaving = FALSE /\ fwOwed = FALSE
  /\ fwTried = FALSE /\ asking = FALSE /\ heard = FALSE /\ forgotten = FALSE
  /\ phase = "idle"
  /\ conn = "None" /\ cid = 0 /\ closing = FALSE /\ cev = <<>>
  /\ toBravo = <<>> /\ toGo = <<>>
  /\ bPin = FALSE /\ req = FALSE /\ offer = FALSE /\ entry = NoEntry
  /\ losses = 0 /\ pilot = 0 /\ actedOn = 0 /\ goCid = 0 /\ sent = FALSE /\ found = FALSE /\ foundQueued = FALSE /\ fails = 0 /\ busy = FALSE /\ reboots = 0 /\ gStored = FALSE /\ bStored = FALSE

\* ---------------------------------------------------------------- link
Push(q, e) == IF Len(q) < MaxQueue THEN Append(q, e) ELSE q

\* central_events is a bounded bus queue; LossyEvents lets it drop when full
PushEvent(e) ==
  IF Len(cev) < MaxQueue THEN cev' = Append(cev, e)
  ELSE IF LossyEvents THEN cev' = cev ELSE FALSE

Establish ==
  /\ conn = "Creating"
  /\ conn' = "Up" /\ cid' = cid + 1
  /\ PushEvent([t |-> "Up", c |-> cid + 1])
  /\ UNCHANGED <<goVars, closing, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* a link that fails or drops, by itself or because the Go asked
Drop ==
  /\ conn /= "None"
  /\ closing \/ losses < MaxLoss
  /\ losses' = IF closing THEN losses ELSE losses + 1
  /\ conn' = "None" /\ closing' = FALSE
  /\ PushEvent([t |-> "Down", c |-> cid])
  /\ UNCHANGED <<goVars, cid, toBravo, toGo, bravoVars, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* Central::connect: WouldBlock while a connection is held
CentralConnect ==
  IF conn = "None"
  THEN /\ conn' = "Creating" /\ connecting' = TRUE /\ closing' = FALSE
  ELSE /\ connecting' = FALSE /\ UNCHANGED <<conn, closing>>

Disconnect == IF conn /= "None" THEN closing' = TRUE ELSE UNCHANGED closing

\* Central::write: refused off a live link, or for want of buffers
Write(p) ==
  \E ok \in BOOLEAN :
    IF ok /\ conn = "Up"
    THEN toBravo' = Push(toBravo, [paired |-> p, cid |-> cid])
    ELSE UNCHANGED toBravo

Writes == conn = "Up" /\ ~busy
WriteClaim(p) == IF Writes THEN toBravo' = Push(toBravo, [paired |-> p, cid |-> cid]) ELSE UNCHANGED toBravo

\* the central runs short of write buffers for a while
Busy == /\ ~busy /\ fails < MaxFail /\ busy' = TRUE /\ fails' = fails + 1
        /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, reboots, gStored, bStored>>
Unbusy == /\ busy /\ busy' = FALSE
        /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, reboots, gStored, bStored>>

\* ---------------------------------------------------------------- Go
Linked(u, s, pin) == u /\ (s = "Waiting" \/ (s = "Idle" /\ pin))

\* Go handlers are written as next-state relations over primed Go vars.
\* came_up
CameUp ==
  LET pairing == step = "Connecting"
      reconnecting == step = "Idle" /\ gPin
  IN /\ connecting' = FALSE /\ up' = TRUE
     /\ IF ~pairing /\ ~reconnecting
        THEN /\ Disconnect /\ UNCHANGED <<step, toBravo>>
        ELSE /\ step' = IF pairing THEN "Waiting" ELSE step
             /\ WriteClaim(gPin)
             /\ UNCHANGED closing
     /\ UNCHANGED <<gPin, refusal, glink, leaving, fwOwed, fwTried, asking, heard, forgotten>>

Release == TRUE

Leave(u, c) ==
  /\ leaving' = FALSE /\ fwOwed' = FALSE /\ fwTried' = FALSE
  /\ IF u \/ c THEN Disconnect ELSE UNCHANGED closing

\* went_down
WentDown ==
  /\ connecting' = FALSE /\ up' = FALSE
  /\ IF leaving
     THEN /\ leaving' = FALSE /\ fwOwed' = FALSE /\ fwTried' = FALSE
     ELSE UNCHANGED <<leaving, fwOwed, fwTried>>
  /\ IF step = "Waiting"
     THEN \* refuse(LinkLost): no connection left to disconnect
          IF asking
          THEN /\ asking' = FALSE /\ forgotten' = TRUE /\ step' = "Idle" /\ refusal' = "None"
          ELSE /\ step' = "Refused" /\ refusal' = "LinkLost" /\ UNCHANGED <<asking, forgotten>>
     ELSE UNCHANGED <<step, refusal, asking, forgotten>>
  /\ glink' = IF glink = "Up" THEN "Down" ELSE glink
  /\ UNCHANGED <<gPin, heard, closing, toBravo>>

\* take_health
TakeHealth(h) ==
  IF ~up THEN UNCHANGED <<goVars, closing, toBravo, actedOn>>
  ELSE IF leaving THEN
     /\ IF ~h.paired
        THEN /\ leaving' = FALSE /\ fwOwed' = FALSE /\ fwTried' = FALSE
             /\ Disconnect
        ELSE UNCHANGED <<leaving, fwOwed, fwTried, closing>>
     /\ actedOn' = IF h.cid = goCid THEN 0 ELSE h.cid
     /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, asking, heard, forgotten, phase, toBravo>>
  ELSE IF step = "Waiting" /\ ~h.paired THEN UNCHANGED <<goVars, closing, toBravo, actedOn>>
  ELSE IF step = "Idle" /\ gPin /\ ~h.paired THEN
     \* ask_again
     /\ gPin' = FALSE /\ glink' = "Down" /\ heard' = FALSE
     /\ asking' = TRUE /\ step' = "Waiting"
     /\ WriteClaim(FALSE)
     /\ actedOn' = IF h.cid = goCid THEN 0 ELSE h.cid
     /\ UNCHANGED <<refusal, connecting, up, leaving, fwOwed, fwTried, forgotten, phase, closing>>
  ELSE IF step = "Waiting" THEN
     /\ asking' = FALSE /\ gPin' = TRUE /\ step' = "Idle" /\ glink' = "Up" /\ heard' = TRUE
     /\ actedOn' = IF h.cid = goCid THEN 0 ELSE h.cid
     /\ UNCHANGED <<refusal, connecting, up, leaving, fwOwed, fwTried, forgotten, phase, closing, toBravo>>
  ELSE IF ~gPin THEN UNCHANGED <<goVars, closing, toBravo, actedOn>>
  ELSE /\ glink' = "Up" /\ heard' = TRUE /\ actedOn' = IF h.cid = goCid THEN 0 ELSE h.cid
       /\ UNCHANGED <<gPin, step, refusal, connecting, up, leaving, fwOwed, fwTried,
                      asking, forgotten, phase, closing, toBravo>>

GoEvent ==
  /\ phase = "events" /\ cev /= <<>>
  /\ cev' = Tail(cev)
  /\ CASE Head(cev).t = "Up" -> CameUp /\ goCid' = Head(cev).c /\ UNCHANGED <<found, foundQueued, fails, busy, reboots>>
       [] Head(cev).t = "Down" -> WentDown /\ UNCHANGED <<goCid, found, foundQueued, fails, busy, reboots>>
       [] OTHER -> /\ foundQueued' = FALSE
                   /\ found' = (found \/ step = "Scanning")
                   /\ UNCHANGED <<goCid, gPin, step, refusal, glink, connecting, up, leaving, fwOwed,
                                  fwTried, asking, heard, forgotten, closing, toBravo>>
  /\ UNCHANGED <<phase, conn, cid, toGo, bravoVars, losses, pilot, actedOn, sent, fails, busy, reboots>>

GoStart == phase = "idle" /\ phase' = "events" /\ sent' = FALSE
  /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
                 asking, heard, forgotten, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, found, foundQueued, fails, busy, reboots>>

GoEventsDone == phase = "events" /\ cev = <<>> /\ phase' = "frames"
  /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
                 asking, heard, forgotten, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoFrame ==
  /\ phase = "frames" /\ toGo /= <<>>
  /\ toGo' = Tail(toGo)
  /\ TakeHealth(Head(toGo))
  /\ UNCHANGED <<conn, cid, cev, bravoVars, losses, pilot, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoFramesDone == phase = "frames" /\ toGo = <<>> /\ phase' = "rest"
  /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
                 asking, heard, forgotten, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* refuse(): the ceilings of Connecting and Waiting
Refuse(r) ==
  /\ IF connecting \/ up THEN Disconnect ELSE UNCHANGED closing
  /\ IF asking
     THEN /\ asking' = FALSE /\ forgotten' = TRUE /\ step' = "Idle" /\ refusal' = "None"
     ELSE /\ step' = "Refused" /\ refusal' = r /\ UNCHANGED <<asking, forgotten>>

GoConnectCeiling ==
  /\ phase = "rest" /\ step = "Connecting"
  /\ Refuse("LinkLost")
  /\ UNCHANGED <<gPin, glink, connecting, up, leaving, fwOwed, fwTried, heard, phase,
                 conn, cid, cev, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoAnswerCeiling ==
  /\ phase = "rest" /\ step = "Waiting"
  /\ Refuse("NoAnswer")
  /\ UNCHANGED <<gPin, glink, connecting, up, leaving, fwOwed, fwTried, heard, phase,
                 conn, cid, cev, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoFarewellCeiling ==
  /\ phase = "rest" /\ leaving /\ fwTried
  /\ Leave(up, connecting)
  /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, asking, heard, forgotten, phase,
                 conn, cid, cev, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoHealthAge ==
  /\ heard /\ heard' = FALSE
  /\ UNCHANGED <<gPin, step, refusal, glink, connecting, up, leaving, fwOwed, fwTried,
                 asking, forgotten, phase, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* the rest of tick(): connect, reconnect, claim, farewell
GoRest ==
  /\ phase = "rest" /\ phase' = "idle"
  /\ LET wantConnect == (step = "Connecting" /\ ~connecting /\ ~up)
                        \/ (step = "Idle" /\ gPin /\ glink = "Down" /\ ~connecting /\ ~up)
     IN IF wantConnect
        THEN /\ CentralConnect
             /\ UNCHANGED <<toBravo, leaving, fwOwed, fwTried>>
        ELSE /\ UNCHANGED <<conn, connecting>>
             /\ IF leaving /\ fwOwed
                THEN /\ fwTried' = TRUE
                     /\ WriteClaim(FALSE) /\ fwOwed' = ~Writes
                     /\ UNCHANGED <<leaving, closing>>
                ELSE /\ IF Linked(up, step, gPin)
                        THEN WriteClaim(gPin)
                        ELSE UNCHANGED toBravo
                     /\ UNCHANGED <<leaving, fwOwed, fwTried, closing>>
  /\ UNCHANGED <<gPin, step, refusal, glink, up, asking, heard, forgotten,
                 cid, cev, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* the pilot: BRAVO row, a pick from the list, leaving the page, unpairing
PilotPair ==
  /\ pilot < MaxPilot /\ phase = "idle" /\ ~gPin /\ ~asking /\ ~leaving
  /\ step \in {"Idle", "Refused"}
  /\ pilot' = pilot + 1
  \* begin_pairing: end_pairing, then start_scan
  /\ step' = "Scanning" /\ refusal' = "None" /\ found' = FALSE
  /\ UNCHANGED <<gPin, glink, connecting, up, leaving, fwOwed, fwTried, asking, heard, forgotten, phase,
                 linkVars, toBravo, toGo, bravoVars, losses, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* the scan hears Bravo: a Found event behind whatever the queue holds
ScanFinds ==
  /\ step = "Scanning" /\ ~found /\ ~foundQueued
  /\ PushEvent([t |-> "Found", c |-> cid])
  /\ foundQueued' = TRUE
  /\ UNCHANGED <<goVars, conn, cid, closing, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, fails, busy, reboots>>

\* pair(): the pilot picks the Bravo hear() listed
PilotPick ==
  /\ phase = "idle" /\ step = "Scanning" /\ found /\ ~leaving
  /\ step' = "Connecting"
  /\ CentralConnect
  /\ UNCHANGED <<gPin, refusal, glink, up, leaving, fwOwed, fwTried, asking, heard, forgotten, phase,
                 cid, cev, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

PilotEndPairing ==
  /\ pilot < MaxPilot /\ phase = "idle" /\ step /= "Idle"
  /\ pilot' = pilot + 1
  /\ asking' = FALSE
  /\ IF step \in {"Connecting", "Waiting"} THEN Disconnect ELSE UNCHANGED closing
  /\ step' = "Idle" /\ refusal' = "None"
  /\ UNCHANGED <<gPin, glink, connecting, up, leaving, fwOwed, fwTried, heard, forgotten, phase,
                 conn, cid, cev, toBravo, toGo, bravoVars, losses, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

PilotUnpair ==
  /\ pilot < MaxPilot /\ phase = "idle" /\ gPin
  /\ pilot' = pilot + 1
  /\ LET farewell == Linked(up, step, gPin) /\ glink \in {"Up", "Down"}
     IN /\ gPin' = FALSE /\ glink' = "Down" /\ heard' = FALSE
        /\ IF farewell
           THEN /\ leaving' = TRUE /\ fwOwed' = TRUE /\ UNCHANGED closing
           ELSE /\ UNCHANGED <<leaving, fwOwed>>
                /\ IF connecting \/ up THEN Disconnect ELSE UNCHANGED closing
  /\ UNCHANGED <<step, refusal, connecting, up, fwTried, asking, forgotten, phase,
                 conn, cid, cev, toBravo, toGo, bravoVars, losses, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* ---------------------------------------------------------------- Bravo
Live(e) == e.used /\ conn = "Up" /\ e.cid = cid

\* forget_gone: central_of fails for the entry's connection
BravoForget ==
  /\ entry.used /\ ~Live(entry)
  /\ IF entry.asked THEN req' = FALSE ELSE UNCHANGED req
  /\ entry' = NoEntry
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bPin, offer, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* take(): Pairing::hear, then PeerService's answer to it
BravoTake ==
  /\ toBravo /= <<>>
  /\ toBravo' = Tail(toBravo)
  /\ LET c == Head(toBravo)
         known == entry.used /\ entry.cid = c.cid
         fresh == ~entry.used /\ conn = "Up" /\ c.cid = cid
         newc == fresh
         e0 == IF fresh THEN [used |-> TRUE, asked |-> FALSE, claimed |-> FALSE, cid |-> c.cid]
               ELSE entry
         \* Pairing::hear
         offer1 == IF ~bPin /\ offer /\ ~c.paired /\ newc THEN FALSE ELSE offer
         heardAs == IF bPin THEN (IF c.paired THEN "Pinned" ELSE "Unpinned")
                    ELSE IF offer1 THEN (IF c.paired THEN "Committed" ELSE "Awaited")
                    ELSE IF c.paired THEN "Stranger" ELSE "Asking"
         bPin1 == CASE heardAs = "Unpinned" -> FALSE
                    [] heardAs = "Committed" -> TRUE
                    [] OTHER -> bPin
         offer2 == IF heardAs = "Committed" THEN FALSE ELSE offer1
         req1 == IF heardAs = "Committed" THEN FALSE ELSE req
         \* PeerService::ask
         mayAsk == heardAs \in {"Unpinned", "Asking"} /\ ~e0.asked
                   /\ ~(e0.claimed /\ bPin1 /\ Live(e0))
         asked == mayAsk /\ ~req1
     IN IF ~(known \/ fresh)
        THEN UNCHANGED <<bravoVars>>
        ELSE /\ bPin' = bPin1 /\ offer' = offer2
             /\ req' = IF asked THEN TRUE ELSE req1
             /\ entry' = [e0 EXCEPT !.asked = e0.asked \/ asked,
                                    !.claimed = e0.claimed \/ heardAs \in {"Pinned", "Committed", "Stranger"}]
  /\ UNCHANGED <<goVars, linkVars, toGo, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

\* send_health to a Go that wrote a valid claim, on its live connection
BravoHealth ==
  /\ Live(entry) /\ ~sent
  /\ toGo' = Push(toGo, [paired |-> bPin \/ offer, cid |-> cid])
  /\ sent' = TRUE
  /\ UNCHANGED <<goVars, linkVars, toBravo, bravoVars, losses, pilot, actedOn, goCid, found, foundQueued, fails, busy, reboots>>

\* the press, through PeerService::answer
BravoPress ==
  /\ req /\ offer' = TRUE /\ req' = FALSE
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bPin, entry, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

BravoRequestExpires ==
  /\ req /\ req' = FALSE
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bPin, offer, entry, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

BravoOfferExpires ==
  /\ offer /\ offer' = FALSE
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bPin, req, entry, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots>>

GoTick == GoStart \/ GoEvent \/ GoEventsDone \/ GoFrame \/ GoFramesDone \/ GoRest
Next ==
  \/ GoTick \/ GoConnectCeiling \/ GoAnswerCeiling \/ GoFarewellCeiling \/ GoHealthAge
  \/ PilotPair \/ ScanFinds \/ PilotPick \/ PilotEndPairing \/ PilotUnpair
  \/ Establish \/ Drop \/ Busy \/ Unbusy
  \/ BravoForget \/ BravoTake \/ BravoHealth \/ BravoPress
  \/ BravoRequestExpires \/ BravoOfferExpires



\* settings reach flash later: LagSave leaves a pin in RAM until a Save
Persist ==
  IF LagSave THEN UNCHANGED <<gStored, bStored>>
  ELSE gStored' = gPin' /\ bStored' = bPin'

SaveGo == LagSave /\ gStored /= gPin /\ gStored' = gPin
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots, bStored>>
SaveBravo == LagSave /\ bStored /= bPin /\ bStored' = bPin
  /\ UNCHANGED <<goVars, linkVars, toBravo, toGo, bravoVars, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, reboots, gStored>>

\* the Go restarts: RAM is lost, the stored pin comes back, its link drops
GoReboot ==
  /\ reboots < MaxReboot /\ reboots' = reboots + 1
  /\ gPin' = gStored /\ step' = "Idle" /\ refusal' = "None" /\ glink' = "Down"
  /\ connecting' = FALSE /\ up' = FALSE /\ leaving' = FALSE /\ fwOwed' = FALSE /\ fwTried' = FALSE
  /\ asking' = FALSE /\ heard' = FALSE /\ forgotten' = FALSE /\ phase' = "idle"
  /\ conn' = "None" /\ closing' = FALSE /\ cev' = <<>> /\ toGo' = <<>>
  /\ found' = FALSE /\ foundQueued' = FALSE /\ busy' = FALSE
  /\ UNCHANGED <<cid, toBravo, bravoVars, losses, pilot, actedOn, goCid, sent, fails, gStored, bStored>>

\* Bravo restarts: its request, offer and connections go, the stored pin comes back
BravoReboot ==
  /\ reboots < MaxReboot /\ reboots' = reboots + 1
  /\ bPin' = bStored /\ req' = FALSE /\ offer' = FALSE /\ entry' = NoEntry /\ toBravo' = <<>>
  /\ conn' = "None" /\ closing' = FALSE
  /\ IF conn /= "None" THEN PushEvent([t |-> "Down", c |-> cid]) ELSE UNCHANGED cev
  /\ UNCHANGED <<goVars, cid, toGo, losses, pilot, actedOn, goCid, sent, found, foundQueued, fails, busy, gStored, bStored>>

P == IF LagSave THEN UNCHANGED <<gStored, bStored>> ELSE gStored' = gPin' /\ bStored' = bPin'
Fairness ==
  /\ WF_vars(GoTick /\ P)
  /\ SF_vars(GoConnectCeiling /\ P) /\ SF_vars(GoAnswerCeiling /\ P) /\ SF_vars(GoFarewellCeiling /\ P)
  /\ SF_vars(Establish /\ P) /\ WF_vars(Unbusy /\ P)
  /\ WF_vars(Drop /\ closing /\ P)
  /\ WF_vars(BravoForget /\ P) /\ WF_vars(BravoTake /\ P) /\ SF_vars(BravoHealth /\ P)

NextPersisted == Next /\ P
FullNext == NextPersisted \/ SaveGo \/ SaveBravo \/ (GoReboot \/ BravoReboot)

Spec == Init /\ [][FullNext]_vars /\ Fairness /\ WF_vars(SaveGo) /\ WF_vars(SaveBravo)

\* ---------------------------------------------------------------- properties
TypeOK ==
  /\ step \in {"Idle", "Scanning", "Connecting", "Waiting", "Refused"}
  /\ glink \in {"Down", "Up"}

\* the Go folds traffic only from a Bravo it holds the pin of
UpOnlyPinned == glink = "Up" => gPin

DownPending == \E i \in 1..Len(cev) : cev[i].t = "Down"

\* the Go never believes in a link that is gone with no Down left to read
UpIsReal == up => (conn = "Up" \/ DownPending)
ConnectingIsReal == connecting => (conn /= "None" \/ DownPending)

\* every health the Go acts on came over the link it is on
ActsOnOwnLink == actedOn = 0

\* a paired Go whose Bravo holds its pin gets back to a live link
Reconnects == (gPin /\ bPin /\ step = "Idle") ~> (glink = "Up" \/ ~gPin \/ ~bPin)
WaitingEnds == step = "Waiting" ~> step /= "Waiting"
LeavingEnds == leaving ~> ~leaving
\* a pin held on one side alone is settled
HalfPinSettles == (gPin /\ ~bPin) ~> (~gPin \/ bPin)
=============================================================================
