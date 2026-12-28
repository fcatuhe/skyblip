--------------------------- MODULE PeerLinkPair ---------------------------
\* The pairing a phone starts on the Go (config_pair.cpp start_pairing,
\* bravo.cpp pair_with, seek, answer_link) beside the pilot's BRAVO page
\* (screen_bravo.cpp, pages/bravo.cpp), against two Bravos X and Y
\* (pairing.cpp, peer.cpp take/ask/forget_gone) over one central link
\* (zephyr/central.cpp). The loop pass runs config, then screen, then bravo.
\* The whole world is one record s, so every action is s' = F(s).
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS MaxReq, MaxPilot, MaxLoss, MaxFind, MaxQueue, MaxGone, RaceUp, PinOne, SamePass, CheckAddress, GuardPending, TrackSlot, GuardSlot

Bravos == {"X", "Y"}
None == "none"

VARIABLE s

NoEntry == [used |-> FALSE, asked |-> FALSE, claimed |-> FALSE, cid |-> 0]

Init == s = [
  \* Go: BravoService
  pin |-> IF PinOne THEN "X" ELSE None, step |-> "Idle", refusal |-> "None", link |-> "Down",
  connecting |-> FALSE, up |-> FALSE, discarding |-> FALSE, leaving |-> FALSE, fwOwed |-> FALSE, fwTried |-> FALSE,
  asking |-> FALSE, pw |-> None, found |-> {}, wanted |-> None, seekDue |-> FALSE,
  reserved |-> TrackSlot /\ PinOne,
  owed |-> FALSE, owedFor |-> 0,
  \* Go: ConfigService pairing
  cpeer |-> 0, creq |-> None, creqId |-> 0,
  \* central link
  conn |-> "None", caddr |-> "X", cid |-> 0, closing |-> FALSE, scan |-> FALSE,
  cev |-> <<>>, toB |-> <<>>, toG |-> <<>>,
  \* Bravos
  bpin |-> [b \in Bravos |-> PinOne /\ b = "X"], breq |-> [b \in Bravos |-> FALSE],
  boffer |-> [b \in Bravos |-> FALSE], ent |-> [b \in Bravos |-> NoEntry],
  \* pass and bounds
  phase |-> "config", fresh |-> FALSE, nreq |-> 0, tags |-> <<>>, pilot |-> 0, losses |-> 0, finds |-> 0, gone |-> 0,
  \* ghosts
  verdicts |-> <<>>, misAttributed |-> FALSE, wrongPin |-> FALSE, waitAddr |-> None]

Push(q, e) == IF Len(q) < MaxQueue THEN Append(q, e) ELSE q

\* ---------------------------------------------------------------- central
Disconnect(w) == IF w.conn /= "None" THEN [w EXCEPT !.closing = TRUE] ELSE w
StopScan(w) == [w EXCEPT !.scan = FALSE]
Connect(w, a) ==
  IF w.conn = "None"
  THEN [w EXCEPT !.conn = "Creating", !.caddr = a, !.connecting = TRUE, !.closing = FALSE]
  ELSE [w EXCEPT !.connecting = FALSE]
WriteClaim(w, p) ==
  IF w.conn = "Up" THEN [w EXCEPT !.toB = Push(@, [p |-> p, c |-> w.cid])] ELSE w

\* ---------------------------------------------------------------- config
PairingEnded(w, v) ==
  IF w.cpeer = 0 THEN w
  ELSE [w EXCEPT !.cpeer = 0,
                 !.verdicts = Append(@, [r |-> w.cpeer, v |-> v, pin |-> w.pin, tag |-> w.tags[w.cpeer]]),
                 !.misAttributed = @ \/ w.owedFor /= w.cpeer]

\* ---------------------------------------------------------------- Go
Linked(w) == w.up /\ ~w.discarding /\ (w.step = "Waiting" \/ (w.step = "Idle" /\ w.pin /= None))

AnswerLink(w, v) ==
  IF ~w.owed THEN w
  ELSE IF GuardPending /\ w.creq /= None THEN [w EXCEPT !.owed = FALSE]
  ELSE PairingEnded([w EXCEPT !.owed = FALSE], v)

ReleaseUnlessPaired(w) ==
  IF ~TrackSlot THEN w
  ELSE IF GuardSlot THEN
    IF w.pin = None /\ ~w.leaving /\ ~w.seekDue /\ w.step \notin {"Scanning", "Connecting", "Waiting"}
    THEN [w EXCEPT !.reserved = FALSE] ELSE w
  ELSE
    IF w.pin = None THEN [w EXCEPT !.reserved = FALSE] ELSE w

EndPairing(w) ==
  LET w1 == [w EXCEPT !.asking = FALSE]
      w2 == IF w1.step = "Scanning" THEN StopScan(w1) ELSE w1
      w3 == IF w2.step \in {"Connecting", "Waiting"} THEN Disconnect(w2) ELSE w2
      w4 == IF GuardSlot
            THEN ReleaseUnlessPaired([w3 EXCEPT !.step = "Idle", !.refusal = "None",
                                                !.wanted = None, !.seekDue = FALSE])
            ELSE [ReleaseUnlessPaired([w3 EXCEPT !.step = "Idle", !.refusal = "None"])
                    EXCEPT !.wanted = None, !.seekDue = FALSE]
  IN AnswerLink(w4, "Cancelled")

StartScan(w) ==
  [w EXCEPT !.scan = TRUE, !.step = "Scanning", !.refusal = "None", !.reserved = TrackSlot]

BeginPairing(w) ==
  IF w.pin /= None \/ w.asking THEN w
  ELSE StartScan([EndPairing(w) EXCEPT !.found = {}])

Pick(w, a) ==
  Connect([StopScan(w) EXCEPT !.wanted = None, !.pw = a, !.step = "Connecting"], a)

DropPin(w) == [w EXCEPT !.pin = None, !.link = "Down"]

Unpair(w) ==
  IF w.pin = None THEN w
  ELSE LET farewell == Linked(w)
           w1 == DropPin(w)
       IN IF farewell THEN [w1 EXCEPT !.leaving = TRUE, !.fwOwed = TRUE]
          ELSE ReleaseUnlessPaired(IF w.connecting \/ w.up THEN Disconnect(w1) ELSE w1)

PairWith(w, tag, id) ==
  LET w0 == [w EXCEPT !.owed = FALSE]
  IN IF w0.pin = tag THEN AnswerLink([w0 EXCEPT !.owed = TRUE, !.owedFor = id], "Paired")
     ELSE IF GuardSlot
     THEN Unpair([EndPairing(w0) EXCEPT !.owed = TRUE, !.owedFor = id, !.wanted = tag,
                                        !.seekDue = TRUE])
     ELSE [Unpair(EndPairing(w0)) EXCEPT !.owed = TRUE, !.owedFor = id, !.wanted = tag,
                                         !.seekDue = TRUE]

Seek(w) == StartScan([w EXCEPT !.seekDue = FALSE, !.found = {}])

Refuse(w, r) ==
  LET w1 == IF w.step = "Scanning" THEN StopScan(w) ELSE w
      w2 == IF w1.connecting \/ w1.up THEN Disconnect(w1) ELSE w1
      w3 == AnswerLink([w2 EXCEPT !.wanted = None], r)
  IN IF w3.asking THEN ReleaseUnlessPaired([w3 EXCEPT !.asking = FALSE, !.step = "Idle", !.refusal = "None"])
     ELSE ReleaseUnlessPaired([w3 EXCEPT !.step = "Refused", !.refusal = r])

Leave(w) ==
  LET w1 == Disconnect([w EXCEPT !.leaving = FALSE, !.fwOwed = FALSE, !.fwTried = FALSE])
  IN IF GuardSlot THEN ReleaseUnlessPaired(w1)
     ELSE IF w1.step = "Idle" THEN ReleaseUnlessPaired(w1) ELSE w1

Hear(w, a) ==
  IF w.step /= "Scanning" THEN w
  ELSE IF w.wanted /= None THEN (IF a = w.wanted THEN Pick(w, a) ELSE w)
  ELSE [w EXCEPT !.found = @ \cup {a}]

CameUp(w, a) ==
  LET w1 == [w EXCEPT !.connecting = FALSE, !.up = TRUE]
      pairing == w.step = "Connecting" /\ (~CheckAddress \/ a = w.pw)
      reconnecting == w.step = "Idle" /\ w.pin /= None /\ (~CheckAddress \/ a = w.pin)
  IN IF ~pairing /\ ~reconnecting THEN Disconnect([w1 EXCEPT !.discarding = CheckAddress])
     ELSE LET w2 == IF pairing THEN [w1 EXCEPT !.step = "Waiting", !.waitAddr = a, !.discarding = FALSE]
                    ELSE [w1 EXCEPT !.discarding = FALSE]
          IN WriteClaim(w2, w2.pin /= None)

WentDown(w) ==
  LET w1 == [w EXCEPT !.connecting = FALSE, !.up = FALSE, !.discarding = FALSE]
      w2 == IF w1.leaving THEN Leave(w1) ELSE w1
      w3 == IF w2.step = "Waiting" THEN Refuse(w2, "LinkLost") ELSE w2
  IN IF w3.link = "Up" THEN [w3 EXCEPT !.link = "Down"] ELSE w3

AskAgain(w) ==
  WriteClaim([DropPin(w) EXCEPT !.pw = w.pin, !.asking = TRUE, !.step = "Waiting",
                                !.waitAddr = w.pin], FALSE)

TakeHealth(w, h) ==
  IF ~w.up \/ w.discarding THEN w
  ELSE IF w.leaving THEN (IF ~h.p THEN Leave(w) ELSE w)
  ELSE IF w.step = "Waiting" /\ ~h.p THEN w
  ELSE IF w.step = "Idle" /\ w.pin /= None /\ ~h.p THEN AskAgain(w)
  ELSE LET w1 == IF w.step = "Waiting"
                 THEN AnswerLink([w EXCEPT !.asking = FALSE, !.pin = w.pw, !.step = "Idle",
                                           !.link = "Up", !.wrongPin = @ \/ h.a /= w.pw], "Paired")
                 ELSE w
       IN IF w1.pin = None THEN w1 ELSE [w1 EXCEPT !.link = "Up"]

\* tick(): the request, the seek, the events, the frames, then the rest
GoStart ==
  /\ s.phase = "bravo"
  /\ LET w1 == IF s.creq /= None THEN PairWith([s EXCEPT !.creq = None], s.creq, s.creqId) ELSE s
         w2 == IF w1.seekDue /\ ~w1.leaving THEN Seek(w1) ELSE w1
     IN s' = [w2 EXCEPT !.phase = "events"]

GoEvent ==
  /\ s.phase = "events" /\ s.cev /= <<>>
  /\ LET e == Head(s.cev)
         w == [s EXCEPT !.cev = Tail(@)]
     IN s' = CASE e.t = "Up" -> CameUp(w, e.a)
               [] e.t = "Down" -> WentDown(w)
               [] OTHER -> Hear(w, e.a)

GoEventsDone == s.phase = "events" /\ s.cev = <<>> /\ s' = [s EXCEPT !.phase = "frames"]

GoFrame ==
  /\ s.phase = "frames" /\ s.toG /= <<>>
  /\ s' = TakeHealth([s EXCEPT !.toG = Tail(@)], Head(s.toG))

GoFramesDone == s.phase = "frames" /\ s.toG = <<>> /\ s' = [s EXCEPT !.phase = "rest"]

Rest(w, nf, cl, na, fc) ==
  LET w1 == IF w.step = "Scanning" /\ w.wanted /= None /\ nf THEN Refuse(w, "NotFound") ELSE w
      w2 == IF w1.step = "Connecting" /\ cl THEN Refuse(w1, "LinkLost") ELSE w1
      w3 == IF w2.step = "Waiting" /\ na THEN Refuse(w2, "NoAnswer") ELSE w2
      w4 == IF w3.step = "Connecting" /\ ~w3.connecting /\ ~w3.up THEN Connect(w3, w3.pw) ELSE w3
      w5 == IF w4.step = "Idle" /\ w4.pin /= None /\ w4.link = "Down" /\ ~w4.connecting /\ ~w4.up
            THEN Connect(w4, w4.pin) ELSE w4
      w6 == IF Linked(w5) /\ w5.toB = <<>> THEN WriteClaim(w5, w5.pin /= None) ELSE w5
      w7 == IF w6.leaving /\ w6.fwOwed
            THEN [WriteClaim(w6, FALSE) EXCEPT !.fwTried = TRUE, !.fwOwed = w6.conn /= "Up"]
            ELSE w6
      w8 == IF w7.leaving /\ w7.fwTried /\ fc THEN Leave(w7) ELSE w7
  IN w8

\* a create ends within CONFIG_BT_CREATE_CONN_TIMEOUT (3 s), so the 10 s Connecting
\* ceiling never finds one pending that the Go's connect did not start
GoRest ==
  /\ s.phase = "rest"
  /\ \E nf, cl, na, fc \in BOOLEAN :
       /\ (cl => (s.conn /= "Creating" \/ s.connecting))
       /\ s' = [Rest(s, nf, cl, na, fc) EXCEPT !.phase = "config"]

\* ---------------------------------------------------------------- config pass: a phone asks
PhoneAsks ==
  /\ s.phase = "config" /\ s.nreq < MaxReq
  /\ \E tag \in Bravos :
       LET r == s.nreq + 1
           w == [s EXCEPT !.nreq = r, !.tags = Append(@, tag), !.phase = "screen", !.fresh = TRUE]
       IN s' = IF s.pin = tag
               THEN [w EXCEPT !.verdicts = Append(@, [r |-> r, v |-> "Paired", pin |-> s.pin, tag |-> tag])]
               ELSE [PairingEnded(w, "Cancelled") EXCEPT !.cpeer = r, !.creq = tag, !.creqId = r]

PhoneQuiet == s.phase = "config" /\ s' = [s EXCEPT !.phase = "screen", !.fresh = FALSE]

\* the asking phone's link drops: forget_peer
PhoneGoes ==
  /\ s.cpeer /= 0 /\ s.gone < MaxGone
  /\ s' = [s EXCEPT !.cpeer = 0, !.gone = @ + 1]

\* ---------------------------------------------------------------- screen pass: the pilot
Seeking == s.wanted /= None
PilotDo(w) == s' = [w EXCEPT !.phase = "bravo", !.pilot = @ + 1]
PilotCancel ==
  /\ s.pilot < MaxPilot /\ s.pin = None
  /\ (Seeking \/ s.step \in {"Connecting", "Waiting"} \/ (s.step = "Refused"))
  /\ PilotDo(BeginPairing(EndPairing(s)))
PilotLeave == s.pilot < MaxPilot /\ PilotDo(EndPairing(s))
PilotOpen == s.pilot < MaxPilot /\ PilotDo(BeginPairing(s))
PilotPick ==
  /\ s.pilot < MaxPilot /\ s.pin = None /\ ~Seeking /\ s.step = "Scanning" /\ ~s.leaving
  /\ \E a \in s.found : PilotDo(Pick(s, a))
PilotUnpair == s.pilot < MaxPilot /\ s.pin /= None /\ PilotDo(BeginPairing(Unpair(s)))
PilotQuiet == s.phase = "screen" /\ s' = [s EXCEPT !.phase = "bravo"]
Pilot == s.phase = "screen" /\ (SamePass \/ ~s.fresh) /\ (PilotCancel \/ PilotLeave \/ PilotOpen \/ PilotPick \/ PilotUnpair)

\* ---------------------------------------------------------------- the link, by itself
\* MTU exchange, discovery and subscription take far longer than a pass
Establish ==
  /\ s.conn = "Creating" /\ (~s.closing \/ RaceUp) /\ s.phase = "config"
  /\ s' = [s EXCEPT !.conn = "Up", !.cid = @ + 1,
                    !.cev = Push(@, [t |-> "Up", a |-> s.caddr])]

Drop ==
  /\ s.conn /= "None" /\ (s.closing \/ s.conn = "Creating" \/ s.losses < MaxLoss)
  /\ s' = [s EXCEPT !.conn = "None", !.closing = FALSE,
                    !.losses = IF s.closing \/ s.conn = "Creating" THEN @ ELSE @ + 1,
                    !.cev = Push(@, [t |-> "Down", a |-> s.caddr])]

Found ==
  /\ s.scan /\ s.finds < MaxFind /\ Len(s.cev) < MaxQueue
  /\ \E a \in Bravos : s' = [s EXCEPT !.finds = @ + 1, !.cev = Append(@, [t |-> "Found", a |-> a])]

\* ---------------------------------------------------------------- Bravos
LiveOn(a, cid) == s.conn = "Up" /\ s.caddr = a /\ cid = s.cid

BravoForget ==
  \E a \in Bravos :
    /\ s.ent[a].used /\ ~LiveOn(a, s.ent[a].cid)
    /\ s' = [s EXCEPT !.breq[a] = IF s.ent[a].asked THEN FALSE ELSE @, !.ent[a] = NoEntry]

BravoTake ==
  /\ s.toB /= <<>>
  /\ LET c == Head(s.toB)
         a == s.caddr
         w == [s EXCEPT !.toB = Tail(@)]
     IN IF ~LiveOn(a, c.c) THEN s' = w
        ELSE LET e == s.ent[a]
                 newc == ~(e.used /\ e.cid = c.c)
                 e0 == IF newc THEN [used |-> TRUE, asked |-> FALSE, claimed |-> FALSE, cid |-> c.c] ELSE e
                 pinned == s.bpin[a]
                 offer1 == IF ~pinned /\ s.boffer[a] /\ ~c.p /\ newc THEN FALSE ELSE s.boffer[a]
                 heardAs == IF pinned THEN (IF c.p THEN "Pinned" ELSE "Unpinned")
                            ELSE IF offer1 THEN (IF c.p THEN "Committed" ELSE "Awaited")
                            ELSE IF c.p THEN "Stranger" ELSE "Asking"
                 pin1 == CASE heardAs = "Unpinned" -> FALSE
                           [] heardAs = "Committed" -> TRUE
                           [] OTHER -> pinned
                 offer2 == IF heardAs = "Committed" THEN FALSE ELSE offer1
                 req1 == IF heardAs = "Committed" THEN FALSE ELSE s.breq[a]
                 mayAsk == heardAs \in {"Unpinned", "Asking"} /\ ~e0.asked /\ ~(e0.claimed /\ pin1)
                 asked == mayAsk /\ ~req1
             IN s' = [w EXCEPT !.bpin[a] = pin1, !.boffer[a] = offer2,
                               !.breq[a] = IF asked THEN TRUE ELSE req1,
                               !.ent[a] = [e0 EXCEPT !.asked = e0.asked \/ asked,
                                  !.claimed = e0.claimed \/ heardAs \in {"Pinned", "Committed", "Stranger"}],
                               !.toG = Push(@, [p |-> pin1 \/ offer2, a |-> a])]

\* the press on Bravo, or the acceptance a phone armed on it
BravoPress ==
  \E a \in Bravos : s.breq[a] /\ s' = [s EXCEPT !.boffer[a] = TRUE, !.breq[a] = FALSE]
BravoExpires ==
  \E a \in Bravos :
    \/ s.breq[a] /\ s' = [s EXCEPT !.breq[a] = FALSE]
    \/ s.boffer[a] /\ s' = [s EXCEPT !.boffer[a] = FALSE]

GoTick == GoStart \/ GoEvent \/ GoEventsDone \/ GoFrame \/ GoFramesDone \/ GoRest
Next ==
  \/ GoTick \/ PhoneAsks \/ PhoneQuiet \/ PhoneGoes \/ Pilot \/ PilotQuiet
  \/ Establish \/ Drop \/ Found
  \/ BravoForget \/ BravoTake \/ BravoPress \/ BravoExpires

Spec == Init /\ [][Next]_s /\ WF_s(GoTick) /\ WF_s(PhoneQuiet) /\ WF_s(PilotQuiet)
        /\ SF_s(Establish) /\ WF_s(Drop /\ (s.closing \/ s.conn = "Creating")) /\ WF_s(BravoForget) /\ WF_s(BravoTake)
        /\ SF_s(GoRest /\ s'.step /= s.step) /\ SF_s(GoRest /\ s'.leaving /= s.leaving)

\* ---------------------------------------------------------------- properties
\* a request hears at most one verdict
VerdictOnce ==
  \A i, j \in 1..Len(s.verdicts) : i /= j => s.verdicts[i].r /= s.verdicts[j].r
\* paired is said only with the named Bravo's pin held
PairedTrue ==
  \A i \in 1..Len(s.verdicts) : s.verdicts[i].v = "Paired" => s.verdicts[i].pin = s.verdicts[i].tag
\* a verdict goes to the request it answers
VerdictToItsRequest == ~s.misAttributed
\* the Go pins the Bravo it waited on
PinsWhatItHeard == ~s.wrongPin
\* the peer BLE slot stays reserved whenever paired, leaving, seeking, or pairing
PeerSlotHeld ==
  ~TrackSlot \/ ((s.pin /= None \/ s.step \in {"Scanning", "Connecting", "Waiting"} \/ s.leaving \/ s.seekDue) => s.reserved)
\* the peer BLE slot is released whenever unpaired, idle or refused, and neither leaving nor seeking
PeerSlotFreed ==
  ~TrackSlot \/ ((s.pin = None /\ s.step \in {"Idle", "Refused"} /\ ~s.leaving /\ ~s.seekDue) => ~s.reserved)
\* a request the Go took is answered, unless its phone went
Answered == s.owed ~> (~s.owed \/ s.cpeer = 0)
SeekEnds == s.wanted /= None ~> s.wanted = None
=============================================================================
