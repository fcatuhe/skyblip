-------------------------- MODULE LevelAttribution --------------------------
(***************************************************************************)
(* parts::Lr2021, hardware/parts/lr2021/lr2021.cpp: which frame a level    *)
(* belongs to. The part keeps one packet status, the last packet it        *)
(* closed, and counts its packets. A wake reads the count, the status and  *)
(* the count again, each in its own SPI transaction, while packets keep    *)
(* landing. Then it reads at most Room frames a poll.                      *)
(*                                                                         *)
(* A level is handed up on the newest frame of a read only. The property   *)
(* says that level is that frame's own: the mode_s capture records it as   *)
(* the frame's, so a level on another frame is a wrong measurement.        *)
(*                                                                         *)
(* Order says how the part closes a packet: status and count in one step,  *)
(* or one before the other, or a reception that updates the status and     *)
(* counts no packet. The datasheet says only that both are updated at the  *)
(* end of a reception (DS 16.3.7).                                         *)
(***************************************************************************)
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS Packets, Room, Rules, Order

Min(a, b) == IF a < b THEN a ELSE b

VARIABLES fifo, counted, status, next, half, atClear, sinceClear,
          pc, before, read, waiting, newestValid, handed

vars == <<fifo, counted, status, next, half, atClear, sinceClear,
          pc, before, read, waiting, newestValid, handed>>

Init ==
    /\ fifo = <<>>
    /\ counted = 0
    /\ status = 0
    /\ next = 1
    /\ half = "none"
    /\ atClear = 0
    /\ sinceClear = 0
    /\ pc = "wake"
    /\ before = 0
    /\ read = 0
    /\ waiting = 0
    /\ newestValid = FALSE
    /\ handed = {}

Driver == <<pc, before, read, waiting, newestValid, handed, atClear, sinceClear>>

(* The part closes a packet: its bytes are in the FIFO, its status and count are updated *)
Counted == /\ fifo' = Append(fifo, next)
           /\ counted' = counted + 1

Land ==
    /\ next <= Packets
    /\ \/ /\ Order \in {"together", "uncounted"}
          /\ Counted
          /\ status' = next
          /\ next' = next + 1
          /\ UNCHANGED half
       \/ /\ Order = "status_first" /\ half = "none"
          /\ status' = next
          /\ half' = "status"
          /\ UNCHANGED <<fifo, counted, next>>
       \/ /\ Order = "status_first" /\ half = "status"
          /\ Counted
          /\ half' = "none"
          /\ next' = next + 1
          /\ UNCHANGED status
       \/ /\ Order = "count_first" /\ half = "none"
          /\ Counted
          /\ half' = "count"
          /\ UNCHANGED <<status, next>>
       \/ /\ Order = "count_first" /\ half = "count"
          /\ status' = next
          /\ half' = "none"
          /\ next' = next + 1
          /\ UNCHANGED <<fifo, counted>>
       \/ /\ Order = "uncounted"
          /\ status' = next
          /\ next' = next + 1
          /\ UNCHANGED <<fifo, counted, half>>
    /\ UNCHANGED Driver

Unread(count) == count - atClear - sinceClear

(* poll() with nothing waiting: take_snapshot() reads the count first *)
Wake ==
    /\ pc = "wake"
    /\ IF waiting > 0
       THEN /\ pc' = "poll"
            /\ UNCHANGED before
       ELSE /\ before' = counted
            /\ pc' = IF Unread(counted) = 0 THEN "wake" ELSE "status"
    /\ UNCHANGED <<fifo, counted, status, next, half, atClear, sinceClear, read, waiting,
                   newestValid, handed>>

(* GetOokPacketStatus *)
Status ==
    /\ pc = "status"
    /\ read' = status
    /\ pc' = "after"
    /\ UNCHANGED <<fifo, counted, status, next, half, atClear, sinceClear, before, waiting,
                   newestValid, handed>>

(* GetOokRxStats again: the level is the newest's only if no packet closed meanwhile *)
After ==
    /\ pc = "after"
    /\ newestValid' = IF "recount" \in Rules THEN before = counted ELSE TRUE
    /\ waiting' = Unread(before)
    /\ pc' = "poll"
    /\ UNCHANGED <<fifo, counted, status, next, half, atClear, sinceClear, before, read, handed>>

(* An overflow found by the snapshot: restart_receive() empties the FIFO, keeps the stale status *)
Overflow ==
    /\ pc = "after"
    /\ fifo' = <<>>
    /\ atClear' = counted
    /\ sinceClear' = 0
    /\ waiting' = 0
    /\ pc' = "wake"
    /\ UNCHANGED <<counted, status, next, half, before, read, newestValid, handed>>

(* read_frames(): one transfer of up to Room frames, the level on the last one if it is the newest *)
Poll ==
    /\ pc = "poll"
    /\ LET n == Min(waiting, Room)
           newest == IF "newest" \in Rules THEN waiting = n ELSE TRUE
           last == fifo[n]
       IN /\ handed' = IF newest /\ newestValid THEN handed \cup {<<last, read>>} ELSE handed
          /\ fifo' = SubSeq(fifo, n + 1, Len(fifo))
          /\ waiting' = waiting - n
          /\ sinceClear' = sinceClear + n
    /\ pc' = "wake"
    /\ UNCHANGED <<counted, status, next, half, atClear, before, read, newestValid>>

Next == Land \/ Wake \/ Status \/ After \/ Overflow \/ Poll

Spec == Init /\ [][Next]_vars

(* Every level handed up is the packet status of the frame it rides on *)
LevelIsItsFrames == \A pair \in handed : pair[1] = pair[2]

(* The frames waiting are in the FIFO, oldest first *)
WaitingIsRead == waiting <= Len(fifo)

TypeOK ==
    /\ counted \in 0..Packets
    /\ Len(fifo) <= Packets
    /\ Unread(counted) = Len(fifo)
    /\ handed \subseteq (1..Packets) \X (0..Packets)

=============================================================================
