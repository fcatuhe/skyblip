--------------------------- MODULE Lr2021Receiver ---------------------------
EXTENDS Naturals

CONSTANTS Rules, Faults, LossTicks, SilenceTicks, UnsoundTicks, MaxDeafTicks

ChipModes == {"standby", "rx"}
Airs == {"quiet", "noise", "traffic"}

VARIABLES c, d, faults, deaf, idle

vars == <<c, d, faults, deaf, idle>>

Fresh == [mode |-> "rx", setup |-> "good", framed |-> TRUE, resetFlag |-> FALSE]

Receiving(t) == [t EXCEPT !.receiving = TRUE, !.outOfRx = 0, !.silence = 0]

Init ==
    /\ c = Fresh
    /\ d = Receiving([owed |-> FALSE, receiving |-> TRUE, outOfRx |-> 0, silence |-> 0,
                      unsound |-> 0, unproven |-> FALSE])
    /\ faults = 0
    /\ deaf = 0
    /\ idle = 0

Hearing == c.mode = "rx" /\ c.setup = "good" /\ c.framed

Rearmed(chip) == [chip EXCEPT !.mode = "rx", !.framed = TRUE]

BroughtUp == Fresh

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
                        polled == [d EXCEPT !.receiving = (c.mode = "rx"),
                                !.silence = IF heard = "none" THEN Capped(d.silence, SilenceTicks)
                                            ELSE 0,
                                !.unsound = CASE heard = "sound" -> 0
                                              [] heard = "noise" -> Capped(d.unsound, UnsoundTicks)
                                              [] OTHER -> d.unsound,
                                !.unproven = IF heard = "sound" THEN FALSE ELSE d.unproven,
                                !.outOfRx = IF c.mode = "rx" THEN 0
                                            ELSE Capped(d.outOfRx, LossTicks)]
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

TypeOK ==
    /\ c.mode \in ChipModes /\ c.setup \in {"good", "lost"}
    /\ c.framed \in BOOLEAN /\ c.resetFlag \in BOOLEAN
    /\ d.silence \in 0..SilenceTicks /\ d.unsound \in 0..UnsoundTicks
    /\ d.outOfRx \in 0..LossTicks /\ deaf \in 0..(MaxDeafTicks + 1)
    /\ idle \in 0..(LossTicks + 1)

DeafBounded == deaf <= MaxDeafTicks

StandbyBounded == idle <= LossTicks

HearsAgain == <>[]Hearing
=============================================================================
