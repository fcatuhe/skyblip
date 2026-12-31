---------------------------- MODULE ConfigSession ----------------------------
\* The companion link's config session on one unit, as the code runs it:
\*   core/comms/link_sessions.h   (sessions table, Up/Down events, connection ids)
\*   core/comms/config.cpp        (claim, the one held-frame slot, reports, resume)
\*   products/common/services/config_service.cpp, config_prompt.cpp, config_browser.cpp,
\*   config_identity.cpp, config_pair.cpp
\*   products/common/services/config_link.cpp (the pass order of ConfigLinkService::tick)
\*   products/skyblip_go/services/screen.cpp (the glass prompt: ask, arm, confirm, cancel)
\*   hardware/platform/zephyr/mcumgr_hooks.cpp (UploadGate: allowed, finished)
\* Two peers. Peer A may be wired (USB cable) when in WiredPeers; peer B is wireless (BLE).
\* The link thread (connect, drop, writes, congestion) and MCUmgr thread (upload finished)
\* act between any two steps of the main loop's pass.
EXTENDS Naturals, Sequences

CONSTANTS MaxConnects, MaxQueue, MaxCommands, StaleHeld, SnapshotTrust, Cmds, LiveHeld,
          CancelPromptKeepsWindow, LiveFinishOnEntry, WiredPeers, AllowAirborne,
          EnforceBackpressure, EnforceLockout, UsbEnrollsBug, UsbBleBypassBug, UsbDestructiveBug

P == {"A", "B"}
NoPeer == [p |-> "none", c |-> 0]
GroundUsbCmds == {"set", "dfu", "reg", "pair"}

VARIABLES
  live, nextConn, evq, rxq, blocked,           \* link side
  claim, held, report, owedRefusal,            \* ConfigChannel + held refusal verdict
  pending, refusedOnDevice, proven, trusted, stagedEnrolls, \* ConfigService prompt + BrowserLink
  air,                                         \* flight state (TRUE = airborne)
  open, heldCache, finished, gate,             \* upload window + UploadGate
  asked, armed, armedTrust,                    \* glass (ScreenService prompt_, answer_)
  pc, commands,
  lostToOther, imageDropped, trustUnseen, installed,
  verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed, airborneUsbBypassed

vars == <<live, nextConn, evq, rxq, blocked, claim, held, report, owedRefusal, pending,
          refusedOnDevice, proven, trusted, stagedEnrolls, air, open, heldCache, finished, gate,
          asked, armed, armedTrust, pc, commands, lostToOther, imageDropped, trustUnseen, installed,
          verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
          airborneUsbBypassed>>

Init ==
  /\ live = [x \in P |-> 0] /\ nextConn = 1 /\ evq = <<>> /\ rxq = <<>>
  /\ blocked = [x \in P |-> FALSE]
  /\ claim = NoPeer /\ held = NoPeer /\ report = 0 /\ owedRefusal = "none"
  /\ pending = [k |-> "None", n |-> 0] /\ refusedOnDevice = FALSE /\ proven = NoPeer /\ trusted = FALSE
  /\ stagedEnrolls = FALSE
  /\ air = FALSE
  /\ open = FALSE /\ heldCache = FALSE /\ finished = FALSE /\ gate = FALSE
  /\ asked = [k |-> "None", n |-> 0] /\ armed = FALSE /\ armedTrust = FALSE
  /\ pc = "drain" /\ commands = 0
  /\ lostToOther = FALSE /\ imageDropped = FALSE /\ trustUnseen = FALSE /\ installed = FALSE
  /\ verdictLost = FALSE /\ refusedPrompted = FALSE /\ usbEnrolled = FALSE /\ bleBypassed = FALSE
  /\ destructiveBypassed = FALSE /\ airborneUsbBypassed = FALSE

HeldNow == IF LiveHeld THEN open /\ finished ELSE heldCache
HeldOnEntry == IF LiveFinishOnEntry THEN open /\ finished ELSE heldCache
Peer(x) == [p |-> x, c |-> live[x]]
IsLive(pr) == pr.p \in P /\ live[pr.p] = pr.c /\ pr.c /= 0
Holds(pr) == claim /= NoPeer /\ claim = pr
IsWired(pr) == pr.p \in WiredPeers /\ IsLive(pr)
WiredGround(pr) == ~air /\ IsWired(pr)
WiredConnected == \E x \in WiredPeers : live[x] /= 0
Enrolls == proven /= NoPeer /\ proven = claim /\ ~trusted /\ ~(claim.p \in WiredPeers)
TrustedSession == proven /= NoPeer /\ proven = claim /\ trusted

\* ------------------------------------------------------------ link thread
PushEv(e) == IF Len(evq) < MaxQueue THEN Append(evq, e) ELSE evq

Connect(x) ==
  /\ live[x] = 0 /\ nextConn <= MaxConnects
  /\ live' = [live EXCEPT ![x] = nextConn] /\ nextConn' = nextConn + 1
  /\ evq' = PushEv([t |-> "Up", p |-> x, c |-> nextConn])
  /\ blocked' = [blocked EXCEPT ![x] = FALSE]
  /\ UNCHANGED <<rxq, claim, held, report, owedRefusal, pending, refusedOnDevice, proven, trusted,
                 stagedEnrolls, air, open, heldCache, finished, gate, asked, armed, armedTrust, pc,
                 commands, lostToOther, imageDropped, trustUnseen, installed, verdictLost,
                 refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

Drop(x) ==
  /\ live[x] /= 0
  /\ live' = [live EXCEPT ![x] = 0]
  /\ evq' = PushEv([t |-> "Down", p |-> x, c |-> live[x]])
  /\ UNCHANGED <<nextConn, rxq, blocked, claim, held, report, owedRefusal, pending, refusedOnDevice,
                 proven, trusted, stagedEnrolls, air, open, heldCache, finished, gate, asked, armed,
                 armedTrust, pc, commands, lostToOther, imageDropped, trustUnseen, installed,
                 verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

Write(x, cmd) ==
  /\ live[x] /= 0 /\ commands < MaxCommands /\ Len(rxq) < MaxQueue
  /\ rxq' = Append(rxq, [p |-> x, c |-> live[x], cmd |-> cmd])
  /\ commands' = commands + 1
  /\ UNCHANGED <<live, nextConn, evq, blocked, claim, held, report, owedRefusal, pending,
                 refusedOnDevice, proven, trusted, stagedEnrolls, air, open, heldCache, finished,
                 gate, asked, armed, armedTrust, pc, lostToOther, imageDropped, trustUnseen,
                 installed, verdictLost, refusedPrompted, usbEnrolled, bleBypassed,
                 destructiveBypassed, airborneUsbBypassed>>

Congest(x) ==
  /\ live[x] /= 0
  /\ blocked' = [blocked EXCEPT ![x] = ~blocked[x]]
  /\ UNCHANGED <<live, nextConn, evq, rxq, claim, held, report, owedRefusal, pending,
                 refusedOnDevice, proven, trusted, stagedEnrolls, air, open, heldCache, finished,
                 gate, asked, armed, armedTrust, pc, commands, lostToOther, imageDropped,
                 trustUnseen, installed, verdictLost, refusedPrompted, usbEnrolled, bleBypassed,
                 destructiveBypassed, airborneUsbBypassed>>

ToggleAir ==
  /\ AllowAirborne /\ pc = "drain"
  /\ air' = ~air
  /\ IF ~air /\ pending.k /= "None" /\ pending.k /= "reg" THEN
       /\ pending' = [pending EXCEPT !.k = "None"]
       /\ UNCHANGED <<held, owedRefusal>>
     ELSE UNCHANGED <<pending, held, owedRefusal>>
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, report, refusedOnDevice, proven,
                 trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed, armedTrust,
                 pc, commands, lostToOther, imageDropped, trustUnseen, installed, verdictLost,
                 refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

\* MCUmgr: the last chunk of the approved image lands while the gate allows it
Finish ==
  /\ gate /\ ~finished
  /\ finished' = TRUE
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, held, report, owedRefusal, pending,
                 refusedOnDevice, proven, trusted, stagedEnrolls, air, open, heldCache, gate, asked,
                 armed, armedTrust, pc, commands, lostToOther, imageDropped, trustUnseen, installed,
                 verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

\* ------------------------------------------------------------ ConfigChannel
SendResult(pr) == IF ~IsLive(pr) THEN "Down" ELSE IF blocked[pr.p] THEN "WouldBlock" ELSE "Ok"

Deliver(pr, h) ==
  LET holdersTurn == Holds(pr) /\ ~Holds(h)
      full == h /= NoPeer /\ ~holdersTurn
      s == SendResult(pr)
  IN IF full THEN <<h, "Full">>
     ELSE IF s = "WouldBlock" THEN <<pr, s>>
     ELSE <<h, s>>

CloseWindow(byPilot) ==
  /\ open' = FALSE
  /\ imageDropped' = (imageDropped \/ (open /\ finished /\ ~byPilot))

\* ------------------------------------------------------------ main loop pass
DrainOne ==
  /\ pc = "drain" /\ evq /= <<>>
  /\ LET e == Head(evq)
         pr == [p |-> e.p, c |-> e.c]
     IN IF e.t = "Up" THEN
          LET d == Deliver(pr, held) IN
          /\ held' = d[1]
          /\ UNCHANGED <<claim, report, owedRefusal, pending, refusedOnDevice, proven, open,
                         imageDropped>>
        ELSE
          /\ proven' = IF proven = pr THEN NoPeer ELSE proven
          /\ IF Holds(pr) THEN
               /\ claim' = NoPeer /\ held' = NoPeer /\ report' = 0 /\ owedRefusal' = "none"
               /\ refusedOnDevice' = FALSE /\ pending' = [pending EXCEPT !.k = "None"]
               /\ IF ~HeldNow THEN CloseWindow(FALSE) ELSE UNCHANGED <<open, imageDropped>>
             ELSE UNCHANGED <<claim, held, report, owedRefusal, refusedOnDevice, pending, open,
                              imageDropped>>
  /\ evq' = Tail(evq)
  /\ UNCHANGED <<live, nextConn, rxq, blocked, trusted, stagedEnrolls, air, heldCache, finished,
                 gate, asked, armed, armedTrust, pc, commands, lostToOther, trustUnseen, installed,
                 verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

DrainDone ==
  /\ pc = "drain" /\ evq = <<>>
  /\ IF claim /= NoPeer /\ ~IsLive(claim) THEN
       /\ claim' = NoPeer /\ held' = NoPeer /\ report' = 0 /\ owedRefusal' = "none"
       /\ proven' = IF proven = claim THEN NoPeer ELSE proven
       /\ refusedOnDevice' = FALSE /\ pending' = [pending EXCEPT !.k = "None"]
       /\ IF ~HeldNow THEN CloseWindow(FALSE) ELSE UNCHANGED <<open, imageDropped>>
     ELSE UNCHANGED <<claim, held, report, owedRefusal, proven, refusedOnDevice, pending, open,
                      imageDropped>>
  /\ gate' = (open /\ ~heldCache)
  /\ pc' = "resume"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, trusted, stagedEnrolls, air, heldCache,
                 finished, asked, armed, armedTrust, commands, lostToOther, trustUnseen, installed,
                 verdictLost, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

Resume ==
  /\ pc = "resume"
  /\ IF held = NoPeer THEN
       IF report > 0 THEN
         LET s == SendResult(claim) IN
         IF s = "WouldBlock" THEN /\ held' = claim /\ report' = report - 1 /\ UNCHANGED lostToOther
         ELSE /\ report' = 0 /\ UNCHANGED <<held, lostToOther>>
       ELSE UNCHANGED <<held, report, lostToOther>>
     ELSE
       LET s == SendResult(held) IN
       \/ /\ s = "WouldBlock" /\ ~StaleHeld
          /\ UNCHANGED <<held, report, lostToOther>>
       \/ /\ s = "WouldBlock" /\ StaleHeld
          /\ held' = NoPeer /\ report' = 0
          /\ lostToOther' = (lostToOther \/ (report > 0 /\ ~Holds(held) /\ IsLive(claim)))
       \/ /\ s = "Down"
          /\ held' = NoPeer /\ report' = 0
          /\ lostToOther' = (lostToOther \/ (report > 0 /\ ~Holds(held) /\ IsLive(claim)))
       \/ /\ s = "Ok"
          /\ held' = NoPeer
          /\ report' = 0
          /\ UNCHANGED lostToOther
  /\ pc' = "rx"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, owedRefusal, pending, refusedOnDevice,
                 proven, trusted, stagedEnrolls, air, open, heldCache, finished, gate, asked, armed,
                 armedTrust, commands, imageDropped, trustUnseen, installed, verdictLost,
                 refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                 airborneUsbBypassed>>

Replying == held /= NoPeer \/ report > 0

Reply == LET d == Deliver(claim, held) IN held' = d[1]

RxOne ==
  /\ pc = "rx" /\ ~Replying /\ owedRefusal = "none" /\ rxq /= <<>>
  /\ LET f == Head(rxq)
         pr == [p |-> f.p, c |-> f.c]
     IN
     IF ~IsLive(pr) THEN UNCHANGED <<claim, held, report, pending, proven, stagedEnrolls, open,
                                     finished, imageDropped, trusted, refusedPrompted, usbEnrolled,
                                     bleBypassed, destructiveBypassed, airborneUsbBypassed>>
     ELSE IF claim /= NoPeer /\ claim /= pr THEN
       /\ LET d == Deliver(pr, held) IN held' = d[1]
       /\ UNCHANGED <<claim, report, pending, proven, stagedEnrolls, open, finished, imageDropped,
                      trusted, refusedPrompted, usbEnrolled, bleBypassed, destructiveBypassed,
                      airborneUsbBypassed>>
     ELSE
       /\ claim' = pr
       /\ CASE f.cmd = "get" ->
                 /\ LET d == Deliver(pr, held) IN held' = d[1]
                 /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                destructiveBypassed, airborneUsbBypassed>>
            [] f.cmd = "diag" ->
                 /\ LET s == SendResult(pr) IN
                    IF s = "WouldBlock" THEN /\ held' = pr /\ report' = 1
                    ELSE IF s = "Ok" THEN /\ report' = 0 /\ held' = held
                    ELSE /\ report' = 0 /\ held' = held
                 /\ UNCHANGED <<pending, proven, stagedEnrolls, open, finished, imageDropped,
                                trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                destructiveBypassed, airborneUsbBypassed>>
            [] f.cmd \in GroundUsbCmds ->
                 IF pending.k /= "None" \/ (EnforceLockout /\ refusedOnDevice) THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                  imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                  destructiveBypassed, airborneUsbBypassed>>
                 ELSE IF air /\ f.cmd /= "reg" /\ ~(f.cmd = "set" /\ proven = pr /\ trusted) THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                  imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                  destructiveBypassed, airborneUsbBypassed>>
                 ELSE IF f.cmd = "dfu" /\ HeldOnEntry THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                  imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                  destructiveBypassed, airborneUsbBypassed>>
                 ELSE IF proven = pr /\ trusted THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ IF f.cmd = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE
                                            /\ imageDropped' = (imageDropped \/ (open /\ finished))
                      ELSE UNCHANGED <<open, finished, imageDropped>>
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, trusted, refusedPrompted,
                                  usbEnrolled, bleBypassed, destructiveBypassed,
                                  airborneUsbBypassed>>
                 ELSE IF WiredGround(pr) THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ IF f.cmd = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE
                                            /\ imageDropped' = (imageDropped \/ (open /\ finished))
                      ELSE UNCHANGED <<open, finished, imageDropped>>
                   /\ IF UsbEnrollsBug /\ proven = pr /\ ~trusted THEN
                        /\ trusted' = TRUE /\ usbEnrolled' = TRUE
                      ELSE UNCHANGED <<trusted, usbEnrolled>>
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, refusedPrompted,
                                  bleBypassed, destructiveBypassed, airborneUsbBypassed>>
                 ELSE IF UsbBleBypassBug /\ WiredConnected /\ ~air /\ ~(pr.p \in WiredPeers) THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ bleBypassed' = TRUE
                   /\ IF f.cmd = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE
                                            /\ imageDropped' = (imageDropped \/ (open /\ finished))
                      ELSE UNCHANGED <<open, finished, imageDropped>>
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, trusted, refusedPrompted,
                                  usbEnrolled, destructiveBypassed, airborneUsbBypassed>>
                 ELSE
                   /\ pending' = [k |-> f.cmd, n |-> 1 - pending.n]
                   /\ stagedEnrolls' = (~(pr.p \in WiredPeers) /\ proven = pr /\ ~trusted)
                   /\ refusedPrompted' = (refusedPrompted \/ refusedOnDevice)
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ IF f.cmd = "dfu" /\ ~CancelPromptKeepsWindow THEN CloseWindow(FALSE)
                      ELSE UNCHANGED <<open, imageDropped>>
                   /\ UNCHANGED <<report, proven, finished, trusted,
                                  usbEnrolled, bleBypassed, destructiveBypassed,
                                  airborneUsbBypassed>>
            [] f.cmd = "destructive" ->
                 IF pending.k /= "None" \/ (EnforceLockout /\ refusedOnDevice) \/ air THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                  imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                  destructiveBypassed, airborneUsbBypassed>>
                 ELSE IF UsbDestructiveBug /\ WiredGround(pr) THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ destructiveBypassed' = TRUE
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished,
                                  imageDropped, trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                  airborneUsbBypassed>>
                 ELSE
                   /\ pending' = [k |-> "destructive", n |-> 1 - pending.n]
                   /\ stagedEnrolls' = FALSE
                   /\ refusedPrompted' = (refusedPrompted \/ refusedOnDevice)
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, proven, open, finished, imageDropped, trusted,
                                  usbEnrolled, bleBypassed, destructiveBypassed,
                                  airborneUsbBypassed>>
            [] f.cmd = "prove" ->
                 /\ proven' = pr
                 /\ LET d == Deliver(pr, held) IN held' = d[1]
                 /\ UNCHANGED <<report, pending, stagedEnrolls, open, finished, imageDropped,
                                trusted, refusedPrompted, usbEnrolled, bleBypassed,
                                destructiveBypassed, airborneUsbBypassed>>
  /\ rxq' = Tail(rxq)
  /\ UNCHANGED <<live, nextConn, evq, blocked, owedRefusal, refusedOnDevice, air, heldCache, gate,
                 asked, armed, armedTrust, pc, commands, lostToOther, trustUnseen, installed,
                 verdictLost>>

RxDone ==
  /\ pc = "rx" /\ (Replying \/ owedRefusal /= "none" \/ rxq = <<>>)
  /\ pc' = "tick"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, held, report, owedRefusal, pending,
                 refusedOnDevice, proven, trusted, stagedEnrolls, air, open, heldCache, finished,
                 gate, asked, armed, armedTrust, commands, lostToOther, imageDropped, trustUnseen,
                 installed, verdictLost, refusedPrompted, usbEnrolled, bleBypassed,
                 destructiveBypassed, airborneUsbBypassed>>

Tick ==
  /\ pc = "tick"
  /\ LET h == open /\ finished IN
     /\ IF owedRefusal /= "none" /\ ~Replying THEN
          /\ owedRefusal' = "none"
          /\ heldCache' = h
          /\ Reply
          /\ UNCHANGED <<open, installed>>
        ELSE IF h /\ ~air /\ pending.k = "None" /\ ~Replying THEN
          /\ open' = FALSE /\ installed' = TRUE /\ heldCache' = FALSE
          /\ owedRefusal' = owedRefusal
          /\ Reply
        ELSE /\ heldCache' = h
             /\ UNCHANGED <<open, installed, held, owedRefusal>>
  /\ pc' = "screen"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, report, pending, refusedOnDevice, proven,
                 trusted, stagedEnrolls, air, finished, gate, asked, armed, armedTrust, commands,
                 lostToOther, imageDropped, trustUnseen, verdictLost, refusedPrompted, usbEnrolled,
                 bleBypassed, destructiveBypassed, airborneUsbBypassed>>

Synced == asked = pending
Shown == IF SnapshotTrust THEN stagedEnrolls ELSE Enrolls

Screen ==
  /\ pc = "screen"
  /\ \/ /\ asked /= pending
        /\ asked' = pending /\ armed' = FALSE
        /\ UNCHANGED <<armedTrust, pending, refusedOnDevice, open, finished, held, owedRefusal,
                       imageDropped, trusted, trustUnseen, verdictLost>>
     \/ /\ Synced /\ pending.k /= "None" /\ ~armed
        /\ armed' = TRUE /\ armedTrust' = Shown
        /\ UNCHANGED <<asked, pending, refusedOnDevice, open, finished, held, owedRefusal,
                       imageDropped, trusted, trustUnseen, verdictLost>>
     \/ /\ Synced /\ pending.k /= "None" /\ armed
        /\ LET canEnroll == ~(claim.p \in WiredPeers) /\ pending.k \in GroundUsbCmds
               remembers == canEnroll /\ (IF SnapshotTrust THEN stagedEnrolls /\ Enrolls ELSE Enrolls) IN
           /\ trusted' = (trusted \/ remembers)
           /\ trustUnseen' = (trustUnseen \/ (remembers /\ ~armedTrust))
        /\ pending' = [pending EXCEPT !.k = "None"] /\ asked' = [pending EXCEPT !.k = "None"] /\ armed' = FALSE
        /\ IF pending.k = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE
           ELSE UNCHANGED <<open, finished>>
        /\ Reply
        /\ UNCHANGED <<armedTrust, refusedOnDevice, owedRefusal, imageDropped, verdictLost>>
     \/ /\ Synced /\ pending.k /= "None" /\ armed
        /\ refusedOnDevice' = TRUE /\ pending' = [pending EXCEPT !.k = "None"] /\ asked' = [pending EXCEPT !.k = "None"] /\ armed' = FALSE
        /\ IF CancelPromptKeepsWindow \/ (LiveFinishOnEntry /\ open /\ finished)
             THEN UNCHANGED <<open, imageDropped>>
             ELSE CloseWindow(FALSE)
        /\ IF EnforceBackpressure THEN
             IF Replying THEN /\ owedRefusal' = "cancelled" /\ UNCHANGED <<held, verdictLost>>
             ELSE /\ Reply /\ UNCHANGED <<owedRefusal, verdictLost>>
           ELSE
             IF held /= NoPeer THEN /\ verdictLost' = TRUE /\ UNCHANGED <<held, owedRefusal>>
             ELSE /\ Reply /\ UNCHANGED <<owedRefusal, verdictLost>>
        /\ UNCHANGED <<armedTrust, finished, trusted, trustUnseen>>
     \/ /\ Synced /\ (pending.k = "None" \/ ~armed)
        /\ UNCHANGED <<asked, armed, armedTrust, pending, refusedOnDevice, open, finished, held,
                       owedRefusal, imageDropped, trusted, trustUnseen, verdictLost>>
  /\ pc' = "drain"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, report, proven, stagedEnrolls, air,
                 heldCache, gate, commands, lostToOther, installed, refusedPrompted, usbEnrolled,
                 bleBypassed, destructiveBypassed, airborneUsbBypassed>>

Env == (\E x \in P : Connect(x) \/ Drop(x) \/ Congest(x) \/ (\E c \in Cmds : Write(x, c))) \/ ToggleAir
Next == Env \/ Finish \/ DrainOne \/ DrainDone \/ Resume \/ RxOne \/ RxDone \/ Tick \/ Screen

Spec == Init /\ [][Next]_vars

\* ------------------------------------------------------------ properties
NoHolderFrameLostToOther == ~lostToOther
NoFinishedImageDropped == ~imageDropped
TrustOnlyAsShown == ~trustUnseen
PromptHasHolder == pending.k /= "None" => claim /= NoPeer
NoVerdictLostToBackpressure == ~verdictLost
RefusedPeerCannotPrompt == ~refusedPrompted
UsbNeverEnrollsBrowser == ~usbEnrolled
BleAlwaysNeedsButtonOrTrust == ~bleBypassed
DestructiveNeedsButton == ~destructiveBypassed
AirborneNeverUsbBypassed == ~airborneUsbBypassed
=============================================================================
