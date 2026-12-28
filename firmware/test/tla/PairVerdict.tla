---------------------------- MODULE PairVerdict ----------------------------
(* Pairing acknowledgements and verdicts on ConfigService
   (products/common/services/config_pair.cpp, config_service.cpp,
   config_link.cpp) over ConfigChannel's single held_frame_ slot
   (core/comms/config.cpp) while BravoService runs in the same loop pass.
   Two phones (1 and 2) may connect, drop and reconnect with a new connection
   generation, issue GET or PAIR commands (or confirm a staged Pair prompt on
   the glass while a reply is held), and hit BLE WouldBlock backpressure.
   QueueVerdicts = FALSE is the code as it was: start_pairing and pairing_ended
   write directly to ConfigChannel even when held_frame_ is occupied, dropping
   or overwriting verdicts.
   QueueVerdicts = TRUE queues pairing acknowledgements in a 3-slot FIFO while
   ConfigChannel is replying or earlier pairing acks are queued, drains them
   in resume_replies / tick before popping new rx frames, and drops entries
   for disconnected peers. *)
EXTENDS Naturals, Sequences

CONSTANTS MaxSteps, QueueVerdicts

Peers == {1, 2}
NoPeer == [p |-> 0, c |-> 0]

VARIABLES
    conn,
    claim,
    holding, heldPeer, heldKind,
    pairingPeer, pairReq, pendingPair,
    bravoActive,
    ackQueue,
    samePeerPendingCancel,
    verdictDropped, staleDelivered, outOfOrder, queueOverflow,
    steps

vars == <<conn, claim, holding, heldPeer, heldKind,
          pairingPeer, pairReq, pendingPair, bravoActive, ackQueue,
          samePeerPendingCancel,
          verdictDropped, staleDelivered, outOfOrder, queueOverflow, steps>>

Live(pr) == pr.p \in Peers /\ conn[pr.p] = pr.c /\ pr.c > 0
Holds(cl, pr) == cl # NoPeer /\ cl = pr
Replying == holding \/ (QueueVerdicts /\ Len(ackQueue) > 0)

Init ==
    /\ conn = [p \in Peers |-> 1]
    /\ claim = NoPeer
    /\ holding = FALSE /\ heldPeer = NoPeer /\ heldKind = "none"
    /\ pairingPeer = NoPeer /\ pairReq = FALSE /\ pendingPair = FALSE
    /\ bravoActive = FALSE
    /\ ackQueue = <<>>
    /\ samePeerPendingCancel = [p \in Peers |-> FALSE]
    /\ verdictDropped = FALSE /\ staleDelivered = FALSE
    /\ outOfOrder = FALSE /\ queueOverflow = FALSE
    /\ steps = 0

\* ConfigChannel::deliver(pr, kind) under claim cl when BLE send returns block \in BOOLEAN
Deliver(cl, h, hp, hk, pr, kind, block) ==
    LET holdersTurn == Holds(cl, pr) /\ ~Holds(cl, hp)
        full == h /\ ~holdersTurn
        isPairAck == kind \in {"cancelled", "pair", "verdict"}
        heldIsPairAck == h /\ hk \in {"cancelled", "pair", "verdict"}
    IN IF full THEN
         [h |-> h, hp |-> hp, hk |-> hk, dropped |-> isPairAck, delivered |-> FALSE]
       ELSE IF ~Live(pr) THEN
         [h |-> h, hp |-> hp, hk |-> hk, dropped |-> FALSE, delivered |-> FALSE]
       ELSE IF block THEN
         [h |-> TRUE, hp |-> pr, hk |-> kind,
          dropped |-> (heldIsPairAck /\ Live(hp)),
          delivered |-> FALSE]
       ELSE
         [h |-> h, hp |-> hp, hk |-> hk, dropped |-> FALSE, delivered |-> TRUE]

\* Send or enqueue a pairing acknowledgement (cancelled, pair, verdict)
EmitPairAck(cl, h, hp, hk, q, pr, kind, block) ==
    IF ~Live(pr) THEN
      [h |-> h, hp |-> hp, hk |-> hk, q |-> q,
       dropped |-> FALSE, delivered |-> FALSE, overflow |-> FALSE]
    ELSE IF QueueVerdicts /\ (h \/ Len(q) > 0) THEN
      IF Len(q) >= 3 THEN
        [h |-> h, hp |-> hp, hk |-> hk, q |-> q,
         dropped |-> TRUE, delivered |-> FALSE, overflow |-> TRUE]
      ELSE
        [h |-> h, hp |-> hp, hk |-> hk, q |-> Append(q, [pr |-> pr, k |-> kind]),
         dropped |-> FALSE, delivered |-> FALSE, overflow |-> FALSE]
    ELSE
      LET d == Deliver(cl, h, hp, hk, pr, kind, block) IN
      [h |-> d.h, hp |-> d.hp, hk |-> d.hk, q |-> q,
       dropped |-> d.dropped, delivered |-> d.delivered, overflow |-> FALSE]

\* Drop and optionally reconnect a phone on session p with a new connection id
DropOrReconnect(p) ==
    /\ steps < MaxSteps /\ conn[p] = 1
    /\ steps' = steps + 1
    /\ \E nextC \in {0, 2} :
       LET gone == [p |-> p, c |-> 1]
           dropClaim == claim = gone
           dropPairing == pairingPeer = gone
           q1 == SelectSeq(ackQueue, LAMBDA e : e.pr # gone)
       IN
         /\ conn' = [conn EXCEPT ![p] = nextC]
         /\ claim' = IF dropClaim THEN NoPeer ELSE claim
         /\ pendingPair' = IF dropClaim THEN FALSE ELSE pendingPair
         /\ holding' = IF dropClaim THEN FALSE ELSE holding
         /\ heldPeer' = IF dropClaim THEN NoPeer ELSE heldPeer
         /\ heldKind' = IF dropClaim THEN "none" ELSE heldKind
         /\ pairingPeer' = IF dropPairing THEN NoPeer ELSE pairingPeer
         /\ ackQueue' = q1
         /\ samePeerPendingCancel' = [samePeerPendingCancel EXCEPT ![p] = FALSE]
         /\ UNCHANGED <<pairReq, bravoActive, verdictDropped, staleDelivered,
                        outOfOrder, queueOverflow>>

\* One main loop pass: ConfigLinkService::tick, ScreenService::tick, BravoService::tick
Pass ==
    /\ steps < MaxSteps
    /\ steps' = steps + 1
    /\ \E heldRes \in (IF ~holding THEN {"none"}
                       ELSE IF Live(heldPeer) THEN {"ok", "block"}
                       ELSE {"down"}),
          rxPeer \in Peers,
          rxCmd \in {"none", "get", "pair", "stage_pair"},
          confirmGlass \in BOOLEAN,
          bravoEnds \in BOOLEAN,
          block1 \in BOOLEAN,
          block2 \in BOOLEAN,
          block3 \in BOOLEAN :
       LET
         \* 1. ConfigService::resume_replies -> channel_.resume()
         h1 == IF ~holding THEN FALSE
               ELSE IF heldRes = "block" THEN TRUE
               ELSE FALSE
         hp1 == IF h1 THEN heldPeer ELSE NoPeer
         hk1 == IF h1 THEN heldKind ELSE "none"
         resumedOk == holding /\ heldRes = "ok"
         stale1 == resumedOk /\ ~Live(heldPeer) /\ heldKind \in {"cancelled", "pair", "verdict"}
         o1 == resumedOk /\ heldKind = "pair" /\ samePeerPendingCancel[heldPeer.p]
         sp1 == IF resumedOk /\ heldKind = "cancelled"
                THEN [samePeerPendingCancel EXCEPT ![heldPeer.p] = FALSE]
                ELSE samePeerPendingCancel

         \* 2. ConfigService::resume_replies -> flush_pairing_acks (head of queue if !h1)
         canFlush == QueueVerdicts /\ ~h1 /\ Len(ackQueue) > 0
         flushed == IF canFlush THEN Head(ackQueue) ELSE [pr |-> NoPeer, k |-> "none"]
         q1 == IF canFlush THEN Tail(ackQueue) ELSE ackQueue
         fd == IF canFlush /\ Live(flushed.pr)
               THEN Deliver(claim, h1, hp1, hk1, flushed.pr, flushed.k, block1)
               ELSE [h |-> h1, hp |-> hp1, hk |-> hk1,
                     dropped |-> FALSE, delivered |-> FALSE]
         h2 == fd.h
         hp2 == fd.hp
         hk2 == fd.hk
         o2 == o1 \/ (fd.delivered /\ flushed.k = "pair" /\ sp1[flushed.pr.p])
         sp2 == IF fd.delivered /\ flushed.k = "cancelled"
                THEN [sp1 EXCEPT ![flushed.pr.p] = FALSE]
                ELSE sp1

         \* 3. ConfigLinkService::tick -> while (!config_.replying() && pop rx)
         replying2 == h2 \/ (QueueVerdicts /\ Len(q1) > 0)
         rxPr == [p |-> rxPeer, c |-> conn[rxPeer]]
         canRx == ~replying2 /\ rxCmd # "none" /\ Live(rxPr)
         admitted == canRx /\ (claim = NoPeer \/ claim = rxPr)
         claim3 == IF admitted THEN rxPr ELSE claim

         isGet == admitted /\ rxCmd = "get"
         isStage == admitted /\ rxCmd = "stage_pair" /\ ~pendingPair
         isPairRx == admitted /\ rxCmd = "pair" /\ ~pendingPair
         isRefused == canRx /\ ~admitted

         g1 == IF isGet \/ isStage THEN Deliver(claim3, h2, hp2, hk2, rxPr, "get", block2)
               ELSE IF isRefused THEN Deliver(claim3, h2, hp2, hk2, rxPr, "refused", block2)
               ELSE [h |-> h2, hp |-> hp2, hk |-> hk2, dropped |-> FALSE, delivered |-> FALSE]

         pending3 == pendingPair \/ isStage

         \* 4. ScreenService::tick may confirm a staged Pair prompt even while replying!
         isConfirm == ~isPairRx /\ pending3 /\ confirmGlass /\ claim3 # NoPeer
         pending4 == IF isConfirm THEN FALSE ELSE pending3
         startsPair == isPairRx \/ isConfirm
         starter == IF isPairRx THEN rxPr ELSE claim3

         \* start_pairing: cancel old pairingPeer (if any), then send Pair
         hasOld == startsPair /\ pairingPeer # NoPeer
         sameReplaces == hasOld /\ pairingPeer = starter
         c1 == IF hasOld
               THEN EmitPairAck(claim3, g1.h, g1.hp, g1.hk, q1, pairingPeer, "cancelled", block2)
               ELSE [h |-> g1.h, hp |-> g1.hp, hk |-> g1.hk, q |-> q1,
                     dropped |-> FALSE, delivered |-> FALSE, overflow |-> FALSE]
         sp3 == IF sameReplaces /\ ~c1.delivered
                THEN [sp2 EXCEPT ![starter.p] = TRUE]
                ELSE sp2
         p1 == IF startsPair
               THEN EmitPairAck(claim3, c1.h, c1.hp, c1.hk, c1.q, starter, "pair", block3)
               ELSE [h |-> c1.h, hp |-> c1.hp, hk |-> c1.hk, q |-> c1.q,
                     dropped |-> FALSE, delivered |-> FALSE, overflow |-> FALSE]
         o3 == o2 \/ (p1.delivered /\ sp3[starter.p])

         pairingPeer3 == IF startsPair THEN starter ELSE pairingPeer
         pairReq3 == IF startsPair THEN TRUE ELSE pairReq

         \* 5. BravoService::tick: take_pair_request, then optionally pairing_ended
         took == pairReq3
         bravoActive4 == bravoActive \/ took
         endsNow == bravoActive4 /\ bravoEnds /\ pairingPeer3 # NoPeer
         v1 == IF endsNow
               THEN EmitPairAck(claim3, p1.h, p1.hp, p1.hk, p1.q, pairingPeer3, "verdict", block3)
               ELSE [h |-> p1.h, hp |-> p1.hp, hk |-> p1.hk, q |-> p1.q,
                     dropped |-> FALSE, delivered |-> FALSE, overflow |-> FALSE]
         pairingPeer4 == IF endsNow THEN NoPeer ELSE pairingPeer3
         bravoActive5 == IF endsNow THEN FALSE ELSE bravoActive4
       IN
         /\ claim' = claim3
         /\ pendingPair' = pending4
         /\ holding' = v1.h
         /\ heldPeer' = v1.hp
         /\ heldKind' = v1.hk
         /\ pairingPeer' = pairingPeer4
         /\ pairReq' = FALSE
         /\ bravoActive' = bravoActive5
         /\ ackQueue' = v1.q
         /\ samePeerPendingCancel' = sp3
         /\ verdictDropped' = (verdictDropped \/ fd.dropped \/ c1.dropped \/ p1.dropped \/ v1.dropped)
         /\ staleDelivered' = (staleDelivered \/ stale1)
         /\ outOfOrder' = (outOfOrder \/ o3)
         /\ queueOverflow' = (queueOverflow \/ c1.overflow \/ p1.overflow \/ v1.overflow)
         /\ UNCHANGED conn

Next == (\E p \in Peers : DropOrReconnect(p)) \/ Pass

Spec == Init /\ [][Next]_vars

\* No pairing acknowledgement or verdict for a live phone is ever dropped under backpressure
NoDroppedPairVerdict == ~verdictDropped

\* A disconnected phone's pairing verdict never reaches a new phone on the same session id
NoStaleVerdict == ~staleDelivered

\* A replacement PAIR from the same phone delivers Cancelled before Pair
OrderPreserved == ~outOfOrder

\* The 3-slot pairing ack queue never overflows
QueueBounded == ~queueOverflow /\ Len(ackQueue) <= 3

=============================================================================
