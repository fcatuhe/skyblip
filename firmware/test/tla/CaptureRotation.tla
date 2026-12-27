---------------------------- MODULE CaptureRotation ----------------------------
(* CaptureService::drain, next_run, announce_rotation, prepare_spare,
   stop_on_refusal, write_gap, close and write_end
   (products/common/services/capture.cpp) against Recorder and RecordStore.
   Records are kinds: R regular, B Boot, C Config, G rotation Gap, E End.
   A rotation is the allocator charging the open session a recycled sector, at
   a claim, a spare's prepare, or an external Flights eviction.
   rotNeed \in 0..2 tracks whether the next record must be B (2) or C (1)
   after a rotation Gap; rotBroken records any violation (RotationMarked).
   Feature toggles:
     Fixed: FALSE writes G alone and pushes B, C to the queue tail.
     SkipPrepareOnDisarm: TRUE skips prepare_spare once disarmed.
     AnnounceOnClose: TRUE announces any pending rotation before End, including
       preparing the sector End needs when slots_left = 0.
     ReserveTailForRotation: TRUE keeps announce_rotation out of the 2 reserved
       tail slots when no sector exists beyond this one. *)
EXTENDS Naturals, Sequences

CONSTANTS S, P, W, QCap, MaxFeed, MaxRot,
          Fixed, SkipPrepareOnDisarm, AnnounceOnClose, ReserveTailForRotation

TailSlots == 2
RotRecs == 3

VARIABLES queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond,
          allocLost, capLost, rotStep,
          armed, open, ended, endWritten, gapOnRefusal, stopped,
          pc, written, fed, rots, owned, disarmedSpareEvict

vars == <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond,
          allocLost, capLost, rotStep,
          armed, open, ended, endWritten, gapOnRefusal, stopped,
          pc, written, fed, rots, owned, disarmedSpareEvict>>

Min(a, b) == IF a < b THEN a ELSE b
SlotsLeft == IF ~claimed \/ slot = S THEN 0 ELSE S - slot
RunSlots == IF ~claimed \/ slot = S THEN 1
            ELSE Min(Min(P - (slot % P), S - slot), P)

NextRun(most) ==
    LET run == Min(Min(RunSlots, most), Len(queue))
        left == SlotsLeft
    IN IF left > TailSlots /\ run <= left - TailSlots THEN run
       ELSE IF spare \/ roomBeyond THEN run
       ELSE IF left > TailSlots THEN left - TailSlots ELSE 0

StepNeed(need, k) ==
    IF need = 2 THEN IF k = "B" THEN 1 ELSE 99
    ELSE IF need = 1 THEN IF k = "C" THEN 0 ELSE 99
    ELSE IF k = "G" THEN 2 ELSE 0

ApplyRecs(need, ks) ==
    IF Len(ks) = 1 THEN StepNeed(need, ks[1])
    ELSE IF ks = <<"G", "B", "C">> THEN IF need = 0 THEN 0 ELSE 99
    ELSE IF need = 0 /\ \A i \in 1..Len(ks) : ks[i] # "G" THEN 0
    ELSE 99

Init == /\ queue = <<"B", "C">>
        /\ rotNeed = 0 /\ rotBroken = FALSE
        /\ slot = S /\ claimed = FALSE /\ spare = FALSE /\ roomBeyond = TRUE
        /\ allocLost = 0 /\ capLost = 0 /\ rotStep = 0
        /\ armed = TRUE /\ open = TRUE /\ ended = FALSE
        /\ endWritten = FALSE /\ gapOnRefusal = FALSE /\ stopped = "None"
        /\ pc = "idle" /\ written = 0 /\ fed = 0 /\ rots = 0 /\ owned = 0
        /\ disarmedSpareEvict = FALSE

Push(q, k) == IF Len(q) < QCap THEN Append(q, k) ELSE q

FlightsEvicts ==
    /\ pc = "idle" /\ open /\ owned >= 2 /\ rots < MaxRot /\ SlotsLeft >= TailSlots
    /\ owned' = owned - 1
    /\ rots' = rots + 1
    /\ allocLost' = allocLost + 1
    /\ roomBeyond' = (owned - 1 >= 2)
    /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, capLost, rotStep,
                   armed, open, ended, endWritten, gapOnRefusal, stopped,
                   pc, written, fed, disarmedSpareEvict>>

Feed == /\ pc = "idle" /\ armed /\ fed < MaxFeed
        /\ queue' = Push(queue, "R")
        /\ fed' = fed + 1
        /\ UNCHANGED <<rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                       armed, open, ended, endWritten, gapOnRefusal, stopped,
                       pc, written, rots, owned, disarmedSpareEvict>>

Disarm == /\ pc = "idle" /\ armed
          /\ armed' = FALSE
          /\ stopped' = IF stopped = "None" THEN "Pilot" ELSE stopped
          /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                         open, ended, endWritten, gapOnRefusal,
                         pc, written, fed, rots, owned, disarmedSpareEvict>>

BeginPass == /\ pc = "idle" /\ open
             /\ IF stopped = "NoSectors"
                THEN pc' = "close_end" /\ written' = 0
                ELSE pc' = "drain" /\ written' = 0
             /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                            armed, open, ended, endWritten, gapOnRefusal, stopped,
                            fed, rots, owned, disarmedSpareEvict>>

CanAppend == (claimed /\ slot < S) \/ spare \/ roomBeyond

ClaimRot(r) ==
    /\ r \in {0, 1}
    /\ rots + r <= MaxRot
    /\ (r = 1 => (owned >= 2 /\ ~spare))

Appended(ks, r) ==
    LET wanted == ~claimed \/ slot = S
        nxt == ApplyRecs(rotNeed, ks)
    IN /\ IF wanted
          THEN /\ slot' = Len(ks) /\ claimed' = TRUE /\ spare' = FALSE
               /\ owned' = owned + 1 - r
               /\ rots' = rots + r
               /\ allocLost' = allocLost + r
          ELSE /\ slot' = slot + Len(ks)
               /\ UNCHANGED <<claimed, spare, owned, rots, allocLost>>
       /\ rotBroken' = (rotBroken \/ nxt = 99)
       /\ rotNeed' = IF nxt = 99 THEN 0 ELSE nxt

RunStep ==
    /\ pc = "drain"
    /\ Len(queue) > 0 /\ written < W
    /\ LET run == NextRun(W - written) IN
       IF run = 0
       THEN \/ /\ pc' = "idle"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>
            \/ /\ armed' = FALSE
               /\ stopped' = "NoSectors"
               /\ IF SlotsLeft >= TailSlots
                  THEN /\ rotBroken' = (rotBroken \/ rotNeed # 0)
                       /\ rotNeed' = 0
                       /\ slot' = slot + 1
                       /\ gapOnRefusal' = TRUE
                  ELSE /\ UNCHANGED <<rotNeed, rotBroken, slot, gapOnRefusal>>
               /\ pc' = "close_end"
               /\ UNCHANGED <<queue, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              open, ended, endWritten, written, fed, rots, owned, disarmedSpareEvict>>
       ELSE LET ks == SubSeq(queue, 1, run) IN
            \/ /\ pc' = "close"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>
            \/ /\ CanAppend
               /\ \E r \in {0, 1} :
                    /\ ClaimRot(r)
                    /\ Appended(ks, r)
                    /\ queue' = SubSeq(queue, run + 1, Len(queue))
                    /\ written' = written + run
                    /\ pc' = "announce"
                    /\ UNCHANGED <<roomBeyond, capLost, rotStep, armed, open, ended, endWritten,
                                   gapOnRefusal, stopped, fed, disarmedSpareEvict>>

AnnounceFits ==
    /\ RunSlots >= RotRecs
    /\ (~ReserveTailForRotation \/ spare \/ roomBeyond \/ SlotsLeft >= RotRecs + TailSlots)

Announce ==
    /\ pc = "announce"
    /\ LET lost == capLost + allocLost IN
       IF lost = 0
       THEN /\ pc' = "drain" /\ allocLost' = 0
            /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, capLost, rotStep,
                           armed, open, ended, endWritten, gapOnRefusal, stopped,
                           written, fed, rots, owned, disarmedSpareEvict>>
       ELSE IF ~Fixed
       THEN \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "close"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>
            \/ /\ CanAppend
               /\ \E r \in {0, 1} :
                    /\ ClaimRot(r)
                    /\ LET wanted == ~claimed \/ slot = S
                           nxt == ApplyRecs(rotNeed, <<"G">>)
                       IN /\ IF wanted
                             THEN /\ slot' = 1 /\ claimed' = TRUE /\ spare' = FALSE
                                  /\ owned' = owned + 1 - r
                                  /\ rots' = rots + r
                                  /\ allocLost' = r
                             ELSE /\ slot' = slot + 1 /\ allocLost' = 0
                                  /\ UNCHANGED <<claimed, spare, owned, rots>>
                          /\ rotBroken' = (rotBroken \/ nxt = 99)
                          /\ rotNeed' = IF nxt = 99 THEN 0 ELSE nxt
                    /\ capLost' = 0
                    /\ queue' = Push(Push(queue, "B"), "C")
                    /\ pc' = "drain"
                    /\ UNCHANGED <<roomBeyond, rotStep, armed, open, ended, endWritten,
                                   gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>
       ELSE IF ~AnnounceFits
       THEN /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "drain"
            /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, rotStep,
                           armed, open, ended, endWritten, gapOnRefusal, stopped,
                           written, fed, rots, owned, disarmedSpareEvict>>
       ELSE \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "close"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>
            \/ /\ Appended(<<"G", "B", "C">>, 0)
               /\ capLost' = 0 /\ allocLost' = 0
               /\ pc' = "drain"
               /\ UNCHANGED <<queue, roomBeyond, rotStep, armed, open, ended, endWritten,
                              gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>

Prepare ==
    /\ pc = "drain"
    /\ (Len(queue) = 0 \/ written >= W)
    /\ IF SkipPrepareOnDisarm /\ ~armed
       THEN /\ pc' = "close"
            /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                           armed, open, ended, endWritten, gapOnRefusal, stopped,
                           written, fed, rots, owned, disarmedSpareEvict>>
       ELSE \/ /\ (spare \/ ~roomBeyond)
               /\ pc' = "close"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>
            \/ /\ ~spare /\ roomBeyond
               /\ \E r \in {0, 1} :
                    /\ ClaimRot(r)
                    /\ spare' = TRUE
                    /\ rots' = rots + r
                    /\ owned' = owned - r
                    /\ allocLost' = allocLost + r
                    /\ disarmedSpareEvict' = (disarmedSpareEvict \/ (~armed /\ r = 1))
                    /\ pc' = "close"
                    /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, roomBeyond, capLost, rotStep,
                                   armed, open, ended, endWritten, gapOnRefusal, stopped,
                                   written, fed>>
            \/ /\ ~spare /\ roomBeyond
               /\ pc' = "close"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              armed, open, ended, endWritten, gapOnRefusal, stopped,
                              written, fed, rots, owned, disarmedSpareEvict>>

Close ==
    /\ pc = "close"
    /\ IF ~armed /\ Len(queue) = 0
       THEN IF ~AnnounceOnClose
            THEN /\ pc' = "close_end"
                 /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                                armed, open, ended, endWritten, gapOnRefusal, stopped,
                                written, fed, rots, owned, disarmedSpareEvict>>
            ELSE IF rotStep = 1
            THEN \/ /\ pc' = "idle"
                    /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                                   armed, open, ended, endWritten, gapOnRefusal, stopped,
                                   written, fed, rots, owned, disarmedSpareEvict>>
                 \/ /\ CanAppend
                    /\ \E r \in {0, 1} :
                         /\ ClaimRot(r)
                         /\ Appended(<<"B">>, r)
                         /\ rotStep' = 2
                         /\ pc' = "close"
                         /\ UNCHANGED <<queue, roomBeyond, capLost, armed, open, ended, endWritten,
                                        gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>
            ELSE IF rotStep = 2
            THEN \/ /\ pc' = "idle"
                    /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                                   armed, open, ended, endWritten, gapOnRefusal, stopped,
                                   written, fed, rots, owned, disarmedSpareEvict>>
                 \/ /\ CanAppend
                    /\ \E r \in {0, 1} :
                         /\ ClaimRot(r)
                         /\ Appended(<<"C">>, r)
                         /\ rotStep' = 0
                         /\ pc' = "close"
                         /\ UNCHANGED <<queue, roomBeyond, capLost, armed, open, ended, endWritten,
                                        gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>
            ELSE LET lost == capLost + allocLost IN
                 IF lost = 0 /\ SlotsLeft = 0 /\ ~spare /\ roomBeyond
                 THEN \/ /\ pc' = "idle"
                         /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                                        armed, open, ended, endWritten, gapOnRefusal, stopped,
                                        written, fed, rots, owned, disarmedSpareEvict>>
                      \/ \E r \in {0, 1} :
                           /\ ClaimRot(r)
                           /\ spare' = TRUE
                           /\ rots' = rots + r
                           /\ owned' = owned - r
                           /\ allocLost' = allocLost + r
                           /\ pc' = "close"
                           /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, roomBeyond, capLost, rotStep,
                                          armed, open, ended, endWritten, gapOnRefusal, stopped,
                                          written, fed, disarmedSpareEvict>>
                 ELSE IF lost > 0 /\ (spare \/ roomBeyond \/ SlotsLeft >= RotRecs + 1)
                 THEN IF RunSlots >= RotRecs
                      THEN \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "idle"
                              /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, rotStep,
                                             armed, open, ended, endWritten, gapOnRefusal, stopped,
                                             written, fed, rots, owned, disarmedSpareEvict>>
                           \/ /\ Appended(<<"G", "B", "C">>, 0)
                              /\ capLost' = 0 /\ allocLost' = 0
                              /\ pc' = "close"
                              /\ UNCHANGED <<queue, roomBeyond, rotStep, armed, open, ended, endWritten,
                                             gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>
                      ELSE \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "idle"
                              /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, rotStep,
                                             armed, open, ended, endWritten, gapOnRefusal, stopped,
                                             written, fed, rots, owned, disarmedSpareEvict>>
                           \/ /\ CanAppend
                              /\ \E r \in {0, 1} :
                                   /\ ClaimRot(r)
                                   /\ LET wanted == ~claimed \/ slot = S
                                          nxt == ApplyRecs(rotNeed, <<"G">>)
                                      IN /\ IF wanted
                                            THEN /\ slot' = 1 /\ claimed' = TRUE /\ spare' = FALSE
                                                 /\ owned' = owned + 1 - r
                                                 /\ rots' = rots + r
                                                 /\ allocLost' = r
                                            ELSE /\ slot' = slot + 1 /\ allocLost' = 0
                                                 /\ UNCHANGED <<claimed, spare, owned, rots>>
                                         /\ rotBroken' = (rotBroken \/ nxt = 99)
                                         /\ rotNeed' = IF nxt = 99 THEN 0 ELSE nxt
                                   /\ capLost' = 0
                                   /\ rotStep' = 1
                                   /\ pc' = "close"
                                   /\ UNCHANGED <<queue, roomBeyond, armed, open, ended, endWritten,
                                                  gapOnRefusal, stopped, written, fed, disarmedSpareEvict>>
                 ELSE /\ pc' = "close_end"
                      /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                                     armed, open, ended, endWritten, gapOnRefusal, stopped,
                                     written, fed, rots, owned, disarmedSpareEvict>>
       ELSE /\ pc' = "idle"
            /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                           armed, open, ended, endWritten, gapOnRefusal, stopped,
                           written, fed, rots, owned, disarmedSpareEvict>>

CloseEnd ==
    /\ pc = "close_end"
    /\ \/ /\ pc' = "idle"
          /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                         armed, open, ended, endWritten, gapOnRefusal, stopped,
                         written, fed, rots, owned, disarmedSpareEvict>>
       \/ IF CanAppend
          THEN \E r \in {0, 1} :
                 /\ ClaimRot(r)
                 /\ Appended(<<"E">>, r)
                 /\ open' = FALSE /\ ended' = TRUE /\ endWritten' = TRUE /\ pc' = "idle"
                 /\ UNCHANGED <<queue, roomBeyond, capLost, rotStep, armed, gapOnRefusal, stopped,
                                written, fed, disarmedSpareEvict>>
          ELSE /\ open' = FALSE /\ ended' = TRUE /\ endWritten' = FALSE /\ pc' = "idle"
               /\ UNCHANGED <<queue, rotNeed, rotBroken, slot, claimed, spare, roomBeyond, allocLost, capLost, rotStep,
                              armed, gapOnRefusal, stopped, written, fed, rots, owned,
                              disarmedSpareEvict>>

Next == FlightsEvicts \/ Feed \/ Disarm \/ BeginPass \/ RunStep \/ Announce \/ Prepare \/ Close \/ CloseEnd

Spec == Init /\ [][Next]_vars

TypeOK == /\ slot \in 0..S
          /\ Len(queue) <= QCap

RotationMarked == ~rotBroken /\ (ended => rotNeed = 0)
NoDisarmedSpareEvict == ~disarmedSpareEvict
RefusalWritesGapAndEnd == (ended /\ stopped = "NoSectors") => (gapOnRefusal /\ endWritten)
ClosedAnnounced == (ended /\ stopped = "Pilot" /\ (spare \/ roomBeyond)) => (capLost = 0 /\ allocLost = 0)
=============================================================================
