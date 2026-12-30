---------------------------- MODULE UplinkDwell ----------------------------
(* skyPost O-band uplink deferral and dwell lifetime across UplinkService
   (products/skypost/services/uplink.cpp), host::Rf
   (hardware/platform/host/rf.h) and zephyr::RfMailbox
   (hardware/platform/zephyr/rf_mailbox.h).

   Time advances in 2 ms ticks inside one O-band window:
     Air = 5 (10 ms burst), Tail = 3 (6 ms dwell tail), CcaLead = 1 (2 ms),
     ArmFloor = 4 (8 ms), BackoffLo = 5 (10 ms), BackoffHi = 10 (20 ms),
     KeyLate = 1 (2 ms), WindowEnd = 26. *)
EXTENDS Integers, TLC

CONSTANTS Air, Tail, CcaLead, ArmFloor, BackoffLo, BackoffHi, KeyLate, WindowEnd,
          CheckJoinEnd, AbortOnDefer

None == -1

VARIABLES now, pending, pendingTx,
          rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
          rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
          rfKeyed, rfKeyEnd,
          busyPending, busyAt, busyTx,
          cutMidTx, missedDeferred

vars == <<now, pending, pendingTx,
          rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
          rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
          rfKeyed, rfKeyEnd,
          busyPending, busyAt, busyTx,
          cutMidTx, missedDeferred>>

Init ==
    /\ now = 0
    /\ pending = FALSE /\ pendingTx = None
    /\ rfArmed = FALSE /\ rfEnd = None
    /\ rfHasBurst = FALSE /\ rfBurstTx = None /\ rfBurstLastKey = None
    /\ rfQueued = FALSE /\ rfQueuedTx = None /\ rfQueuedEnd = None /\ rfQueuedLastKey = None
    /\ rfKeyed = FALSE /\ rfKeyEnd = None
    /\ busyPending = FALSE /\ busyAt = None /\ busyTx = None
    /\ cutMidTx = FALSE /\ missedDeferred = FALSE

LastTx == WindowEnd - Air

(* Rf::arm(plan) on a dwell [tx - 1, tx + Air + Tail] carrying one burst at tx. *)
RfArm(tx, endUs, lastKey, armed, fEnd, hasB, bTx, bLk, qd, qTx, qEnd, qLk) ==
    LET joins == armed /\ tx >= now /\ tx < fEnd /\ (~CheckJoinEnd \/ endUs <= fEnd)
    IN IF joins THEN
          [armed |-> armed, fEnd |-> fEnd,
           hasB |-> TRUE, bTx |-> tx, bLk |-> lastKey,
           qd |-> qd, qTx |-> qTx, qEnd |-> qEnd, qLk |-> qLk]
       ELSE IF armed /\ endUs <= fEnd THEN
          [armed |-> armed, fEnd |-> fEnd,
           hasB |-> hasB, bTx |-> bTx, bLk |-> bLk,
           qd |-> qd, qTx |-> qTx, qEnd |-> qEnd, qLk |-> qLk]
       ELSE IF armed THEN
          [armed |-> armed, fEnd |-> fEnd,
           hasB |-> hasB, bTx |-> bTx, bLk |-> bLk,
           qd |-> TRUE, qTx |-> tx, qEnd |-> endUs, qLk |-> lastKey]
       ELSE
          [armed |-> TRUE, fEnd |-> endUs,
           hasB |-> TRUE, bTx |-> tx, bLk |-> lastKey,
           qd |-> FALSE, qTx |-> None, qEnd |-> None, qLk |-> None]

(* UplinkService::tick arms an initial burst when nothing is pending. *)
ArmInitial ==
    /\ ~pending /\ ~rfArmed /\ ~rfQueued /\ ~rfKeyed /\ ~busyPending
    /\ now + ArmFloor <= LastTx
    /\ LET tx == now + ArmFloor
           endUs == tx + Air + Tail
           lk == tx + KeyLate
           r == RfArm(tx, endUs, lk, rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
                      rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey)
       IN /\ pending' = TRUE /\ pendingTx' = tx
          /\ rfArmed' = r.armed /\ rfEnd' = r.fEnd
          /\ rfHasBurst' = r.hasB /\ rfBurstTx' = r.bTx /\ rfBurstLastKey' = r.bLk
          /\ rfQueued' = r.qd /\ rfQueuedTx' = r.qTx /\ rfQueuedEnd' = r.qEnd /\ rfQueuedLastKey' = r.qLk
    /\ UNCHANGED <<now, rfKeyed, rfKeyEnd, busyPending, busyAt, busyTx,
                   cutMidTx, missedDeferred>>

(* Rf CCA finds the channel busy at rfBurstTx - CcaLead: removes burst, queues Busy event. *)
CcaBusy ==
    /\ rfArmed /\ rfHasBurst /\ ~rfKeyed /\ ~busyPending
    /\ now + CcaLead >= rfBurstTx /\ now <= rfBurstLastKey
    /\ rfHasBurst' = FALSE /\ rfBurstTx' = None /\ rfBurstLastKey' = None
    /\ busyPending' = TRUE /\ busyAt' = now /\ busyTx' = rfBurstTx
    /\ UNCHANGED <<now, pending, pendingTx, rfArmed, rfEnd,
                   rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                   rfKeyed, rfKeyEnd, cutMidTx, missedDeferred>>

(* Rf CCA finds the channel clear and keys the burst on air at rfBurstTx..rfBurstLastKey. *)
KeyBurst ==
    /\ rfArmed /\ rfHasBurst /\ ~rfKeyed
    /\ now >= rfBurstTx /\ now <= rfBurstLastKey
    /\ rfHasBurst' = FALSE /\ rfBurstTx' = None /\ rfBurstLastKey' = None
    /\ rfKeyed' = TRUE /\ rfKeyEnd' = now + Air
    /\ UNCHANGED <<now, pending, pendingTx, rfArmed, rfEnd,
                   rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                   busyPending, busyAt, busyTx, cutMidTx, missedDeferred>>

(* Rf drops a burst that was already past rfBurstLastKey when its dwell started. *)
ExpireBurst ==
    /\ rfArmed /\ rfHasBurst /\ ~rfKeyed
    /\ now > rfBurstLastKey
    /\ rfHasBurst' = FALSE /\ rfBurstTx' = None /\ rfBurstLastKey' = None
    /\ pending' = FALSE /\ pendingTx' = None
    /\ missedDeferred' = TRUE
    /\ UNCHANGED <<now, rfArmed, rfEnd,
                   rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                   rfKeyed, rfKeyEnd, busyPending, busyAt, busyTx, cutMidTx>>

(* On-air transmission finishes cleanly when now = rfKeyEnd. *)
TxDone ==
    /\ rfKeyed /\ now = rfKeyEnd
    /\ rfKeyed' = FALSE /\ rfKeyEnd' = None
    /\ pending' = FALSE /\ pendingTx' = None
    /\ UNCHANGED <<now, rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
                   rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                   busyPending, busyAt, busyTx, cutMidTx, missedDeferred>>

(* UplinkService::apply(Busy) -> defer(). *)
HandleBusy ==
    /\ busyPending
    /\ busyPending' = FALSE /\ busyAt' = None /\ busyTx' = None
    /\ IF ~pending \/ busyTx # pendingTx THEN
          UNCHANGED <<now, pending, pendingTx,
                      rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
                      rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                      rfKeyed, rfKeyEnd, cutMidTx, missedDeferred>>
       ELSE
          \E backoff \in BackoffLo..BackoffHi :
             LET earliest == IF now + ArmFloor > busyAt + BackoffLo
                             THEN now + ArmFloor ELSE busyAt + BackoffLo
                 newTx == busyAt + backoff
             IN IF newTx >= earliest /\ newTx <= LastTx THEN
                   LET endUs == newTx + Air + Tail
                       lk == newTx + KeyLate
                       a0 == IF AbortOnDefer THEN FALSE ELSE rfArmed
                       e0 == IF AbortOnDefer THEN None ELSE rfEnd
                       hb0 == IF AbortOnDefer THEN FALSE ELSE rfHasBurst
                       bt0 == IF AbortOnDefer THEN None ELSE rfBurstTx
                       bl0 == IF AbortOnDefer THEN None ELSE rfBurstLastKey
                       q0 == IF AbortOnDefer THEN FALSE ELSE rfQueued
                       qt0 == IF AbortOnDefer THEN None ELSE rfQueuedTx
                       qe0 == IF AbortOnDefer THEN None ELSE rfQueuedEnd
                       ql0 == IF AbortOnDefer THEN None ELSE rfQueuedLastKey
                       r == RfArm(newTx, endUs, lk, a0, e0, hb0, bt0, bl0, q0, qt0, qe0, ql0)
                   IN /\ pending' = TRUE /\ pendingTx' = newTx
                      /\ rfArmed' = r.armed /\ rfEnd' = r.fEnd
                      /\ rfHasBurst' = r.hasB /\ rfBurstTx' = r.bTx /\ rfBurstLastKey' = r.bLk
                      /\ rfQueued' = r.qd /\ rfQueuedTx' = r.qTx /\ rfQueuedEnd' = r.qEnd /\ rfQueuedLastKey' = r.qLk
                      /\ UNCHANGED <<now, rfKeyed, rfKeyEnd, cutMidTx, missedDeferred>>
                ELSE
                   /\ pending' = FALSE /\ pendingTx' = None
                   /\ UNCHANGED <<now,
                                  rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
                                  rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey,
                                  rfKeyed, rfKeyEnd, cutMidTx, missedDeferred>>

(* Time advances one tick: the radio services any live flying burst by its due instant,
   and finishes the flying dwell at rfEnd (adopting any queued dwell). *)
Tick ==
    /\ now < WindowEnd
    /\ ~(rfKeyed /\ now = rfKeyEnd)
    /\ ~(rfArmed /\ rfHasBurst /\ ~rfKeyed /\ now >= rfBurstTx)
    /\ LET t == now + 1
           finishes == rfArmed /\ t >= rfEnd
           cut == finishes /\ rfKeyed /\ t < rfKeyEnd
       IN /\ now' = t
          /\ cutMidTx' = (cutMidTx \/ cut)
          /\ IF finishes THEN
                IF rfQueued THEN
                   /\ rfArmed' = TRUE /\ rfEnd' = rfQueuedEnd
                   /\ rfHasBurst' = TRUE /\ rfBurstTx' = rfQueuedTx /\ rfBurstLastKey' = rfQueuedLastKey
                   /\ rfQueued' = FALSE /\ rfQueuedTx' = None /\ rfQueuedEnd' = None /\ rfQueuedLastKey' = None
                ELSE
                   /\ rfArmed' = FALSE /\ rfEnd' = None
                   /\ rfHasBurst' = FALSE /\ rfBurstTx' = None /\ rfBurstLastKey' = None
                   /\ UNCHANGED <<rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey>>
             ELSE
                UNCHANGED <<rfArmed, rfEnd, rfHasBurst, rfBurstTx, rfBurstLastKey,
                            rfQueued, rfQueuedTx, rfQueuedEnd, rfQueuedLastKey>>
          /\ IF cut THEN
                /\ rfKeyed' = FALSE /\ rfKeyEnd' = None /\ pending' = FALSE /\ pendingTx' = None
             ELSE
                UNCHANGED <<rfKeyed, rfKeyEnd, pending, pendingTx>>
    /\ UNCHANGED <<busyPending, busyAt, busyTx, missedDeferred>>

Next ==
    ArmInitial \/ CcaBusy \/ KeyBurst \/ ExpireBurst \/ TxDone \/ HandleBusy \/ Tick

Spec == Init /\ [][Next]_vars

NoMidTxCutoff == ~cutMidTx
NoExpiredDeferral == ~missedDeferred
=============================================================================
