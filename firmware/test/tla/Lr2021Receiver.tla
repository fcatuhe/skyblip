--------------------------- MODULE Lr2021Receiver ---------------------------
(***************************************************************************)
(* Bravo's 1090 MHz receiver as it recovers: the LR2021 driver's implicit  *)
(* state machine in hardware/parts/lr2021/lr2021.cpp, driven by the Zephyr *)
(* thread of hardware/platform/zephyr/adsb_receiver.h, against a part and  *)
(* a sky that misbehave.                                                   *)
(*                                                                         *)
(* One Wake is one second of the thread: poll() reads a status and hands   *)
(* up what the FIFO holds, the screen counts the sound frames, service()   *)
(* acts on the counts, and the probe reads the reset source. The part can  *)
(* brown out, fall back to standby on its own, lose its setup without a    *)
(* reset, or hold a FIFO shifted in a way the framing law missed, and the  *)
(* SPI bus can fail a transfer. A part on a lost setup hands up noise or   *)
(* nothing. The sky is quiet, noise, or traffic with noise.                *)
(*                                                                         *)
(* Rules names the recovery rules the code runs:                           *)
(*   "mode"     a part read out of Rx for LossTicks is re-armed (#623)     *)
(*   "watchdog" UnsoundTicks of frames with no sound one bring it up (#623)*)
(*   "ladder"   a re-arm due while no sound frame came since the last one  *)
(*              is a bring-up instead, as ADSBee re-arms twice and then    *)
(*              reconfigures                                               *)
(* The silence re-arm, the probe's reset source and the fault reset after  *)
(* a failed transfer run in every configuration, as on main.               *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS Rules, Faults, LossTicks, SilenceTicks, UnsoundTicks, MaxDeafTicks

ChipModes == {"standby", "rx"}
Airs == {"quiet", "noise", "traffic"}

VARIABLES c, d, faults, deaf, idle

vars == <<c, d, faults, deaf, idle>>

Fresh == [mode |-> "rx", setup |-> "good", framed |-> TRUE, resetFlag |-> FALSE]

(* start_receive(): the SetRx frame's own status predates the command, so Rx is presumed *)
Receiving(t) == [t EXCEPT !.receiving = TRUE, !.outOfRx = 0, !.silence = 0]

Init ==
    /\ c = Fresh
    /\ d = Receiving([owed |-> FALSE, receiving |-> TRUE, outOfRx |-> 0, silence |-> 0,
                      unsound |-> 0, unproven |-> FALSE])
    /\ faults = 0
    /\ deaf = 0
    /\ idle = 0

Hearing == c.mode = "rx" /\ c.setup = "good" /\ c.framed

(* rearm(): standby, ClearRxFifo, SetRx on whatever setup the part holds *)
Rearmed(chip) == [chip EXCEPT !.mode = "rx", !.framed = TRUE]

(* reinitialise(): NRESET, the whole bring-up, GetStatus clears the reset source, SetRx *)
BroughtUp == Fresh

(* What the FIFO hands up this second, given what is on the air *)
Heard(chip, air, lostHears) ==
    IF chip.mode # "rx" \/ air = "quiet" THEN "none"
    ELSE IF chip.setup = "lost" THEN lostHears
    ELSE IF ~chip.framed THEN "noise"
    ELSE IF air = "traffic" THEN "sound"
    ELSE "noise"

Capped(n, ceiling) == IF n < ceiling THEN n + 1 ELSE ceiling

Wake ==
    \E air \in Airs, lostHears \in {"noise", "none"} :
        LET heard == Heard(c, air, lostHears)
            (* poll(): each read's status says whether the part is in Rx; a frame zeroes the silence *)
            polled == [d EXCEPT !.receiving = (c.mode = "rx"),
                                !.silence = IF heard = "none" THEN Capped(d.silence, SilenceTicks)
                                            ELSE 0,
                                !.unsound = CASE heard = "sound" -> 0
                                              [] heard = "noise" -> Capped(d.unsound, UnsoundTicks)
                                              [] OTHER -> d.unsound,
                                !.unproven = IF heard = "sound" THEN FALSE ELSE d.unproven,
                                !.outOfRx = IF c.mode = "rx" THEN 0
                                            ELSE Capped(d.outOfRx, LossTicks)]
            (* the probe reads a reset source the bring-up did not clear, and owes a reset *)
            owed == polled.owed \/ c.resetFlag
            bringUp == owed
                       \/ ("watchdog" \in Rules /\ polled.unsound >= UnsoundTicks)
            rearmDue == polled.silence >= SilenceTicks
                        \/ ("mode" \in Rules /\ polled.outOfRx >= LossTicks)
            ladder == "ladder" \in Rules /\ polled.unproven
        IN
        \/ /\ bringUp \/ (rearmDue /\ ladder)
           /\ c' = BroughtUp
           /\ d' = Receiving([polled EXCEPT !.owed = FALSE, !.unsound = 0, !.unproven = FALSE])
        \/ /\ ~bringUp /\ rearmDue /\ ~ladder
           /\ c' = Rearmed(c)
           /\ d' = Receiving([polled EXCEPT !.unproven = TRUE])
        \/ /\ ~bringUp /\ ~rearmDue
           /\ c' = c
           /\ d' = polled

Tick ==
    /\ Wake
    /\ faults' = faults
    /\ deaf' = IF c'.mode = "rx" /\ c'.setup = "good" /\ c'.framed THEN 0
               ELSE Capped(deaf, MaxDeafTicks + 1)
    /\ idle' = IF c'.mode = "rx" THEN 0 ELSE Capped(idle, LossTicks + 1)

(* What the part, the FIFO and the bus can do between two wakes *)
Fault ==
    /\ faults < Faults
    /\ faults' = faults + 1
    /\ deaf' = deaf
    /\ idle' = idle
    /\ \/ c' = [c EXCEPT !.mode = "standby", !.setup = "lost", !.framed = TRUE,
                         !.resetFlag = TRUE] /\ d' = d
       \/ c' = [c EXCEPT !.mode = "standby"] /\ d' = d
       \/ c' = [c EXCEPT !.setup = "lost"] /\ d' = d
       \/ c' = [c EXCEPT !.framed = FALSE] /\ d' = d
       \/ c' = c /\ d' = [d EXCEPT !.owed = TRUE]

Next == Tick \/ Fault

Spec == Init /\ [][Next]_vars /\ WF_vars(Tick)

(***************************************************************************)
(* What must hold                                                          *)
(***************************************************************************)
TypeOK ==
    /\ c.mode \in ChipModes /\ c.setup \in {"good", "lost"}
    /\ c.framed \in BOOLEAN /\ c.resetFlag \in BOOLEAN
    /\ d.silence \in 0..SilenceTicks /\ d.unsound \in 0..UnsoundTicks
    /\ d.outOfRx \in 0..LossTicks /\ deaf \in 0..(MaxDeafTicks + 1)
    /\ idle \in 0..(LossTicks + 1)

(* No fault leaves the receiver deaf for more than MaxDeafTicks seconds *)
DeafBounded == deaf <= MaxDeafTicks

(* A part that left Rx is back in it within LossTicks seconds, not at the silence ceiling *)
StandbyBounded == idle <= LossTicks

(* Once the faults stop, the part hears again and keeps hearing *)
HearsAgain == <>[]Hearing
=============================================================================
