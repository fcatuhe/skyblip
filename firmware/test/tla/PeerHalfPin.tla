--------------------------- MODULE PeerHalfPin ---------------------------
(* Browser-initiated Tango pairing across Go (ConfigService + BravoService)
   and Bravo (ConfigService + PeerService + Pairing) from every initial pin
   state (unpaired, Go-only pin, Bravo-only pin, both pinned), including
   BLE link drops. *)
EXTENDS Naturals, Sequences

CONSTANTS
  BravoArmsWhenPinned,  \* TRUE: Bravo always arms acceptance_ on Pair(go)
  GoRequiresConfirmed,  \* TRUE: Go answers immediate Paired only when link = "Up"
  GoReusesLiveLink,     \* TRUE: Go keeps an already-up link to the same Bravo
  MaxLoss

VARIABLES
  gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
  conn, cid, closing, scanning, cev, toB, toG,
  bPin, bReq, bOffer, bAccept, bEntry,
  browser, bVerdict, gVerdict,
  losses, falsePaired

vars == <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
          conn, cid, closing, scanning, cev, toB, toG,
          bPin, bReq, bOffer, bAccept, bEntry,
          browser, bVerdict, gVerdict, losses, falsePaired>>

NoEntry == [used |-> FALSE, asked |-> FALSE, claimed |-> FALSE, cid |-> 0]
MaxQ == 3
Push(q, e) == IF Len(q) < MaxQ THEN Append(q, e) ELSE q

Init ==
  /\ gPin \in BOOLEAN
  /\ bPin \in BOOLEAN
  /\ gStep = "Idle" /\ gLink = "Down" /\ gConnecting = FALSE /\ gUp = FALSE
  /\ gLeaving = FALSE /\ gFwOwed = FALSE /\ gOwed = FALSE
  /\ gSeekDue = FALSE /\ gWanted = FALSE /\ gAsking = FALSE
  /\ conn = "None" /\ cid = 0 /\ closing = FALSE /\ scanning = FALSE /\ cev = <<>>
  /\ toB = <<>> /\ toG = <<>>
  /\ bReq = FALSE /\ bOffer = FALSE /\ bAccept = FALSE /\ bEntry = NoEntry
  /\ browser = "idle" /\ bVerdict = "none" /\ gVerdict = "none"
  /\ losses = 0 /\ falsePaired = FALSE

BrowserArmBravo ==
  /\ browser = "idle"
  /\ browser' = "arming"
  /\ IF ~BravoArmsWhenPinned /\ bPin
     THEN /\ bVerdict' = "paired"
          /\ UNCHANGED bAccept
     ELSE /\ bVerdict' = "pair"
          /\ bAccept' = TRUE
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bEntry,
                 gVerdict, losses, falsePaired>>

BrowserCommandGo ==
  /\ browser = "arming" /\ bVerdict /= "none"
  /\ IF bVerdict /= "pair"
     THEN /\ browser' = "failed"
          /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                         conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                         bVerdict, gVerdict, losses, falsePaired>>
     ELSE /\ browser' = "pairing"
          /\ LET immediate == gPin /\ (~GoRequiresConfirmed \/ gLink = "Up")
                 reuseIdle == GoReusesLiveLink /\ gPin /\ gStep = "Idle" /\ gUp /\ gLink = "Down"
                 reuseWaiting == GoReusesLiveLink /\ gStep = "Waiting" /\ gUp
                 needFarewell == gPin /\ gUp /\ gStep = "Idle"
             IN
             IF immediate THEN
               /\ gVerdict' = "paired"
               /\ falsePaired' = (falsePaired \/ (~bPin /\ ~bOffer))
               /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                              conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry, bVerdict, losses>>
             ELSE IF reuseIdle THEN
               /\ gVerdict' = "pair"
               /\ gOwed' = TRUE /\ gAsking' = FALSE
               /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gSeekDue, gWanted,
                              conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry, bVerdict, losses, falsePaired>>
             ELSE IF reuseWaiting THEN
               /\ gVerdict' = "pair"
               /\ gOwed' = TRUE /\ gAsking' = FALSE
               /\ toB' = IF conn = "Up" THEN Push(toB, [p |-> FALSE, c |-> cid]) ELSE toB
               /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gSeekDue, gWanted,
                              conn, cid, closing, scanning, cev, toG, bPin, bReq, bOffer, bAccept, bEntry, bVerdict, losses, falsePaired>>
             ELSE
               /\ gVerdict' = "pair"
               /\ gOwed' = TRUE /\ gAsking' = FALSE /\ gWanted' = TRUE /\ gSeekDue' = TRUE
               /\ scanning' = IF gStep = "Scanning" THEN FALSE ELSE scanning
               /\ IF gPin THEN
                    /\ gPin' = FALSE /\ gLink' = "Down"
                    /\ IF needFarewell THEN
                         /\ gLeaving' = TRUE /\ gFwOwed' = TRUE /\ UNCHANGED closing
                       ELSE
                         /\ closing' = IF (gConnecting \/ gUp) /\ conn /= "None" THEN TRUE ELSE closing
                         /\ UNCHANGED <<gLeaving, gFwOwed>>
                  ELSE
                    /\ UNCHANGED <<gPin, gLink, gLeaving, gFwOwed>>
                    /\ closing' = IF gStep \in {"Connecting", "Waiting"} /\ conn /= "None" THEN TRUE ELSE closing
               /\ gStep' = "Idle"
               /\ UNCHANGED <<gConnecting, gUp, conn, cid, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry, bVerdict, losses, falsePaired>>

BrowserHearGo ==
  /\ browser = "pairing" /\ gVerdict \notin {"none", "pair"}
  /\ browser' = IF gVerdict = "paired" THEN "reading" ELSE "failed"
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 bVerdict, gVerdict, losses, falsePaired>>

BrowserReadBack ==
  /\ browser = "reading" /\ bPin
  /\ browser' = "done"
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 bVerdict, gVerdict, losses, falsePaired>>

Establish ==
  /\ conn = "Creating" /\ ~closing /\ toG = <<>>
  /\ conn' = "Up" /\ cid' = cid + 1
  /\ cev' = Push(cev, "Up")
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 closing, scanning, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

Drop ==
  /\ conn /= "None" /\ (closing \/ losses < MaxLoss)
  /\ losses' = IF closing THEN losses ELSE losses + 1
  /\ conn' = "None" /\ closing' = FALSE
  /\ cev' = Push(cev, "Down")
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 cid, scanning, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, falsePaired>>

ScanFinds ==
  /\ scanning /\ Len(cev) < MaxQ
  /\ ~\E i \in 1..Len(cev) : cev[i] = "Found"
  /\ cev' = Append(cev, "Found")
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

GoSeek ==
  /\ gSeekDue /\ ~gLeaving
  /\ gSeekDue' = FALSE /\ gStep' = "Scanning" /\ scanning' = TRUE
  /\ UNCHANGED <<gPin, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gWanted, gAsking,
                 conn, cid, closing, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

GoConnect ==
  /\ cev = <<>> /\ toG = <<>>
  /\ ~gConnecting /\ ~gUp
  /\ (gStep = "Connecting" \/ (gStep = "Idle" /\ gPin /\ gLink = "Down"))
  /\ IF conn = "None"
     THEN conn' = "Creating" /\ gConnecting' = TRUE /\ closing' = FALSE
     ELSE gConnecting' = FALSE /\ UNCHANGED <<conn, closing>>
  /\ UNCHANGED <<gPin, gStep, gLink, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 cid, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

GoTakeEvent ==
  /\ cev /= <<>>
  /\ cev' = Tail(cev)
  /\ CASE Head(cev) = "Found" ->
       IF gStep = "Scanning" /\ gWanted THEN
         /\ scanning' = FALSE /\ gWanted' = FALSE /\ gStep' = "Connecting"
         /\ IF conn = "None"
            THEN conn' = "Creating" /\ gConnecting' = TRUE /\ closing' = FALSE
            ELSE gConnecting' = FALSE /\ UNCHANGED <<conn, closing>>
         /\ UNCHANGED <<gPin, gLink, gUp, gLeaving, gFwOwed, gOwed, gAsking, toB, gVerdict>>
       ELSE
         UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gWanted, gAsking,
                     conn, closing, scanning, toB, gVerdict>>
     [] Head(cev) = "Up" ->
       /\ gConnecting' = FALSE /\ gUp' = TRUE
       /\ LET pairing == gStep = "Connecting"
              reconn == gStep = "Idle" /\ gPin
          IN IF ~pairing /\ ~reconn THEN
               /\ closing' = IF conn /= "None" THEN TRUE ELSE closing
               /\ UNCHANGED <<gStep, toB>>
             ELSE
               /\ gStep' = IF pairing THEN "Waiting" ELSE gStep
               /\ toB' = IF conn = "Up" THEN Push(toB, [p |-> gPin, c |-> cid]) ELSE toB
               /\ UNCHANGED closing
       /\ UNCHANGED <<gPin, gLink, gLeaving, gFwOwed, gOwed, gWanted, gAsking, conn, scanning, gVerdict>>
     [] OTHER ->
       /\ gConnecting' = FALSE /\ gUp' = FALSE
       /\ IF gLeaving THEN gLeaving' = FALSE /\ gFwOwed' = FALSE ELSE UNCHANGED <<gLeaving, gFwOwed>>
       /\ IF gStep = "Waiting" THEN
            /\ gWanted' = FALSE
            /\ gVerdict' = IF gOwed THEN "link_lost" ELSE gVerdict
            /\ gOwed' = FALSE
            /\ gStep' = IF gAsking THEN "Idle" ELSE "Refused"
            /\ gAsking' = FALSE
          ELSE IF gStep = "Idle" /\ gOwed /\ ~gSeekDue THEN
            /\ gVerdict' = "link_lost"
            /\ gOwed' = FALSE
            /\ UNCHANGED <<gStep, gWanted, gAsking>>
          ELSE UNCHANGED <<gStep, gOwed, gWanted, gAsking, gVerdict>>
       /\ gLink' = IF gLink = "Up" THEN "Down" ELSE gLink
       /\ UNCHANGED <<gPin, conn, closing, scanning, toB>>
  /\ UNCHANGED <<gSeekDue, cid, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, losses, falsePaired>>

GoTakeHealth ==
  /\ cev = <<>> /\ toG /= <<>>
  /\ toG' = Tail(toG)
  /\ LET h == Head(toG) IN
     IF ~gUp THEN
       UNCHANGED <<gPin, gStep, gLink, gLeaving, gFwOwed, gOwed, gWanted, gAsking, closing, toB, gVerdict, falsePaired>>
     ELSE IF gLeaving THEN
       IF ~h.p THEN
         /\ gLeaving' = FALSE /\ gFwOwed' = FALSE
         /\ closing' = IF conn /= "None" THEN TRUE ELSE closing
         /\ UNCHANGED <<gPin, gStep, gLink, gOwed, gWanted, gAsking, toB, gVerdict, falsePaired>>
       ELSE
         UNCHANGED <<gPin, gStep, gLink, gLeaving, gFwOwed, gOwed, gWanted, gAsking, closing, toB, gVerdict, falsePaired>>
     ELSE IF gStep = "Waiting" /\ ~h.p THEN
       UNCHANGED <<gPin, gStep, gLink, gLeaving, gFwOwed, gOwed, gWanted, gAsking, closing, toB, gVerdict, falsePaired>>
     ELSE IF gStep = "Idle" /\ gPin /\ ~h.p THEN
       /\ gPin' = FALSE /\ gLink' = "Down" /\ gAsking' = ~gOwed /\ gStep' = "Waiting"
       /\ toB' = IF conn = "Up" THEN Push(toB, [p |-> FALSE, c |-> cid]) ELSE toB
       /\ UNCHANGED <<gLeaving, gFwOwed, gOwed, gWanted, closing, gVerdict, falsePaired>>
     ELSE IF gStep = "Waiting" /\ h.p THEN
       /\ gAsking' = FALSE /\ gPin' = TRUE /\ gStep' = "Idle" /\ gLink' = "Up"
       /\ gVerdict' = IF gOwed THEN "paired" ELSE gVerdict
       /\ falsePaired' = (falsePaired \/ (gOwed /\ ~bPin /\ ~bOffer))
       /\ gOwed' = FALSE
       /\ UNCHANGED <<gLeaving, gFwOwed, gWanted, closing, toB>>
     ELSE IF gPin /\ h.p THEN
       /\ gLink' = "Up"
       /\ gVerdict' = IF gOwed THEN "paired" ELSE gVerdict
       /\ falsePaired' = (falsePaired \/ (gOwed /\ ~bPin /\ ~bOffer))
       /\ gOwed' = FALSE
       /\ UNCHANGED <<gPin, gStep, gLeaving, gFwOwed, gWanted, gAsking, closing, toB>>
     ELSE
       UNCHANGED <<gPin, gStep, gLink, gLeaving, gFwOwed, gOwed, gWanted, gAsking, closing, toB, gVerdict, falsePaired>>
  /\ UNCHANGED <<gConnecting, gUp, gSeekDue, conn, cid, scanning, cev, bPin, bReq, bOffer, bAccept, bEntry, browser, bVerdict, losses>>

GoSendClaim ==
  /\ cev = <<>> /\ toG = <<>>
  /\ conn = "Up" /\ gUp /\ Len(toB) = 0
  /\ IF gLeaving /\ gFwOwed THEN
       /\ toB' = Append(toB, [p |-> FALSE, c |-> cid])
       /\ gFwOwed' = FALSE
     ELSE IF gStep = "Waiting" \/ (gStep = "Idle" /\ gPin) THEN
       /\ toB' = Append(toB, [p |-> gPin, c |-> cid])
       /\ UNCHANGED gFwOwed
     ELSE FALSE
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

GoFarewellTimeout ==
  /\ gLeaving /\ ~gFwOwed /\ Len(toB) = 0 /\ Len(toG) = 0
  /\ gLeaving' = FALSE
  /\ closing' = IF conn /= "None" THEN TRUE ELSE closing
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

GoAnswerTimeout ==
  /\ (gStep = "Waiting" \/ (gStep = "Idle" /\ gPin /\ gLink = "Down" /\ ~gSeekDue))
  /\ gOwed /\ ~bOffer /\ ~bAccept /\ Len(toB) = 0 /\ Len(toG) = 0 /\ Len(cev) = 0
  /\ gVerdict' = "no_answer"
  /\ gOwed' = FALSE
  /\ IF gStep = "Waiting" THEN
       /\ gWanted' = FALSE
       /\ gStep' = IF gAsking THEN "Idle" ELSE "Refused"
       /\ gAsking' = FALSE
     ELSE
       UNCHANGED <<gStep, gWanted, gAsking>>
  /\ closing' = IF conn /= "None" THEN TRUE ELSE closing
  /\ UNCHANGED <<gPin, gLink, gConnecting, gUp, gLeaving, gFwOwed, gSeekDue,
                 conn, cid, scanning, cev, toB, toG, bPin, bReq, bOffer, bAccept, bEntry,
                 browser, bVerdict, losses, falsePaired>>

LiveEntry == bEntry.used /\ conn = "Up" /\ bEntry.cid = cid

BravoForget ==
  /\ bEntry.used /\ ~LiveEntry
  /\ bReq' = IF bEntry.asked THEN FALSE ELSE bReq
  /\ bEntry' = NoEntry
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toB, toG, bPin, bOffer, bAccept,
                 browser, bVerdict, gVerdict, losses, falsePaired>>

BravoTakeAndAccept ==
  /\ toB /= <<>>
  /\ toB' = Tail(toB)
  /\ LET c == Head(toB)
         known == bEntry.used /\ bEntry.cid = c.c /\ conn = "Up" /\ c.c = cid
         fresh == ~bEntry.used /\ conn = "Up" /\ c.c = cid
         e0 == IF fresh THEN [used |-> TRUE, asked |-> FALSE, claimed |-> FALSE, cid |-> c.c] ELSE bEntry
         offer1 == IF ~bPin /\ bOffer /\ ~c.p /\ fresh THEN FALSE ELSE bOffer
         heard == IF bPin THEN (IF c.p THEN "Pinned" ELSE "Unpinned")
                  ELSE IF offer1 THEN (IF c.p THEN "Committed" ELSE "Awaited")
                  ELSE IF c.p THEN "Stranger" ELSE "Asking"
         bPin1 == CASE heard = "Unpinned" -> FALSE
                    [] heard = "Committed" -> TRUE
                    [] OTHER -> bPin
         offer2 == IF heard = "Committed" THEN FALSE ELSE offer1
         req1 == IF heard = "Committed" THEN FALSE ELSE bReq
         mayAsk == heard \in {"Unpinned", "Asking"} /\ ~e0.asked /\ ~(e0.claimed /\ bPin1 /\ LiveEntry)
         asked == mayAsk /\ ~req1
         req2 == IF asked THEN TRUE ELSE req1
         answered == bAccept /\ req2
         offer3 == IF answered THEN TRUE ELSE offer2
         req3 == IF answered THEN FALSE ELSE req2
         accept1 == IF answered THEN FALSE ELSE bAccept
         e1 == [e0 EXCEPT !.asked = e0.asked \/ asked,
                          !.claimed = e0.claimed \/ heard \in {"Pinned", "Committed", "Stranger"}]
     IN IF ~(known \/ fresh) THEN
          UNCHANGED <<bPin, bReq, bOffer, bAccept, bEntry, toG>>
        ELSE
          /\ bPin' = bPin1 /\ bOffer' = offer3 /\ bReq' = req3 /\ bAccept' = accept1 /\ bEntry' = e1
          /\ toG' = Push(toG, [p |-> bPin1 \/ offer3, c |-> cid])
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, browser, bVerdict, gVerdict, losses, falsePaired>>

BravoAcceptStanding ==
  /\ bAccept /\ bReq
  /\ bOffer' = TRUE /\ bReq' = FALSE /\ bAccept' = FALSE
  /\ toG' = IF LiveEntry THEN Push(toG, [p |-> TRUE, c |-> cid]) ELSE toG
  /\ UNCHANGED <<gPin, gStep, gLink, gConnecting, gUp, gLeaving, gFwOwed, gOwed, gSeekDue, gWanted, gAsking,
                 conn, cid, closing, scanning, cev, toB, bPin, bEntry, browser, bVerdict, gVerdict, losses, falsePaired>>

Next ==
  \/ BrowserArmBravo \/ BrowserCommandGo \/ BrowserHearGo \/ BrowserReadBack
  \/ Establish \/ Drop \/ ScanFinds
  \/ GoSeek \/ GoConnect \/ GoTakeEvent \/ GoTakeHealth \/ GoSendClaim
  \/ GoFarewellTimeout \/ GoAnswerTimeout
  \/ BravoForget \/ BravoTakeAndAccept \/ BravoAcceptStanding

Fairness ==
  /\ WF_vars(BrowserArmBravo) /\ WF_vars(BrowserCommandGo)
  /\ WF_vars(BrowserHearGo) /\ WF_vars(BrowserReadBack)
  /\ WF_vars(Establish) /\ WF_vars(Drop /\ closing) /\ WF_vars(ScanFinds)
  /\ WF_vars(GoSeek) /\ WF_vars(GoConnect)
  /\ WF_vars(GoTakeEvent) /\ WF_vars(GoTakeHealth) /\ WF_vars(GoSendClaim)
  /\ WF_vars(GoFarewellTimeout) /\ WF_vars(GoAnswerTimeout)
  /\ WF_vars(BravoForget) /\ WF_vars(BravoTakeAndAccept) /\ WF_vars(BravoAcceptStanding)

Spec == Init /\ [][Next]_vars /\ Fairness

HalfPinPairsCleanly == losses = 0 => browser /= "failed"
NoFalsePaired == ~falsePaired
PinnedNeverRefused == gPin => gStep /= "Refused"
BrowserFinishes == losses = 0 => <>(browser = "done" /\ gPin /\ bPin)
=============================================================================
