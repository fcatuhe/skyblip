---------------------------- MODULE ConfigSession ----------------------------
\* The companion link's config session on one unit, as the code runs it:
\*   core/comms/link_sessions.h   (sessions table, Up/Down events, connection ids)
\*   core/comms/config.cpp        (claim, the one held-frame slot, reports, resume)
\*   products/common/services/config_service.cpp, config_prompt.cpp, config_browser.cpp
\*   products/common/services/config_link.cpp (the pass order of ConfigLinkService::tick)
\*   products/skyblip_go/services/screen.cpp (the glass prompt: ask, arm, confirm, cancel)
\*   hardware/platform/zephyr/mcumgr_hooks.cpp (UploadGate: allowed, finished)
\* Two phones. The Bluetooth thread (connect, drop, writes, congestion) and the
\* MCUmgr thread (upload finished) act between any two steps of the main loop's pass.
EXTENDS Naturals, Sequences

CONSTANTS MaxConnects, MaxQueue, MaxCommands, StaleHeld, SnapshotTrust, Cmds, LiveHeld, CancelPromptKeepsWindow

P == {"A", "B"}
NoPeer == [p |-> "none", c |-> 0]

VARIABLES
  live, nextConn, evq, rxq, blocked,           \* Bluetooth side
  claim, held, report,                         \* ConfigChannel
  pending, refusedOnDevice, proven, trusted, stagedEnrolls, \* ConfigService prompt + BrowserLink
  open, heldCache, finished, gate,             \* upload window + UploadGate
  asked, armed, armedTrust,                    \* glass (ScreenService prompt_, answer_)
  pc, commands,
  lostToOther, imageDropped, trustUnseen, installed

vars == <<live, nextConn, evq, rxq, blocked, claim, held, report, pending, refusedOnDevice,
          proven, trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed, armedTrust,
          pc, commands, lostToOther, imageDropped, trustUnseen, installed>>

Init ==
  /\ live = [x \in P |-> 0] /\ nextConn = 1 /\ evq = <<>> /\ rxq = <<>>
  /\ blocked = [x \in P |-> FALSE]
  /\ claim = NoPeer /\ held = NoPeer /\ report = 0
  /\ pending = [k |-> "None", n |-> 0] /\ refusedOnDevice = FALSE /\ proven = NoPeer /\ trusted = FALSE
  /\ stagedEnrolls = FALSE
  /\ open = FALSE /\ heldCache = FALSE /\ finished = FALSE /\ gate = FALSE
  /\ asked = [k |-> "None", n |-> 0] /\ armed = FALSE /\ armedTrust = FALSE
  /\ pc = "drain" /\ commands = 0
  /\ lostToOther = FALSE /\ imageDropped = FALSE /\ trustUnseen = FALSE /\ installed = FALSE

HeldNow == IF LiveHeld THEN open /\ finished ELSE heldCache
Peer(x) == [p |-> x, c |-> live[x]]
IsLive(pr) == pr.p \in P /\ live[pr.p] = pr.c /\ pr.c /= 0
Holds(pr) == claim /= NoPeer /\ claim = pr
Enrolls == proven /= NoPeer /\ proven = claim /\ ~trusted
TrustedSession == proven /= NoPeer /\ proven = claim /\ trusted

\* ------------------------------------------------------------ Bluetooth thread
PushEv(e) == IF Len(evq) < MaxQueue THEN Append(evq, e) ELSE evq

Connect(x) ==
  /\ live[x] = 0 /\ nextConn <= MaxConnects
  /\ live' = [live EXCEPT ![x] = nextConn] /\ nextConn' = nextConn + 1
  /\ evq' = PushEv([t |-> "Up", p |-> x, c |-> nextConn])
  /\ blocked' = [blocked EXCEPT ![x] = FALSE]
  /\ UNCHANGED <<rxq, claim, held, report, pending, refusedOnDevice, proven, trusted, stagedEnrolls,
                 open, heldCache, finished, gate, asked, armed, armedTrust, pc, commands,
                 lostToOther, imageDropped, trustUnseen, installed>>

Drop(x) ==
  /\ live[x] /= 0
  /\ live' = [live EXCEPT ![x] = 0]
  /\ evq' = PushEv([t |-> "Down", p |-> x, c |-> live[x]])
  /\ UNCHANGED <<nextConn, rxq, blocked, claim, held, report, pending, refusedOnDevice, proven,
                 trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed, armedTrust,
                 pc, commands, lostToOther, imageDropped, trustUnseen, installed>>

Write(x, cmd) ==
  /\ live[x] /= 0 /\ commands < MaxCommands /\ Len(rxq) < MaxQueue
  /\ rxq' = Append(rxq, [p |-> x, c |-> live[x], cmd |-> cmd])
  /\ commands' = commands + 1
  /\ UNCHANGED <<live, nextConn, evq, blocked, claim, held, report, pending, refusedOnDevice,
                 proven, trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed,
                 armedTrust, pc, lostToOther, imageDropped, trustUnseen, installed>>

Congest(x) ==
  /\ live[x] /= 0
  /\ blocked' = [blocked EXCEPT ![x] = ~blocked[x]]
  /\ UNCHANGED <<live, nextConn, evq, rxq, claim, held, report, pending, refusedOnDevice, proven,
                 trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed, armedTrust,
                 pc, commands, lostToOther, imageDropped, trustUnseen, installed>>

\* MCUmgr: the last chunk of the approved image lands while the gate allows it
Finish ==
  /\ gate /\ ~finished
  /\ finished' = TRUE
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, held, report, pending, refusedOnDevice,
                 proven, trusted, stagedEnrolls, open, heldCache, gate, asked, armed, armedTrust,
                 pc, commands, lostToOther, imageDropped, trustUnseen, installed>>

\* ------------------------------------------------------------ ConfigChannel
\* send_to: Down when the connection is gone, WouldBlock when congested
SendResult(pr) == IF ~IsLive(pr) THEN "Down" ELSE IF blocked[pr.p] THEN "WouldBlock" ELSE "Ok"

\* deliver(): returns <<held', status>>; a frame for the holder may take a non-holder's slot
Deliver(pr, h) ==
  LET holdersTurn == Holds(pr) /\ ~Holds(h)
      full == h /= NoPeer /\ ~holdersTurn
      s == SendResult(pr)
  IN IF full THEN <<h, "Full">>
     ELSE IF s = "WouldBlock" THEN <<pr, s>>
     ELSE <<h, s>>

\* the window closes; a finished upload that was neither installed nor cancelled is dropped
CloseWindow(byPilot) ==
  /\ open' = FALSE
  /\ imageDropped' = (imageDropped \/ (open /\ finished /\ ~byPilot))

\* ------------------------------------------------------------ main loop pass
\* drain_link_events (Up -> push_update to that peer; Down -> forget_peer, release, forget_holder),
\* then release_departed_holder; publish_upload_verdict happens before it.
DrainOne ==
  /\ pc = "drain" /\ evq /= <<>>
  /\ LET e == Head(evq)
         pr == [p |-> e.p, c |-> e.c]
     IN IF e.t = "Up" THEN
          LET d == Deliver(pr, held) IN
          /\ held' = d[1]
          /\ UNCHANGED <<claim, report, pending, refusedOnDevice, proven, open, imageDropped>>
        ELSE
          /\ proven' = IF proven = pr THEN NoPeer ELSE proven
          /\ IF Holds(pr) THEN
               /\ claim' = NoPeer /\ held' = NoPeer /\ report' = 0
               /\ refusedOnDevice' = FALSE /\ pending' = [pending EXCEPT !.k = "None"]
               /\ IF ~HeldNow THEN CloseWindow(FALSE) ELSE UNCHANGED <<open, imageDropped>>
             ELSE UNCHANGED <<claim, held, report, refusedOnDevice, pending, open, imageDropped>>
  /\ evq' = Tail(evq)
  /\ UNCHANGED <<live, nextConn, rxq, blocked, trusted, stagedEnrolls, heldCache, finished, gate,
                 asked, armed, armedTrust, pc, commands, lostToOther, trustUnseen, installed>>

DrainDone ==
  /\ pc = "drain" /\ evq = <<>>
  /\ IF claim /= NoPeer /\ ~IsLive(claim) THEN
       /\ claim' = NoPeer /\ held' = NoPeer /\ report' = 0
       /\ proven' = IF proven = claim THEN NoPeer ELSE proven
       /\ refusedOnDevice' = FALSE /\ pending' = [pending EXCEPT !.k = "None"]
       /\ IF ~HeldNow THEN CloseWindow(FALSE) ELSE UNCHANGED <<open, imageDropped>>
     ELSE UNCHANGED <<claim, held, report, proven, refusedOnDevice, pending, open, imageDropped>>
  /\ gate' = (open /\ ~heldCache)
  /\ pc' = "resume"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, trusted, stagedEnrolls, heldCache, finished,
                 asked, armed, armedTrust, commands, lostToOther, trustUnseen, installed>>

\* resume(): re-send the held frame; past the ceiling or on a failure drop every reply
\* StaleHeld lets the ceiling pass at any time the frame is still blocked.
Resume ==
  /\ pc = "resume"
  /\ IF held = NoPeer THEN
       \* continue_report: the holder's frames go out until one blocks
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
          \* the holder's report dies for a frame that waited on another phone
          /\ lostToOther' = (lostToOther \/ (report > 0 /\ ~Holds(held) /\ IsLive(claim)))
       \/ /\ s = "Down"
          /\ held' = NoPeer /\ report' = 0
          /\ lostToOther' = (lostToOther \/ (report > 0 /\ ~Holds(held) /\ IsLive(claim)))
       \/ /\ s = "Ok"
          /\ held' = NoPeer
          /\ report' = 0
          /\ UNCHANGED lostToOther
  /\ pc' = "rx"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, pending, refusedOnDevice, proven,
                 trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed, armedTrust,
                 commands, imageDropped, trustUnseen, installed>>

Replying == held /= NoPeer \/ report > 0

\* reply to the holder: a single frame through deliver()
Reply == LET d == Deliver(claim, held) IN held' = d[1]

\* one frame from link_rx while nothing is owed
RxOne ==
  /\ pc = "rx" /\ ~Replying /\ rxq /= <<>>
  /\ LET f == Head(rxq)
         pr == [p |-> f.p, c |-> f.c]
     IN
     IF ~IsLive(pr) THEN UNCHANGED <<claim, held, report, pending, proven, stagedEnrolls, open, finished,
                                     imageDropped, trusted>>
     ELSE IF claim /= NoPeer /\ claim /= pr THEN
       \* refuse_unclaimed
       /\ LET d == Deliver(pr, held) IN held' = d[1]
       /\ UNCHANGED <<claim, report, pending, proven, stagedEnrolls, open, finished, imageDropped, trusted>>
     ELSE
       /\ claim' = pr
       /\ CASE f.cmd = "get" ->
                 /\ LET d == Deliver(pr, held) IN held' = d[1]
                 /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished, imageDropped, trusted>>
            [] f.cmd = "diag" ->
                 \* start_report then continue_report: frame 1 now, frame 2 after
                 /\ LET s == SendResult(pr) IN
                    IF s = "WouldBlock" THEN /\ held' = pr /\ report' = 1
                    ELSE IF s = "Ok" THEN /\ report' = 0 /\ held' = held
                    ELSE /\ report' = 0 /\ held' = held
                 /\ UNCHANGED <<pending, proven, stagedEnrolls, open, finished, imageDropped, trusted>>
            [] f.cmd \in {"set", "dfu"} ->
                 IF pending.k /= "None" \/ refusedOnDevice THEN
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, open, finished, imageDropped, trusted>>
                 ELSE IF proven = pr /\ trusted THEN
                   \* a trusted browser skips the glass
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ IF f.cmd = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE /\ UNCHANGED imageDropped
                      ELSE UNCHANGED <<open, finished, imageDropped>>
                   /\ UNCHANGED <<report, pending, proven, stagedEnrolls, trusted>>
                 ELSE
                   /\ pending' = [k |-> f.cmd, n |-> 1 - pending.n]
                   /\ stagedEnrolls' = (proven = pr /\ ~trusted)
                   /\ LET d == Deliver(pr, held) IN held' = d[1]
                   /\ UNCHANGED <<report, proven, open, finished, imageDropped, trusted>>
            [] f.cmd = "prove" ->
                 \* browser_challenge then trust_browser: the session proves a key
                 /\ proven' = pr
                 /\ LET d == Deliver(pr, held) IN held' = d[1]
                 /\ UNCHANGED <<report, pending, stagedEnrolls, open, finished, imageDropped, trusted>>
  /\ rxq' = Tail(rxq)
  /\ UNCHANGED <<live, nextConn, evq, blocked, refusedOnDevice, heldCache, gate, asked, armed,
                 armedTrust, pc, commands, lostToOther, trustUnseen, installed>>

RxDone ==
  /\ pc = "rx" /\ (Replying \/ rxq = <<>>)
  /\ pc' = "tick"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, held, report, pending, refusedOnDevice,
                 proven, trusted, stagedEnrolls, open, heldCache, finished, gate, asked, armed,
                 armedTrust, commands, lostToOther, imageDropped, trustUnseen, installed>>

\* ConfigService::tick: install_held_ = open && finished; install when nothing is pending
Tick ==
  /\ pc = "tick"
  /\ LET h == open /\ finished IN
     /\ heldCache' = h
     /\ IF h /\ pending.k = "None" THEN
          /\ open' = FALSE /\ installed' = TRUE /\ heldCache' = FALSE
          /\ Reply
        ELSE UNCHANGED <<open, installed, held>>
  /\ pc' = "screen"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, report, pending, refusedOnDevice, proven,
                 trusted, stagedEnrolls, finished, gate, asked, armed, armedTrust, commands,
                 lostToOther, imageDropped, trustUnseen>>

Synced == asked = pending
Shown == IF SnapshotTrust THEN stagedEnrolls ELSE Enrolls

\* ScreenService: sync the prompt, arm it once it was read, answer it
Screen ==
  /\ pc = "screen"
  /\ \/ /\ asked /= pending
        /\ asked' = pending /\ armed' = FALSE
        /\ UNCHANGED <<armedTrust, pending, refusedOnDevice, open, finished, held, imageDropped,
                       trusted, trustUnseen>>
     \/ /\ Synced /\ pending.k /= "None" /\ ~armed
        /\ armed' = TRUE /\ armedTrust' = Shown
        /\ UNCHANGED <<asked, pending, refusedOnDevice, open, finished, held, imageDropped, trusted,
                       trustUnseen>>
     \/ /\ Synced /\ pending.k /= "None" /\ armed
        \* confirm(): remember_browser, then the action
        /\ LET remembers == IF SnapshotTrust THEN stagedEnrolls /\ Enrolls ELSE Enrolls IN
           /\ trusted' = (trusted \/ remembers)
           /\ trustUnseen' = (trustUnseen \/ (remembers /\ ~armedTrust))
        /\ pending' = [pending EXCEPT !.k = "None"] /\ asked' = [pending EXCEPT !.k = "None"] /\ armed' = FALSE
        /\ IF pending.k = "dfu" THEN /\ open' = TRUE /\ finished' = FALSE
           ELSE UNCHANGED <<open, finished>>
        /\ Reply
        /\ UNCHANGED <<armedTrust, refusedOnDevice, imageDropped>>
     \/ /\ Synced /\ pending.k /= "None" /\ armed
        \* cancel() of a standing prompt
        /\ refusedOnDevice' = TRUE /\ pending' = [pending EXCEPT !.k = "None"] /\ asked' = [pending EXCEPT !.k = "None"] /\ armed' = FALSE
        /\ IF CancelPromptKeepsWindow
             THEN UNCHANGED <<open, imageDropped>>
             ELSE CloseWindow(FALSE)
        /\ Reply
        /\ UNCHANGED <<armedTrust, finished, trusted, trustUnseen>>
     \/ /\ Synced /\ (pending.k = "None" \/ ~armed)
        /\ UNCHANGED <<asked, armed, armedTrust, pending, refusedOnDevice, open, finished, held,
                       imageDropped, trusted, trustUnseen>>
  /\ pc' = "drain"
  /\ UNCHANGED <<live, nextConn, evq, rxq, blocked, claim, report, proven, stagedEnrolls, heldCache,
                 gate, commands, lostToOther, installed>>

Env == \E x \in P : Connect(x) \/ Drop(x) \/ Congest(x) \/ (\E c \in Cmds : Write(x, c))
Next == Env \/ Finish \/ DrainOne \/ DrainDone \/ Resume \/ RxOne \/ RxDone \/ Tick \/ Screen

Spec == Init /\ [][Next]_vars

\* ------------------------------------------------------------ properties
NoHolderFrameLostToOther == ~lostToOther
NoFinishedImageDropped == ~imageDropped
TrustOnlyAsShown == ~trustUnseen
PromptHasHolder == pending.k /= "None" => claim /= NoPeer
=============================================================================
