--------------------------- MODULE LogEraseVerdict ---------------------------
(* FlightLogService::tick and serve_link (products/common/services/flight_log.cpp)
   with RecordPool's single held_ reply slot (record_pool.cpp) and RecordStore's
   step_erase / continue_read (record_store.cpp).
   Two phones can connect on the log endpoint: phone 1 (the claim holder that
   confirmed EraseLog) and phone 2 (another phone sending List/Read).
   Each phone carries a connection generation so a reconnect on the same session
   id is distinct from the peer that asked.
   RecordPool::deliver drops any send attempted while holding() is TRUE.
   HoldEraseAck = FALSE is the code as it was: step_erase finishes and calls
   answer(erase_peer_, Flights, true, Erased) even while holding() is TRUE.
   HoldEraseAck = TRUE records erase_ack_pending_ and sends Erased in serve_link
   once holding() clears, before resuming reads or popping new requests. *)
EXTENDS Naturals

CONSTANTS MaxSteps, HoldEraseAck

VARIABLES
    conn1, conn2,
    holding, heldPeer, heldConn, heldKind,
    fRead, fPeer, fConn, fLeft, fOvertaken,
    dRead, dPeer, dConn, dLeft,
    erasing, eraseSteps, erasePeer, eraseConn,
    eraseAckPending, eraseAckPeer, eraseAckConn,
    eraseAsked, eraseFinished, eraseAckDelivered, eraseAckDropped,
    erasedRecordSent, staleVerdictDelivered,
    steps

vars == <<conn1, conn2, holding, heldPeer, heldConn, heldKind,
          fRead, fPeer, fConn, fLeft, fOvertaken,
          dRead, dPeer, dConn, dLeft,
          erasing, eraseSteps, erasePeer, eraseConn,
          eraseAckPending, eraseAckPeer, eraseAckConn,
          eraseAsked, eraseFinished, eraseAckDelivered, eraseAckDropped,
          erasedRecordSent, staleVerdictDelivered, steps>>

Replying == holding \/ eraseAckPending \/ fRead \/ dRead

PeerLive(p, c) == (p = 1 /\ conn1 = c /\ c > 0) \/ (p = 2 /\ conn2 = c /\ c > 0)

Init ==
    /\ conn1 = 1 /\ conn2 = 1
    /\ holding = FALSE /\ heldPeer = 0 /\ heldConn = 0 /\ heldKind = "none"
    /\ fRead = FALSE /\ fPeer = 0 /\ fConn = 0 /\ fLeft = 0 /\ fOvertaken = FALSE
    /\ dRead = FALSE /\ dPeer = 0 /\ dConn = 0 /\ dLeft = 0
    /\ erasing = FALSE /\ eraseSteps = 0 /\ erasePeer = 0 /\ eraseConn = 0
    /\ eraseAckPending = FALSE /\ eraseAckPeer = 0 /\ eraseAckConn = 0
    /\ eraseAsked = FALSE /\ eraseFinished = FALSE
    /\ eraseAckDelivered = FALSE /\ eraseAckDropped = FALSE
    /\ erasedRecordSent = FALSE /\ staleVerdictDelivered = FALSE
    /\ steps = 0

(* Phone 1 starts a Flights or Diagnostics read before an erase *)
StartRead(which) ==
    /\ steps < MaxSteps /\ ~erasing /\ ~Replying /\ conn1 > 0
    /\ steps' = steps + 1
    /\ IF which = "flights"
       THEN /\ fRead' = TRUE /\ fPeer' = 1 /\ fConn' = conn1 /\ fLeft' = 2 /\ fOvertaken' = FALSE
            /\ UNCHANGED <<dRead, dPeer, dConn, dLeft>>
       ELSE /\ dRead' = TRUE /\ dPeer' = 1 /\ dConn' = conn1 /\ dLeft' = 2
            /\ UNCHANGED <<fRead, fPeer, fConn, fLeft, fOvertaken>>
    /\ UNCHANGED <<conn1, conn2, holding, heldPeer, heldConn, heldKind,
                   erasing, eraseSteps, erasePeer, eraseConn,
                   eraseAckPending, eraseAckPeer, eraseAckConn,
                   eraseAsked, eraseFinished, eraseAckDelivered, eraseAckDropped,
                   erasedRecordSent, staleVerdictDelivered>>

(* Pilot confirms EraseLog on the glass (shell.h take_confirmed -> flight_log_.erase) *)
ConfirmErase ==
    /\ steps < MaxSteps /\ ~erasing /\ ~eraseAsked /\ conn1 > 0
    /\ steps' = steps + 1
    /\ erasing' = TRUE /\ eraseSteps' = 1
    /\ erasePeer' = 1 /\ eraseConn' = conn1
    /\ eraseAsked' = TRUE
    /\ fOvertaken' = fRead
    /\ eraseAckPending' = FALSE
    /\ UNCHANGED <<conn1, conn2, holding, heldPeer, heldConn, heldKind,
                   fRead, fPeer, fConn, fLeft, dRead, dPeer, dConn, dLeft,
                   eraseAckPeer, eraseAckConn,
                   eraseFinished, eraseAckDelivered, eraseAckDropped,
                   erasedRecordSent, staleVerdictDelivered>>

(* Either phone disconnects and another phone reconnects on the same session id *)
Reconnect(p) ==
    /\ steps < MaxSteps
    /\ steps' = steps + 1
    /\ IF p = 1 THEN /\ conn1 = 1 /\ conn1' = 2 /\ UNCHANGED conn2
       ELSE /\ conn2 = 1 /\ conn2' = 2 /\ UNCHANGED conn1
    /\ UNCHANGED <<holding, heldPeer, heldConn, heldKind,
                   fRead, fPeer, fConn, fLeft, fOvertaken,
                   dRead, dPeer, dConn, dLeft,
                   erasing, eraseSteps, erasePeer, eraseConn,
                   eraseAckPending, eraseAckPeer, eraseAckConn,
                   eraseAsked, eraseFinished, eraseAckDelivered, eraseAckDropped,
                   erasedRecordSent, staleVerdictDelivered>>

(* One FlightLogService::tick pass: serve_link followed by step_erase *)
Tick ==
    /\ steps < MaxSteps
    /\ steps' = steps + 1
    /\ \E heldRes \in (IF ~holding THEN {"none"}
                       ELSE IF PeerLive(heldPeer, heldConn) THEN {"ok", "block", "drop"}
                       ELSE {"drop"}),
          sendBlocks \in BOOLEAN,
          otherReq \in BOOLEAN :
       LET
         (* serve_link: deliver_held *)
         heldOk == holding /\ heldRes = "ok"
         heldDrop == holding /\ heldRes = "drop"
         stillHolding == holding /\ heldRes = "block"
         deliveredErased1 == heldOk /\ heldKind = "erased" /\ PeerLive(heldPeer, heldConn)
         stale1 == heldOk /\ heldKind = "erased" /\ ~PeerLive(heldPeer, heldConn)
         fRead1 == IF heldDrop THEN FALSE ELSE fRead
         dRead1 == IF heldDrop THEN FALSE ELSE dRead

         (* serve_link: deliver_erase_ack (when HoldEraseAck = TRUE) *)
         sendPendingAck == HoldEraseAck /\ eraseAckPending /\ ~stillHolding
         ackLive0 == PeerLive(eraseAckPeer, eraseAckConn)
         ackHeld0 == sendPendingAck /\ ackLive0 /\ sendBlocks
         deliveredErased2 == sendPendingAck /\ ackLive0 /\ ~sendBlocks
         holding1 == stillHolding \/ ackHeld0
         heldPeer1 == IF ackHeld0 THEN eraseAckPeer ELSE heldPeer
         heldConn1 == IF ackHeld0 THEN eraseAckConn ELSE heldConn
         heldKind1 == IF ackHeld0 THEN "erased" ELSE heldKind
         eraseAckPending1 == IF sendPendingAck THEN FALSE ELSE eraseAckPending

         (* serve_link: continue_read on flights then diagnostics if !holding1 *)
         fStep == ~holding1 /\ fRead1
         fSendBusy == fStep /\ fOvertaken
         fSendChunk == fStep /\ ~fOvertaken
         fLive == PeerLive(fPeer, fConn)
         fHold == fStep /\ fLive /\ sendBlocks
         fRead2 == IF ~fStep THEN fRead1
                   ELSE IF fSendBusy \/ ~fLive THEN FALSE
                   ELSE (fLeft > 1)
         fLeft2 == IF fSendChunk /\ fLive THEN fLeft - 1 ELSE fLeft
         holding2 == holding1 \/ fHold
         heldPeer2 == IF fHold THEN fPeer ELSE heldPeer1
         heldConn2 == IF fHold THEN fConn ELSE heldConn1
         heldKind2 == IF fHold THEN (IF fSendBusy THEN "busy" ELSE "chunk") ELSE heldKind1

         dStep == ~holding2 /\ dRead1
         dLive == PeerLive(dPeer, dConn)
         dHold == dStep /\ dLive /\ sendBlocks
         dRead2 == IF ~dStep THEN dRead1
                   ELSE IF ~dLive THEN FALSE
                   ELSE (dLeft > 1)
         dLeft2 == IF dStep /\ dLive THEN dLeft - 1 ELSE dLeft
         holding3 == holding2 \/ dHold
         heldPeer3 == IF dHold THEN dPeer ELSE heldPeer2
         heldConn3 == IF dHold THEN dConn ELSE heldConn2
         heldKind3 == IF dHold THEN "chunk" ELSE heldKind2

         (* serve_link: pop queued request from phone 2 when !Replying *)
         pop2 == otherReq /\ ~holding3 /\ ~eraseAckPending1 /\ ~fRead2 /\ ~dRead2 /\ conn2 > 0
         hold2 == pop2 /\ sendBlocks
         holding4 == holding3 \/ hold2
         heldPeer4 == IF hold2 THEN 2 ELSE heldPeer3
         heldConn4 == IF hold2 THEN conn2 ELSE heldConn3
         heldKind4 == IF hold2 THEN "other" ELSE heldKind3

         (* tick: flights_.step_erase() *)
         finishing == erasing /\ eraseSteps = 1
         erasing2 == IF erasing THEN (eraseSteps > 1) ELSE FALSE
         eraseSteps2 == IF erasing THEN eraseSteps - 1 ELSE 0
         eraseLive == PeerLive(erasePeer, eraseConn)

         droppedNow == ~HoldEraseAck /\ finishing /\ eraseLive /\ holding4
         sentNow == ~HoldEraseAck /\ finishing /\ eraseLive /\ ~holding4 /\ ~sendBlocks
         heldNow == ~HoldEraseAck /\ finishing /\ eraseLive /\ ~holding4 /\ sendBlocks

         queuedNow == HoldEraseAck /\ finishing /\ holding4
         sentFixNow == HoldEraseAck /\ finishing /\ ~holding4 /\ eraseLive /\ ~sendBlocks
         heldFixNow == HoldEraseAck /\ finishing /\ ~holding4 /\ eraseLive /\ sendBlocks
       IN
         /\ holding' = (holding4 \/ heldNow \/ heldFixNow)
         /\ heldPeer' = IF heldNow \/ heldFixNow THEN erasePeer ELSE heldPeer4
         /\ heldConn' = IF heldNow \/ heldFixNow THEN eraseConn ELSE heldConn4
         /\ heldKind' = IF heldNow \/ heldFixNow THEN "erased" ELSE heldKind4
         /\ fRead' = fRead2 /\ fLeft' = fLeft2
         /\ dRead' = dRead2 /\ dLeft' = dLeft2
         /\ erasing' = erasing2 /\ eraseSteps' = eraseSteps2
         /\ eraseAckPending' = (eraseAckPending1 \/ queuedNow)
         /\ eraseAckPeer' = IF queuedNow THEN erasePeer ELSE eraseAckPeer
         /\ eraseAckConn' = IF queuedNow THEN eraseConn ELSE eraseAckConn
         /\ eraseFinished' = (eraseFinished \/ finishing)
         /\ eraseAckDelivered' =
              (eraseAckDelivered \/ deliveredErased1 \/ deliveredErased2 \/ sentNow \/ sentFixNow)
         /\ eraseAckDropped' = (eraseAckDropped \/ droppedNow)
         /\ erasedRecordSent' = (erasedRecordSent \/ (fSendChunk /\ fLive /\ erasing))
         /\ staleVerdictDelivered' = (staleVerdictDelivered \/ stale1)
         /\ UNCHANGED <<conn1, conn2, fPeer, fConn, fOvertaken, dPeer, dConn,
                        erasePeer, eraseConn, eraseAsked>>

Next == StartRead("flights") \/ StartRead("diagnostics") \/ ConfirmErase
        \/ Reconnect(1) \/ Reconnect(2) \/ Tick

Spec == Init /\ [][Next]_vars

(* A live requesting phone's Erased verdict is never dropped because holding() was busy *)
NoDroppedEraseVerdict == ~eraseAckDropped

(* No erased flight record is ever sent *)
NoErasedRecordSent == ~erasedRecordSent

(* A disconnected phone's Erased verdict never reaches a new phone on the same session id *)
NoStaleVerdict == ~staleVerdictDelivered

=============================================================================
