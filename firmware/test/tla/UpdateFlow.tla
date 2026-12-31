---------------------------- MODULE UpdateFlow ----------------------------
(* The firmware update end to end: the page's Updater (update.js), the unit's
   upload window (ConfigService), the MCUmgr gate and upload thread, the flight
   state, shared staging ownership with autonomous Wi-Fi OTA on skyPost, the
   shutdown that installs, and the reboot the page waits through.
   One page, one version, a CHUNKS-chunk image.  *)
EXTENDS Integers, Sequences

None == -1
Denied == -2

CONSTANTS CHUNKS, TRUSTED, MAXQ, FLIGHTS, DROPS,
          PageHoldsVerdictAloft,  \* the fix: the page keeps waiting while the unit is airborne
          DropAtLastChunk,        \* the link may drop between the last chunk landing and its reply
          DropWhileHeld,          \* the link may drop while the unit holds a landed image aloft
          WifiOta,                \* autonomous Wi-Fi OTA shares slot1 staging (skyPost)
          ReserveOnPrompt,        \* reserve staging atomically before showing ConfirmDfu
          CheckBusyOnWifi,        \* refuse local DFU with busy while Wi-Fi owns staging
          ReleaseOnAbort,         \* release staging on cancel, expiry, drop, or window expiry
          LockInstallCommit,      \* refuse dfu once an install is committed and awaiting reboot
          AllowOverlapUpload,     \* allow starting a second upload while an earlier SMP reply is in flight
          GuardUploadRun          \* tag each upload run so a stale SMP reply cannot interfere

VARIABLES
  \* unit
  win, held, owed, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
  stagingOwner, wifiStage,
  \* link
  conn, toPage, smpReq, smpResp, smpRun,
  \* page
  ph, task, winV, sent, notice, pageAir, activeRun, nextRun, staleInterference,
  \* bounds
  flights, drops

unit == <<win, held, owed, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
          stagingOwner, wifiStage>>
link == <<conn, toPage, smpReq, smpResp, smpRun>>
page == <<ph, task, winV, sent, notice, pageAir, activeRun, nextRun, staleInterference>>
bounds == <<flights, drops>>
vars == <<unit, link, page, bounds>>

Phases == {"offline","ready","asking","confirming","uploading","installing","rebooting"}

Init ==
  /\ win = FALSE /\ held = FALSE /\ owed = FALSE /\ pending = "none"
  /\ air = FALSE /\ conf = FALSE /\ down = "run" /\ finished = FALSE
  /\ gate = FALSE /\ staged = "empty" /\ chunkAt = 0 /\ unitUp = TRUE
  /\ stagingOwner = "none" /\ wifiStage = "idle"
  /\ conn = TRUE /\ toPage = <<>> /\ smpReq = None /\ smpResp = None /\ smpRun = 0
  /\ ph = "ready" /\ task = "none" /\ winV = FALSE /\ sent = 0 /\ notice = "none"
  /\ pageAir = FALSE /\ activeRun = 0 /\ nextRun = 1 /\ staleInterference = FALSE
  /\ flights = 0 /\ drops = 0

\* the config channel holds a reply until the phone's queue takes it: a full queue blocks, never drops
Send(m) == IF conn THEN Len(toPage) < MAXQ /\ toPage' = Append(toPage, m) ELSE toPage' = toPage
Ack(ok, reason) == Send([k |-> "ack", ok |-> ok, r |-> reason])

-----------------------------------------------------------------------------
(* Page *)

\* Updater#install: refused aloft or when Wi-Fi owns staging, reuses an open window, else asks dfu.
PInstallAct ==
  /\ conn /\ ph = "ready" /\ ~pageAir
  /\ IF winV
       THEN /\ ph' = "uploading" /\ task' = "install" /\ sent' = 0
            /\ activeRun' = IF AllowOverlapUpload THEN nextRun ELSE activeRun
            /\ nextRun' = IF AllowOverlapUpload THEN 3 - nextRun ELSE nextRun
            /\ UNCHANGED <<toPage, win, pending, held, owed, stagingOwner>>
       ELSE /\ ph' = "asking" /\ task' = "dfu" /\ UNCHANGED <<sent, activeRun, nextRun>>
            /\ IF air THEN Ack(FALSE, "in_flight") /\ UNCHANGED <<win, pending, held, owed, stagingOwner>>
               ELSE IF pending # "none" THEN Ack(FALSE, "prompt_pending") /\ UNCHANGED <<win, pending, held, owed, stagingOwner>>
               ELSE IF WifiOta /\ CheckBusyOnWifi /\ (stagingOwner = "wifi" \/ wifiStage # "idle")
                 THEN Ack(FALSE, "busy") /\ UNCHANGED <<win, pending, held, owed, stagingOwner>>
               ELSE IF TRUSTED
                 THEN /\ win' = TRUE /\ held' = FALSE /\ owed' = FALSE
                      /\ stagingOwner' = IF WifiOta THEN "local" ELSE stagingOwner
                      /\ Ack(TRUE, "dfu") /\ UNCHANGED pending
                 ELSE /\ pending' = "dfu"
                      /\ stagingOwner' = IF WifiOta /\ ReserveOnPrompt THEN "local" ELSE stagingOwner
                      /\ Send([k |-> "ack", ok |-> FALSE, r |-> "pending"])
                      /\ UNCHANGED <<win, held, owed>>
  /\ notice' = "none"
  /\ finished' = IF ~winV /\ TRUSTED /\ ~air /\ pending = "none" /\
                    ~(WifiOta /\ CheckBusyOnWifi /\ (stagingOwner = "wifi" \/ wifiStage # "idle"))
                   THEN FALSE ELSE finished
  /\ UNCHANGED <<air, conf, down, gate, staged, chunkAt, unitUp, wifiStage, conn, smpReq, smpResp,
                 smpRun, winV, pageAir, staleInterference, bounds>>

\* upload(): one SMP request at a time
PChunk ==
  /\ conn /\ ph = "uploading" /\ smpReq = None /\ smpResp = None /\ sent < CHUNKS
  /\ smpReq' = sent
  /\ smpRun' = IF AllowOverlapUpload THEN activeRun ELSE 0
  /\ UNCHANGED <<unit, conn, toPage, smpResp, page, bounds>>

PChunkReply ==
  /\ smpResp # None
  /\ smpResp' = None
  /\ smpRun' = 0
  /\ LET stale == AllowOverlapUpload /\ smpRun # activeRun IN
     IF GuardUploadRun /\ stale THEN
       UNCHANGED <<ph, task, winV, sent, notice, activeRun, staleInterference>>
     ELSE IF ph # "uploading" THEN
       /\ staleInterference' = (staleInterference \/ (stale /\ smpResp # Denied /\ smpResp < CHUNKS))
       /\ UNCHANGED <<ph, task, winV, sent, notice, activeRun>>
     ELSE IF smpResp = Denied
       THEN /\ winV' = FALSE /\ ph' = "ready" /\ task' = "none" /\ notice' = "window_closed"
            /\ activeRun' = 0
            /\ staleInterference' = (staleInterference \/ stale)
            /\ UNCHANGED sent
       \* upload() follows the offset the unit answers
       ELSE /\ sent' = smpResp
            /\ IF smpResp = CHUNKS
                 THEN /\ ph' = "asking" /\ activeRun' = 0
                 ELSE UNCHANGED <<ph, activeRun>>
            /\ staleInterference' = (staleInterference \/ (stale /\ smpResp < CHUNKS))
            /\ UNCHANGED <<task, winV, notice>>
  /\ UNCHANGED <<unit, conn, toPage, smpReq, pageAir, nextRun, bounds>>

\* #unanswered after VERDICT_WITHIN_MS
VerdictArmed ==
  /\ ph \in {"asking","confirming"}
  /\ ~(PageHoldsVerdictAloft /\ task = "install" /\ pageAir)

\* #receive
PRecv ==
  /\ toPage # <<>>
  /\ LET m == Head(toPage) IN
     /\ toPage' = Tail(toPage)
     /\ IF m.k = "status" THEN /\ pageAir' = m.air /\ UNCHANGED <<ph, task, winV, notice, sent, activeRun, nextRun>>
        ELSE IF GuardUploadRun /\ m.ok /\ m.r = "install" /\ ph = "ready" /\ notice = "window_closed"
          THEN /\ winV' = FALSE /\ ph' = "installing" /\ task' = "none" /\ activeRun' = 0 /\ notice' = "none"
               /\ UNCHANGED <<sent, pageAir, nextRun>>
        ELSE IF ph \notin {"asking","confirming","uploading"} THEN UNCHANGED <<ph, task, winV, notice, sent, pageAir, activeRun, nextRun>>
        ELSE IF m.r = "pending" THEN /\ ph' = "confirming" /\ activeRun' = 0 /\ UNCHANGED <<task, winV, notice, sent, pageAir, nextRun>>
        ELSE IF m.ok /\ m.r = task /\ task = "dfu"
          THEN /\ winV' = TRUE /\ ph' = "uploading" /\ task' = "install" /\ sent' = 0
               /\ activeRun' = IF AllowOverlapUpload THEN nextRun ELSE activeRun
               /\ nextRun' = IF AllowOverlapUpload THEN 3 - nextRun ELSE nextRun
               /\ UNCHANGED <<notice, pageAir>>
        ELSE IF m.ok /\ m.r = task /\ task = "install"
          THEN /\ winV' = FALSE /\ ph' = "installing" /\ task' = "none" /\ activeRun' = 0
               /\ UNCHANGED <<notice, sent, pageAir, nextRun>>
        ELSE /\ winV' = IF task = "install" THEN FALSE ELSE winV
             /\ ph' = "ready" /\ task' = "none" /\ notice' = m.r /\ activeRun' = 0
             /\ UNCHANGED <<sent, pageAir, nextRun>>
  /\ UNCHANGED <<unit, conn, smpReq, smpResp, smpRun, staleInterference, bounds>>

\* #closed when the link drops
PClosed ==
  /\ ~conn /\ ph \notin {"offline","rebooting"}
  /\ IF ph \in {"installing"} \/ (ph = "asking" /\ task = "install")
       THEN ph' = "rebooting" /\ UNCHANGED notice
       ELSE /\ ph' = "offline"
            /\ notice' = IF ph \in {"asking","confirming","uploading"}
                           THEN (IF ph = "uploading" THEN "upload_lost" ELSE "link_lost")
                           ELSE notice
  /\ task' = "none" /\ winV' = FALSE /\ pageAir' = FALSE /\ activeRun' = 0
  /\ UNCHANGED <<unit, link, sent, nextRun, staleInterference, bounds>>

\* #awaitReturn: reconnects to a unit that is up again
PReturnAct ==
  /\ ph = "rebooting" /\ unitUp /\ ~conn /\ down = "run"
  /\ conn' = TRUE /\ ph' = "ready" /\ toPage' = <<>> /\ pageAir' = air
  /\ UNCHANGED <<unit, smpReq, smpResp, smpRun, task, winV, sent, notice, activeRun, nextRun,
                 staleInterference, bounds>>

\* the pilot taps Connect again
PConnectAct ==
  /\ ph = "offline" /\ ~conn /\ unitUp /\ down = "run" /\ drops < DROPS + 1
  /\ conn' = TRUE /\ ph' = "ready" /\ toPage' = <<>> /\ pageAir' = air
  /\ UNCHANGED <<unit, smpReq, smpResp, smpRun, task, winV, sent, notice, activeRun, nextRun,
                 staleInterference, bounds>>

PNotBack ==
  /\ ph = "rebooting" /\ ~conn
  /\ ph' = "offline" /\ notice' = "not_back"
  /\ UNCHANGED <<unit, link, task, winV, sent, pageAir, activeRun, nextRun, staleInterference, bounds>>

-----------------------------------------------------------------------------
(* Unit *)

\* autonomous Wi-Fi OTA on skyPost: shares slot1 staging with local DFU
WifiStart ==
  /\ WifiOta /\ unitUp /\ down = "run" /\ ~conf
  /\ wifiStage = "idle" /\ stagingOwner = "none"
  /\ wifiStage' = "downloading" /\ stagingOwner' = "wifi"
  /\ UNCHANGED <<win, held, owed, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
                 link, page, bounds>>

WifiVerify ==
  /\ WifiOta /\ unitUp /\ down = "run" /\ wifiStage = "downloading"
  /\ wifiStage' = "verifying"
  /\ UNCHANGED <<win, held, owed, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
                 stagingOwner, link, page, bounds>>

WifiInstall ==
  /\ WifiOta /\ unitUp /\ down = "run" /\ wifiStage = "verifying"
  /\ wifiStage' = "rebooting" /\ down' = "park" /\ gate' = FALSE
  /\ UNCHANGED <<win, held, owed, pending, air, conf, finished, staged, chunkAt, unitUp,
                 stagingOwner, link, page, bounds>>

WifiAbort ==
  /\ WifiOta /\ unitUp /\ down = "run" /\ wifiStage \in {"downloading", "verifying"}
  /\ wifiStage' = "idle" /\ stagingOwner' = "none"
  /\ UNCHANGED <<win, held, owed, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
                 link, page, bounds>>

\* glass: press on the FIRMWARE prompt
ConfirmAct ==
  /\ pending = "dfu" /\ unitUp /\ down = "run"
  /\ pending' = "none" /\ win' = TRUE /\ finished' = FALSE
  /\ stagingOwner' = IF WifiOta THEN "local" ELSE stagingOwner
  /\ Ack(TRUE, "dfu")
  /\ UNCHANGED <<held, owed, air, conf, down, gate, staged, chunkAt, unitUp, wifiStage, conn,
                 smpReq, smpResp, smpRun, page, bounds>>

\* glass: tap on the prompt, or on the receiving page (receiving_firmware)
Cancel ==
  /\ unitUp /\ down = "run"
  /\ \/ pending = "dfu"
     \/ win /\ ~held /\ ~air
  /\ pending' = "none" /\ win' = FALSE
  /\ stagingOwner' = IF WifiOta /\ ReleaseOnAbort /\ stagingOwner = "local" THEN "none" ELSE stagingOwner
  /\ Ack(FALSE, "cancelled")
  /\ UNCHANGED <<held, owed, air, conf, down, finished, gate, staged, chunkAt, unitUp, wifiStage,
                 conn, smpReq, smpResp, smpRun, page, bounds>>

PromptExpires ==
  /\ pending # "none" /\ pending' = "none"
  /\ stagingOwner' = IF WifiOta /\ ReleaseOnAbort /\ stagingOwner = "local" /\ ~win THEN "none" ELSE stagingOwner
  /\ Ack(FALSE, "expired")
  /\ UNCHANGED <<win, held, owed, air, conf, down, finished, gate, staged, chunkAt, unitUp,
                 wifiStage, conn, smpReq, smpResp, smpRun, page, bounds>>

WindowExpires ==
  /\ win /\ ~held /\ win' = FALSE /\ owed' = TRUE
  /\ stagingOwner' = IF WifiOta /\ ReleaseOnAbort /\ stagingOwner = "local" /\ pending # "dfu"
                       THEN "none" ELSE stagingOwner
  /\ UNCHANGED <<held, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp, wifiStage,
                 link, page, bounds>>

OwedAnswered ==
  /\ owed /\ owed' = FALSE /\ Ack(FALSE, "window_closed")
  /\ UNCHANGED <<win, held, pending, air, conf, down, finished, gate, staged, chunkAt, unitUp,
                 stagingOwner, wifiStage, conn, smpReq, smpResp, smpRun, page, bounds>>

\* publish_upload_verdict
Publish ==
  /\ unitUp /\ down = "run" /\ gate # (win /\ ~held)
  /\ gate' = (win /\ ~held)
  /\ UNCHANGED <<win, held, owed, pending, air, conf, down, finished, staged, chunkAt, unitUp,
                 stagingOwner, wifiStage, link, page, bounds>>

\* ConfigService::tick: note_upload_finished, then install_received_image
Tick ==
  /\ unitUp /\ down = "run" /\ ~conf
  /\ LET h == win /\ finished IN
     IF h /\ ~air /\ pending = "none"
       THEN /\ win' = FALSE /\ held' = FALSE /\ conf' = TRUE
            /\ Ack(TRUE, "install")
            \* take_confirmed in the same serve(), drive_shutdown closes the gate
            /\ down' = "park" /\ gate' = FALSE
       ELSE /\ held' = h /\ UNCHANGED <<win, conf, toPage, down, gate>>
  /\ held' # held \/ conf' # conf
  /\ UNCHANGED <<owed, pending, air, finished, staged, chunkAt, unitUp, stagingOwner, wifiStage,
                 conn, smpReq, smpResp, smpRun, page, bounds>>

\* MCUmgr thread: one chunk against the gate, at the offset the page asked;
\* an offset 0 resumes an unfinished upload of the same image, or starts over
Mcumgr ==
  /\ smpReq # None /\ unitUp
  /\ smpReq' = None
  /\ LET resume == smpReq = 0 /\ chunkAt > 0 /\ chunkAt < CHUNKS
         at == IF smpReq = 0 /\ ~resume THEN 0 ELSE chunkAt IN
     IF ~gate
       THEN /\ smpResp' = IF conn THEN Denied ELSE None
            /\ smpRun' = IF conn THEN smpRun ELSE 0
            /\ UNCHANGED <<chunkAt, finished, staged>>
     ELSE IF resume \/ smpReq # at
       THEN /\ smpResp' = IF conn THEN chunkAt ELSE None
            /\ smpRun' = IF conn THEN smpRun ELSE 0
            /\ UNCHANGED <<chunkAt, finished, staged>>
       ELSE /\ chunkAt' = at + 1
            /\ finished' = (at + 1 = CHUNKS)
            /\ staged' = IF at + 1 = CHUNKS THEN "full" ELSE "partial"
            /\ smpResp' = IF conn THEN at + 1 ELSE None
            /\ smpRun' = IF conn THEN smpRun ELSE 0
  /\ UNCHANGED <<win, held, owed, pending, air, conf, down, gate, unitUp, stagingOwner, wifiStage,
                 conn, toPage, page, bounds>>

TakeOff ==
  /\ ~air /\ flights < FLIGHTS /\ unitUp /\ down = "run"
  /\ air' = TRUE /\ flights' = flights + 1
  /\ pending' = "none"
  /\ stagingOwner' = IF WifiOta /\ ReleaseOnAbort /\ stagingOwner = "local" /\ ~win THEN "none" ELSE stagingOwner
  /\ (conn => Len(toPage) + 2 <= MAXQ)
  /\ toPage' = IF ~conn THEN toPage
               ELSE IF pending # "none"
                 THEN toPage \o <<[k |-> "ack", ok |-> FALSE, r |-> "in_flight"], [k |-> "status", air |-> TRUE]>>
                 ELSE Append(toPage, [k |-> "status", air |-> TRUE])
  /\ UNCHANGED <<win, held, owed, conf, down, finished, gate, staged, chunkAt, unitUp, wifiStage,
                 conn, smpReq, smpResp, smpRun, page, drops>>

Land ==
  /\ air /\ unitUp /\ down = "run"
  /\ air' = FALSE
  /\ Send([k |-> "status", air |-> FALSE])
  /\ UNCHANGED <<win, held, owed, pending, conf, down, finished, gate, staged, chunkAt, unitUp,
                 stagingOwner, wifiStage, conn, smpReq, smpResp, smpRun, page, bounds>>

\* the phone's link drops; on_link_down -> forget_holder
LinkDrop ==
  /\ conn /\ drops < DROPS
  /\ (DropAtLastChunk \/ ~(finished /\ ph = "uploading"))
  /\ (DropWhileHeld \/ ~(win /\ finished))
  /\ conn' = FALSE /\ toPage' = <<>> /\ smpResp' = None /\ smpRun' = 0
  /\ drops' = drops + 1
  /\ pending' = "none" /\ owed' = FALSE
  /\ held' = (win /\ finished)
  /\ win' = (win /\ finished)
  /\ stagingOwner' = IF WifiOta /\ ReleaseOnAbort /\ stagingOwner = "local" /\ ~(win /\ finished)
                       THEN "none" ELSE stagingOwner
  /\ UNCHANGED <<air, conf, down, finished, gate, staged, chunkAt, unitUp, wifiStage, smpReq, page,
                 flights>>

\* take_confirmed -> shutdown Install -> park (gate closed) -> Off -> install() -> reboot
Reboot ==
  /\ down = "park"
  /\ down' = "run" /\ conf' = FALSE /\ unitUp' = TRUE
  /\ conn' = FALSE /\ toPage' = <<>> /\ smpReq' = None /\ smpResp' = None /\ smpRun' = 0
  /\ win' = FALSE /\ held' = FALSE /\ owed' = FALSE /\ pending' = "none"
  /\ finished' = FALSE /\ gate' = FALSE /\ staged' = "empty" /\ chunkAt' = 0
  /\ stagingOwner' = "none" /\ wifiStage' = "idle"
  /\ UNCHANGED <<air, page, bounds>>

\* a connected peer sends dfu during skyPost's post-install settle window (down = "park");
\* before the fix, ConfigService::reserve_staging() returned true while stagingOwner = "local"
\* and re-opened the upload window and MCUmgr gate (or staged a prompt) during reboot
LateDfuRequest ==
  /\ WifiOta /\ conn /\ down = "park" /\ unitUp
  /\ IF pending # "none"
       THEN Ack(FALSE, "prompt_pending") /\ UNCHANGED <<win, pending, held, owed, finished, gate, stagingOwner>>
     ELSE IF LockInstallCommit /\ conf
       THEN Ack(FALSE, "busy") /\ UNCHANGED <<win, pending, held, owed, finished, gate, stagingOwner>>
     ELSE IF CheckBusyOnWifi /\ stagingOwner # "local" /\ (stagingOwner = "wifi" \/ wifiStage # "idle")
       THEN Ack(FALSE, "busy") /\ UNCHANGED <<win, pending, held, owed, finished, gate, stagingOwner>>
     ELSE IF TRUSTED
       THEN /\ win' = TRUE /\ held' = FALSE /\ owed' = FALSE /\ finished' = FALSE /\ gate' = TRUE
            /\ stagingOwner' = "local"
            /\ Ack(TRUE, "dfu") /\ UNCHANGED pending
       ELSE /\ pending' = "dfu"
            /\ stagingOwner' = IF ReserveOnPrompt THEN "local" ELSE stagingOwner
            /\ Send([k |-> "ack", ok |-> FALSE, r |-> "pending"])
            /\ UNCHANGED <<win, held, owed, finished, gate>>
  /\ UNCHANGED <<air, conf, down, staged, chunkAt, unitUp, wifiStage, conn, smpReq, smpResp, smpRun,
                 page, bounds>>

\* a pilot's press comes after every pass, reply and chunk already under way
FastQuiet == ~ENABLED (Publish \/ Mcumgr \/ Tick \/ OwedAnswered \/ PRecv \/ PChunkReply)
InstallQuiet == IF AllowOverlapUpload
                  THEN ~ENABLED (Publish \/ Tick \/ OwedAnswered \/ PRecv)
                  ELSE FastQuiet
PInstall == InstallQuiet /\ PInstallAct
Confirm == FastQuiet /\ ConfirmAct
PConnect == FastQuiet /\ PConnectAct
PReturn == FastQuiet /\ PReturnAct

\* 60 s outlasts every pass, reply, prompt (30 s) and park; not the 10 min window or a flight
Quiet == ~ENABLED (Tick \/ OwedAnswered \/ Mcumgr \/ PRecv \/ PChunkReply \/ Publish
                   \/ PromptExpires \/ Reboot \/ PClosed)
PTimeout ==
  /\ VerdictArmed /\ Quiet
  /\ ph' = "ready" /\ notice' = "timeout" /\ task' = "none"
  /\ winV' = IF task = "install" THEN FALSE ELSE winV
  /\ UNCHANGED <<unit, link, sent, pageAir, activeRun, nextRun, staleInterference, bounds>>

Next ==
  \/ PInstall \/ PChunk \/ PChunkReply \/ PTimeout \/ PRecv \/ PClosed \/ PReturn \/ PConnect \/ PNotBack
  \/ WifiStart \/ WifiVerify \/ WifiInstall \/ WifiAbort
  \/ Confirm \/ Cancel \/ PromptExpires \/ WindowExpires \/ OwedAnswered
  \/ Publish \/ Tick \/ Mcumgr \/ TakeOff \/ Land \/ LinkDrop \/ Reboot \/ LateDfuRequest

Spec == Init /\ [][Next]_vars

-----------------------------------------------------------------------------
(* Properties *)

TypeOK == ph \in Phases

\* A unit that installs with the page linked finds the page expecting it.
InstallExpected ==
  (conf /\ conn /\ ~ENABLED PRecv /\ ~ENABLED PChunkReply) =>
    \/ ph \in {"installing","rebooting"}
    \/ ph \in {"asking","uploading"} /\ task = "install"

\* The page waits for an install verdict only while the unit still owes one.
VerdictOwed ==
  (conn /\ ph = "asking" /\ task = "install" /\ smpReq = None /\ smpResp = None) =>
    \/ win \/ held \/ conf \/ owed
    \/ \E i \in 1..Len(toPage) : toPage[i].k = "ack"

\* The page says the unit did not answer only when it is not about to install.
NoTimeoutOverInstall ==
  (conn /\ notice = "timeout" /\ ph = "ready") => ~held /\ ~(win /\ finished)

\* Wi-Fi OTA and local DFU never overlap on staging.
SingleStagingOwner ==
  ~(wifiStage \in {"downloading", "verifying"} /\ (pending = "dfu" \/ win \/ held))

\* A 30-second DFU prompt holds the staging reservation until answered, cancelled, or expired.
PromptReservesStaging ==
  (WifiOta /\ pending = "dfu") => stagingOwner = "local"

\* Every local abort, cancel, disconnect, or expiry releases staging back to Wi-Fi.
StagingReleasedWhenIdle ==
  (WifiOta /\ stagingOwner = "local") => (pending = "dfu" \/ win \/ held \/ conf \/ down = "park")

\* While Wi-Fi owns staging, local DFU never opens a window or stages a prompt.
BusyRefusedForWifi ==
  (WifiOta /\ wifiStage \in {"downloading", "verifying"}) => (~win /\ pending # "dfu")

\* Once an install is committed, no new DFU window, prompt or upload gate opens before reboot.
NoUploadDuringReboot ==
  (down = "park") => (~win /\ ~gate /\ pending # "dfu")

\* A cancelled or closed upload's stale SMP reply never sends another chunk or aborts a new upload.
NoStaleUploadInterference ==
  ~staleInterference

=============================================================================
