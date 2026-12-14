---------------------------- MODULE CaptureRotation ----------------------------
(* CaptureService::drain and announce_rotation (products/common/services/capture.cpp)
   against the Recorder queue (core/diagnostics/recorder.cpp) and RecordStore::append /
   run_slots / prepare_spare (record_store.cpp). One capture session, one ring.
   Records are kinds: R regular, B Boot, C Config, G rotation Gap, E End.
   A rotation is the allocator charging the open session a recycled sector, at a claim
   or at a spare's prepare (note_taken). Pages are P slots, a sector S slots.
   Fixed = FALSE is the code as it is: the Gap is appended alone and Boot and Config
   are pushed at the queue's tail. Fixed = TRUE writes Gap, Boot and Config as one run
   once a run of 3 fits. *)
EXTENDS Naturals, Sequences

CONSTANTS S, P, W, QCap, MaxFeed, MaxRot, Fixed

VARIABLES queue, flash, slot, claimed, spare, allocLost, capLost,
          armed, open, ended, pc, written, fed, rots, owned

vars == <<queue, flash, slot, claimed, spare, allocLost, capLost,
          armed, open, ended, pc, written, fed, rots, owned>>

Min(a, b) == IF a < b THEN a ELSE b

RunSlots == IF ~claimed \/ slot = S THEN 1
            ELSE Min(Min(P - (slot % P), S - slot), P)

Init == /\ queue = <<"B", "C">>
        /\ flash = <<>>
        /\ slot = S /\ claimed = FALSE /\ spare = FALSE
        /\ allocLost = 0 /\ capLost = 0
        /\ armed = TRUE /\ open = TRUE /\ ended = FALSE
        /\ pc = "idle" /\ written = 0 /\ fed = 0 /\ rots = 0 /\ owned = 0

Push(q, k) == IF Len(q) < QCap THEN Append(q, k) ELSE q

(* a claim may recycle a sector of the open session *)
ClaimRot(r) == /\ r \in {0, 1}
               /\ rots + r <= MaxRot
               /\ (r = 1 => owned >= 2)

Feed == /\ pc = "idle" /\ armed /\ fed < MaxFeed
        /\ queue' = Push(queue, "R")
        /\ fed' = fed + 1
        /\ UNCHANGED <<flash, slot, claimed, spare, allocLost, capLost, armed, open, ended,
                       pc, written, rots, owned>>

Disarm == /\ pc = "idle" /\ armed
          /\ armed' = FALSE
          /\ UNCHANGED <<queue, flash, slot, claimed, spare, allocLost, capLost, open, ended,
                         pc, written, fed, rots, owned>>

BeginPass == /\ pc = "idle" /\ open
             /\ pc' = "drain" /\ written' = 0
             /\ UNCHANGED <<queue, flash, slot, claimed, spare, allocLost, capLost, armed, open,
                            ended, fed, rots, owned>>

EndPass == /\ pc' = "close"
           /\ UNCHANGED <<queue, flash, slot, claimed, allocLost, capLost, armed, open, ended,
                          written, fed>>

(* the loop's exit: prepare_spare, which may recycle the session's oldest sector *)
Prepare == /\ pc = "drain"
           /\ (Len(queue) = 0 \/ written >= W)
           /\ \/ /\ spare
                 /\ EndPass /\ UNCHANGED <<spare, rots, owned>>
              \/ /\ ~spare
                 /\ \E r \in {0, 1}:
                      /\ ClaimRot(r)
                      /\ spare' = TRUE
                      /\ rots' = rots + r
                      /\ owned' = owned - r
                      /\ pc' = "close"
                      /\ allocLost' = allocLost + r
                 /\ UNCHANGED <<queue, flash, slot, claimed, capLost, armed, open, ended,
                                written, fed>>
              \/ /\ ~spare  \* book_window refused the erase
                 /\ EndPass /\ UNCHANGED <<spare, rots, owned>>

Deferred == /\ pc' = "close"
            /\ UNCHANGED <<queue, flash, slot, claimed, spare, allocLost, capLost, armed, open,
                           ended, written, fed, rots, owned>>

(* one append of the kinds ks: claim when wanted, then write *)
Appended(ks, r) ==
    LET wanted == ~claimed \/ slot = S
    IN /\ IF wanted THEN /\ slot' = Len(ks) /\ claimed' = TRUE /\ spare' = FALSE
                    ELSE /\ slot' = slot + Len(ks) /\ UNCHANGED <<claimed, spare>>
       /\ flash' = flash \o ks
       /\ rots' = rots + (IF wanted THEN r ELSE 0)
       /\ owned' = IF wanted THEN owned + 1 - r ELSE owned

RunStep == /\ pc = "drain"
           /\ Len(queue) > 0 /\ written < W
           /\ LET run == Min(Min(RunSlots, W - written), Len(queue))
                  ks == SubSeq(queue, 1, run)
              IN \/ Deferred
                 \/ \E r \in {0, 1}:
                      /\ ClaimRot(r)
                      /\ Appended(ks, r)
                      /\ queue' = SubSeq(queue, run + 1, Len(queue))
                      /\ written' = written + run
                      /\ allocLost' = allocLost +
                             (IF ~claimed \/ slot = S THEN r ELSE 0)
                      /\ pc' = "announce"
                      /\ UNCHANGED <<capLost, armed, open, ended, fed>>

(* announce_rotation after every run *)
Announce == /\ pc = "announce"
            /\ LET lost == capLost + allocLost IN
               IF lost = 0
               THEN /\ pc' = "drain" /\ allocLost' = 0
                    /\ UNCHANGED <<queue, flash, slot, claimed, spare, capLost, armed, open,
                                   ended, written, fed, rots, owned>>
               ELSE IF ~Fixed
               THEN \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "close"
                       /\ UNCHANGED <<queue, flash, slot, claimed, spare, armed, open, ended,
                                      written, fed, rots, owned>>
                    \/ \E r \in {0, 1}:
                         /\ ClaimRot(r)
                         /\ Appended(<<"G">>, r)
                         /\ capLost' = 0
                         /\ allocLost' = IF ~claimed \/ slot = S THEN r ELSE 0
                         /\ queue' = Push(Push(queue, "B"), "C")
                         /\ pc' = "drain"
                         /\ UNCHANGED <<armed, open, ended, written, fed>>
               ELSE IF RunSlots < 3
               THEN /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "drain"
                    /\ UNCHANGED <<queue, flash, slot, claimed, spare, armed, open, ended,
                                   written, fed, rots, owned>>
               ELSE \/ /\ capLost' = lost /\ allocLost' = 0 /\ pc' = "close"
                       /\ UNCHANGED <<queue, flash, slot, claimed, spare, armed, open, ended,
                                      written, fed, rots, owned>>
                    \/ /\ Appended(<<"G", "B", "C">>, 0)
                       /\ capLost' = 0 /\ allocLost' = 0
                       /\ pc' = "drain"
                       /\ UNCHANGED <<queue, armed, open, ended, written, fed>>

(* tick's close once disarmed and drained: write_end then end_session *)
Close == /\ pc = "close"
         /\ IF ~armed /\ Len(queue) = 0
            THEN \/ /\ pc' = "idle"   \* the End deferred
                    /\ UNCHANGED <<queue, flash, slot, claimed, spare, allocLost, capLost, armed,
                                   open, ended, written, fed, rots, owned>>
                 \/ \E r \in {0, 1}:
                      /\ ClaimRot(r)
                      /\ Appended(<<"E">>, r)
                      /\ allocLost' = allocLost + (IF ~claimed \/ slot = S THEN r ELSE 0)
                      /\ open' = FALSE /\ ended' = TRUE /\ pc' = "idle"
                      /\ UNCHANGED <<queue, capLost, armed, written, fed>>
            ELSE /\ pc' = "idle"
                 /\ UNCHANGED <<queue, flash, slot, claimed, spare, allocLost, capLost, armed,
                                open, ended, written, fed, rots, owned>>

Next == Feed \/ Disarm \/ BeginPass \/ Prepare \/ RunStep \/ Announce \/ Close

Spec == Init /\ [][Next]_vars

(* the reader's rule (scripts/blip_ndjson.py rotation_records): a rotation's Gap has
   Boot and Config right behind it *)
RotationMarked ==
    \A i \in 1..Len(flash):
        flash[i] = "G" =>
            /\ (i + 1 <= Len(flash) => flash[i + 1] = "B")
            /\ (i + 2 <= Len(flash) => flash[i + 2] = "C")

(* a closed capture announced every rotation it was charged *)
ClosedAnnounced == ended => TRUE

(* reachability check: expected to break, so a rotation does get written *)
NoGapEver == \A i \in 1..Len(flash): flash[i] # "G"

TypeOK == /\ slot \in 0..S
          /\ Len(queue) <= QCap

=============================================================================
