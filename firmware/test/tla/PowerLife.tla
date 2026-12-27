---------------------------- MODULE PowerLife ----------------------------
(* The power lifecycle of a Go (T-Echo Plus) or a Bravo (MeshTracker X1),
   across boots: core/power/wake.cpp boot_path, retained Underway,
   products/common/shell.h (serve, wind_down, watch_cable, drive_shutdown,
   cable_returned, charges_on_cable), core/power/shutdown.cpp
   (ShutdownSequencer, ButtonRelease), core/power/cable.cpp (CableWatch),
   core/power/charge_path.cpp (ChargePath, restart_on_system_off),
   products/common/main_loop.h and hardware/platform/zephyr/power_down.h
   (system_off, restart).
   One main-loop pass is atomic, and system_off's power-down walk is its own
   mode so a cable edge can land during it. Timers are none/fresh/old, and
   Elapse ages every fresh timer. The cell is never flat at boot. *)
EXTENDS Naturals, TLC

CONSTANTS Prod,        \* "Go" or "Bravo"
          Sw,          \* "Button" or "Cable"
          MaxEnv,      \* bound on cable, button and charger edges
          MaxFault,    \* bound on watchdog resets
          MaxReq,      \* bound on link power-off and low-battery requests
          UnconfirmedImage,
          SampleLag,   \* the battery sample may lag the cable by a pass
          ArmAtBoot,   \* a cable at boot arms the cable-gone watch
          FixSystemOff, \* clear stale USBDETECTED and restart cable mode into Running
          AllowRecovery, \* allow a link-confirmed Recovery request (PowerOffToFinish)
          FixRecoveryWake \* arm the wake button when recovery is armed, even in cable mode

VARIABLES
  mode,      \* "off", "run", "charge", "sleep" (SleepAgain refusal), "walk" (system_off), "recovery"
  underway,  \* retained across resets: "Running", "SwitchingOff", "Charging"
  cable, btn, chg, latch, recoveryArmed,   \* VBUS, button, charger line, USBDETECTED latched, UF2 magic
  \* run: ShutdownSequencer
  phase, reason, parkT, relSeen, relT, released, holding, holdArmed, holdT,
  \* run: Shell
  parkedOffCable, seen, goneT, sample,
  \* charge path
  pressed, cRelSeen, cRelT, settleT, lit,
  \* sleep path
  sRelSeen, sRelT,
  \* bounds and ghosts
  envN, faultN, reqN, pilotOff, cableInRun, bootCause, pullUnseen

vars == <<mode, underway, cable, btn, chg, latch, recoveryArmed, phase, reason,
          parkT, relSeen, relT, released, holding, holdArmed, holdT,
          parkedOffCable, seen, goneT, sample, pressed, cRelSeen, cRelT,
          settleT, lit, sRelSeen, sRelT, envN, faultN, reqN, pilotOff,
          cableInRun, bootCause, pullUnseen>>

runVars == <<phase, reason, parkT, relSeen, relT, released, holding, holdArmed,
             holdT, parkedOffCable, seen, goneT, sample>>
chargeVars == <<pressed, cRelSeen, cRelT, settleT, lit>>
sleepVars == <<sRelSeen, sRelT>>

Charges == Prod = "Bravo"
GoingDown == phase # "Running"
PilotReasons == {"LongPress", "LinkRequest"}

EndsSwitchedOff(r) == r \in {"LongPress", "LowBattery", "LinkRequest", "CableGone", "Recovery"}

ButtonWakes == Prod = "Bravo" \/ Sw = "Button" \/ (FixRecoveryWake /\ recoveryArmed)

\* core/power/wake.cpp boot_path with a cell that can run.
BootPath(cause, b, c) ==
  LET restarted == cause \in {"Watchdog", "Software"}
      offPath == IF Charges /\ c THEN "charge" ELSE "sleep"
  IN IF b THEN "run"
     ELSE IF cause = "Pin" THEN "run"
     ELSE IF restarted THEN
            CASE underway = "Running" -> "run"
              [] underway = "SwitchingOff" -> offPath
              [] underway = "Charging" -> IF Charges THEN "charge" ELSE "sleep"
     ELSE IF cause = "UsbVbus" THEN
            IF Sw = "Cable" THEN "run" ELSE IF Charges THEN "charge" ELSE "sleep"
     ELSE "run"

UnderwayFor(p) == CASE p = "run" -> "Running"
                    [] p = "sleep" -> "SwitchingOff"
                    [] p = "charge" -> "Charging"

FreshRun(b, c, cause) ==
  LET armed == UnconfirmedImage \/ (ArmAtBoot /\ c) IN
  /\ phase' = "Running" /\ reason' = "None" /\ parkT' = "none"
  /\ relSeen' = FALSE /\ relT' = "none" /\ released' = FALSE
  /\ holding' = FALSE /\ holdArmed' = FALSE /\ holdT' = "none"
  /\ parkedOffCable' = FALSE
  /\ seen' = armed
  /\ goneT' = "none" /\ sample' = FALSE

FreshCharge ==
  /\ pressed' = FALSE /\ cRelSeen' = FALSE /\ cRelT' = "none"
  /\ settleT' = "none" /\ lit' = FALSE

FreshSleep == sRelSeen' = FALSE /\ sRelT' = "none"

\* A reset of any kind: the bootloader, then setup().
Boot(cause, b, c) ==
  LET p == BootPath(cause, b, c) IN
  /\ mode' = p
  /\ underway' = UnderwayFor(p)
  /\ latch' = FALSE
  /\ recoveryArmed' = FALSE
  /\ FreshRun(b, c, cause) /\ FreshCharge /\ FreshSleep
  /\ bootCause' = cause
  /\ cableInRun' = (p = "run" /\ c)

\* restart(u): set underway then a software reset.
RestartInto(u) ==
  LET restartedPath == IF btn THEN "run"
                       ELSE CASE u = "Running" -> "run"
                              [] u = "SwitchingOff" -> IF Charges /\ cable THEN "charge" ELSE "sleep"
                              [] u = "Charging" -> IF Charges THEN "charge" ELSE "sleep"
  IN /\ mode' = restartedPath
     /\ underway' = UnderwayFor(restartedPath)
     /\ latch' = FALSE
     /\ recoveryArmed' = FALSE
     /\ FreshRun(btn, cable, "Software") /\ FreshCharge /\ FreshSleep
     /\ bootCause' = "Software"
     /\ cableInRun' = (restartedPath = "run" /\ cable)

----------------------------------------------------------------------------
\* Environment

CablePlug ==
  /\ envN < MaxEnv /\ ~cable
  /\ envN' = envN + 1
  /\ cable' = TRUE
  /\ pilotOff' = IF (Sw = "Cable" /\ ~recoveryArmed /\ mode \in {"off", "walk"}) \/ (mode = "off" /\ (btn \/ recoveryArmed))
                 THEN FALSE ELSE pilotOff
  /\ ~(mode = "run" /\ pullUnseen)
  /\ UNCHANGED pullUnseen
  /\ IF mode = "off"
     THEN IF recoveryArmed
          THEN /\ mode' = "recovery" /\ recoveryArmed' = FALSE /\ latch' = FALSE
               /\ UNCHANGED <<underway, chg, btn, faultN, reqN, bootCause, cableInRun>>
               /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
          ELSE /\ Boot("UsbVbus", btn, TRUE)
               /\ UNCHANGED <<chg, btn, faultN, reqN>>
     ELSE /\ latch' = TRUE
          /\ UNCHANGED <<mode, underway, chg, btn, recoveryArmed, faultN, reqN, bootCause, cableInRun>>
          /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars

CablePull ==
  /\ envN < MaxEnv /\ cable
  /\ envN' = envN + 1
  /\ cable' = FALSE /\ chg' = FALSE
  /\ pullUnseen' = TRUE
  /\ UNCHANGED <<mode, underway, latch, recoveryArmed, btn, faultN, reqN, pilotOff, cableInRun, bootCause>>
  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars

ChargerFlip ==
  /\ envN < MaxEnv /\ cable
  /\ envN' = envN + 1
  /\ chg' = ~chg
  /\ UNCHANGED <<mode, underway, cable, latch, recoveryArmed, btn, faultN, reqN, pilotOff, cableInRun, bootCause, pullUnseen>>
  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars

Press ==
  /\ envN < MaxEnv /\ ~btn
  /\ envN' = envN + 1
  /\ btn' = TRUE
  /\ UNCHANGED pullUnseen
  /\ pilotOff' = IF mode = "off" /\ ButtonWakes THEN FALSE ELSE pilotOff
  /\ IF mode = "off" /\ ButtonWakes
     THEN IF recoveryArmed
          THEN /\ mode' = "recovery" /\ recoveryArmed' = FALSE /\ latch' = FALSE
               /\ UNCHANGED <<underway, cable, chg, faultN, reqN, bootCause, cableInRun>>
               /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
          ELSE /\ Boot("LowPowerWake", TRUE, cable)
               /\ UNCHANGED <<cable, chg, faultN, reqN>>
     ELSE /\ UNCHANGED <<mode, underway, cable, chg, latch, recoveryArmed, faultN, reqN, cableInRun, bootCause>>
          /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars

Release ==
  /\ btn
  /\ btn' = FALSE
  /\ UNCHANGED <<mode, underway, cable, chg, latch, recoveryArmed, envN, faultN, reqN, pilotOff, cableInRun, bootCause, pullUnseen>>
  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars

Fault ==
  /\ faultN < MaxFault /\ mode \in {"run", "charge", "sleep"}
  /\ faultN' = faultN + 1
  /\ Boot("Watchdog", btn, cable)
  /\ pilotOff' = (pilotOff /\ ~btn)
  /\ UNCHANGED <<cable, btn, chg, envN, reqN, pullUnseen>>

Age(t) == IF t = "fresh" THEN "old" ELSE t

Elapse ==
  /\ "fresh" \in {parkT, relT, holdT, goneT, cRelT, settleT, sRelT}
  /\ parkT' = Age(parkT) /\ relT' = Age(relT) /\ holdT' = Age(holdT)
  /\ goneT' = Age(goneT) /\ cRelT' = Age(cRelT) /\ settleT' = Age(settleT)
  /\ sRelT' = Age(sRelT)
  /\ UNCHANGED <<mode, underway, cable, btn, chg, latch, recoveryArmed, phase, reason, relSeen,
                 released, holding, holdArmed, parkedOffCable, seen, sample,
                 pressed, cRelSeen, lit, sRelSeen, envN, faultN, reqN, pilotOff,
                 cableInRun, bootCause, pullUnseen>>

----------------------------------------------------------------------------
\* One pass of the running loop: Shell::serve, Shell::wind_down, then main_loop.

\* ButtonRelease::settled as (seen', timer', result)
Settle(seenV, t, b) ==
  IF b THEN <<FALSE, "none", FALSE>>
  ELSE IF ~seenV THEN <<TRUE, "fresh", FALSE>>
  ELSE <<TRUE, t, t = "old">>

RunPass(newSample, lowBattery, linkOff, recovery) ==
  /\ mode = "run"
  /\ LET
       \* serve, only while Running
       s1 == IF phase = "Running" THEN newSample ELSE sample
       seen1 == IF phase = "Running" /\ s1 THEN TRUE ELSE seen
       watching == phase = "Running" /\ Sw = "Cable"
       goneReset == s1 \/ ~seen1
       goneFire == watching /\ ~goneReset /\ goneT = "old"
       goneT1 == IF ~watching THEN goneT
                 ELSE IF goneReset THEN "none"
                 ELSE IF goneT = "none" THEN "fresh" ELSE goneT
       req1 == IF phase # "Running" THEN "None"
               ELSE IF lowBattery THEN "LowBattery"
               ELSE IF goneFire THEN "CableGone"
               ELSE IF linkOff THEN "LinkRequest"
               ELSE IF recovery THEN "Recovery"
               ELSE "None"
       phase1 == IF req1 # "None" THEN "Parking" ELSE phase
       reason1 == IF req1 # "None" THEN req1 ELSE reason
       parkT1 == IF req1 # "None" THEN "none" ELSE parkT
       relSeen1 == IF req1 # "None" THEN FALSE ELSE relSeen
       relT1 == IF req1 # "None" THEN "none" ELSE relT
       \* wind_down: tick
       longPress == phase1 = "Running" /\ btn /\ holding /\ holdArmed /\ holdT = "old"
       holding2 == IF phase1 = "Running" THEN btn ELSE holding
       holdArmed2 == IF phase1 = "Running" /\ ~btn THEN TRUE ELSE holdArmed
       holdT2 == IF phase1 = "Running" /\ btn /\ ~holding THEN "fresh"
                 ELSE IF phase1 = "Running" /\ ~btn THEN "none" ELSE holdT
       rel == Settle(relSeen1, relT1, btn)
       phase2 == CASE longPress -> "Parking"
                   [] phase1 = "Parking" /\ parkT1 = "old" -> "AwaitRelease"
                   [] phase1 = "AwaitRelease" /\ rel[3] -> "Off"
                   [] OTHER -> phase1
       reason2 == IF longPress THEN "LongPress" ELSE reason1
       parkT2 == IF phase1 = "Parking" /\ parkT1 = "none" THEN "fresh"
                 ELSE IF phase2 = "AwaitRelease" /\ phase1 = "Parking" THEN "none"
                 ELSE parkT1
       relSeen2 == IF longPress THEN FALSE
                   ELSE IF phase1 \in {"AwaitRelease", "Off"} THEN rel[1] ELSE relSeen1
       relT2 == IF longPress THEN "none"
                ELSE IF phase1 \in {"AwaitRelease", "Off"} THEN rel[2] ELSE relT1
       released2 == IF phase1 \in {"AwaitRelease", "Off"} THEN rel[3] ELSE released
       poc2 == parkedOffCable \/ (phase2 # "Running" /\ ~cable)
       \* drive_shutdown at Parking
       uw2 == IF phase2 = "Parking" /\ phase # "Parking" /\ EndsSwitchedOff(reason2)
              THEN "SwitchingOff" ELSE underway
       ready == phase2 = "Off" /\ released2
       recovering == reason2 = "Recovery"
       cableReturned == Sw = "Cable" /\ ~recovering /\ cable /\ (poc2 \/ reason2 = "CableGone")
       chargesOnCable == Charges /\ ~recovering /\ cable
     IN
     /\ pilotOff' = IF ready /\ cableReturned THEN FALSE
                    ELSE (pilotOff \/ ((reason2 \in PilotReasons \/ recovering) /\ reason # reason2))
     /\ pullUnseen' = FALSE
     /\ IF ready
        THEN IF cableReturned THEN RestartInto("Running")
             ELSE IF chargesOnCable THEN RestartInto("Charging")
             ELSE /\ mode' = "walk"
                  /\ latch' = IF FixSystemOff THEN FALSE ELSE latch
                  /\ recoveryArmed' = recovering
                  /\ underway' = uw2
                  /\ UNCHANGED <<bootCause, cableInRun>>
                  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
        ELSE /\ UNCHANGED <<mode, latch, recoveryArmed, bootCause>>
             /\ cableInRun' = (cableInRun \/ s1)
             /\ underway' = uw2
             /\ phase' = phase2 /\ reason' = reason2 /\ parkT' = parkT2
             /\ relSeen' = relSeen2 /\ relT' = relT2 /\ released' = released2
             /\ holding' = holding2 /\ holdArmed' = holdArmed2 /\ holdT' = holdT2
             /\ parkedOffCable' = poc2 /\ seen' = seen1 /\ goneT' = goneT1
             /\ sample' = s1
             /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
  /\ UNCHANGED <<cable, btn, chg, envN, faultN>>

Run ==
  \/ /\ \E ns \in {sample, cable}:
          \/ RunPass(ns, FALSE, FALSE, FALSE) /\ UNCHANGED reqN
          \/ /\ reqN < MaxReq /\ phase = "Running" /\ ~ns /\ ~cable
             /\ RunPass(ns, TRUE, FALSE, FALSE) /\ reqN' = reqN + 1
          \/ /\ reqN < MaxReq /\ phase = "Running"
             /\ RunPass(ns, FALSE, TRUE, FALSE) /\ reqN' = reqN + 1
          \/ /\ AllowRecovery /\ reqN < MaxReq /\ phase = "Running"
             /\ RunPass(ns, FALSE, FALSE, TRUE) /\ reqN' = reqN + 1

\* Bravo::charge, one pass of the charge path.
ChargePass ==
  /\ mode = "charge"
  /\ LET rose == latch
         pressed1 == pressed \/ btn
         rel == Settle(cRelSeen, cRelT, btn)
         restartTimer == chg \/ rose \/ settleT = "none"
         settleT1 == IF restartTimer THEN "fresh" ELSE settleT
     IN
     IF pressed1
     THEN /\ pressed' = TRUE /\ lit' = FALSE
          /\ cRelSeen' = rel[1] /\ cRelT' = rel[2]
          /\ IF rel[3]
             THEN \* wake_from_charge, bring_up
                  /\ mode' = "run" /\ underway' = "Running" /\ pilotOff' = FALSE
                  /\ FreshRun(btn, cable, "ChargeWake") /\ settleT' = settleT
                  /\ cableInRun' = cable
                  /\ latch' = FALSE
             ELSE /\ UNCHANGED <<mode, underway, settleT, cableInRun, pilotOff>>
                  /\ latch' = FALSE
                  /\ UNCHANGED runVars
          /\ UNCHANGED <<bootCause>>
          /\ UNCHANGED sleepVars
     ELSE IF ~cable
     THEN /\ lit' = FALSE
          /\ mode' = "walk" /\ latch' = FALSE
          /\ UNCHANGED <<underway, pressed, cRelSeen, cRelT, settleT, bootCause, cableInRun, pilotOff>>
          /\ UNCHANGED runVars /\ UNCHANGED sleepVars
     ELSE /\ lit' = chg
          /\ latch' = FALSE
          /\ settleT' = settleT1
          /\ IF chg \/ restartTimer \/ settleT1 # "old"
             THEN UNCHANGED <<mode>>
             ELSE mode' = "walk"
          /\ UNCHANGED <<underway, pressed, cRelSeen, cRelT, bootCause, cableInRun, pilotOff>>
          /\ UNCHANGED runVars /\ UNCHANGED sleepVars
  /\ UNCHANGED <<cable, btn, chg, recoveryArmed, envN, faultN, reqN, pullUnseen>>

\* park_refusal on a SleepAgain boot, then system_off.
SleepPass ==
  /\ mode = "sleep"
  /\ LET rel == Settle(sRelSeen, sRelT, btn) IN
     /\ sRelSeen' = rel[1] /\ sRelT' = rel[2]
     /\ IF rel[3]
        THEN /\ mode' = "walk"
             /\ UNCHANGED <<underway, latch, recoveryArmed, bootCause, cableInRun>>
             /\ UNCHANGED runVars /\ UNCHANGED chargeVars
        ELSE /\ UNCHANGED <<mode, underway, latch, recoveryArmed, bootCause, cableInRun>>
             /\ UNCHANGED runVars /\ UNCHANGED chargeVars
  /\ UNCHANGED <<cable, btn, chg, envN, faultN, reqN, pilotOff, pullUnseen>>

\* End of PowerDown::system_off: after power_down(*this), check USBDETECTED before sys_poweroff.
WalkEnd ==
  /\ mode = "walk"
  /\ LET restarting == IF FixSystemOff
                       THEN ~recoveryArmed /\ latch /\ cable /\ (Sw = "Cable" \/ Charges)
                       ELSE ~recoveryArmed /\ Charges /\ latch
     IN
     /\ pilotOff' = IF btn /\ restarting THEN FALSE ELSE pilotOff
     /\ IF FixSystemOff
        THEN IF ~recoveryArmed /\ latch /\ cable
             THEN IF Sw = "Cable" THEN RestartInto("Running")
                  ELSE IF Charges THEN RestartInto("Charging")
                  ELSE /\ mode' = "off" /\ latch' = FALSE
                       /\ UNCHANGED <<underway, recoveryArmed, bootCause, cableInRun>>
                       /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
             ELSE /\ mode' = "off" /\ latch' = FALSE
                  /\ UNCHANGED <<underway, recoveryArmed, bootCause, cableInRun>>
                  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
        ELSE IF ~recoveryArmed /\ Charges /\ latch
             THEN RestartInto("Charging")
             ELSE /\ mode' = "off" /\ latch' = FALSE
                  /\ UNCHANGED <<underway, recoveryArmed, bootCause, cableInRun>>
                  /\ UNCHANGED runVars /\ UNCHANGED chargeVars /\ UNCHANGED sleepVars
  /\ UNCHANGED <<cable, btn, chg, envN, faultN, reqN, pullUnseen>>

----------------------------------------------------------------------------

Init ==
  /\ mode = "off" /\ underway = "Running"
  /\ cable = FALSE /\ btn = FALSE /\ chg = FALSE /\ latch = FALSE /\ recoveryArmed = FALSE
  /\ phase = "Running" /\ reason = "None" /\ parkT = "none" /\ relSeen = FALSE
  /\ relT = "none" /\ released = FALSE /\ holding = FALSE /\ holdArmed = FALSE
  /\ holdT = "none" /\ parkedOffCable = FALSE /\ seen = FALSE /\ goneT = "none"
  /\ sample = FALSE
  /\ pressed = FALSE /\ cRelSeen = FALSE /\ cRelT = "none" /\ settleT = "none"
  /\ lit = FALSE /\ sRelSeen = FALSE /\ sRelT = "none"
  /\ envN = 0 /\ faultN = 0 /\ reqN = 0 /\ pilotOff = TRUE
  /\ cableInRun = FALSE /\ bootCause = "PowerOn" /\ pullUnseen = FALSE

Next ==
  \/ CablePlug \/ CablePull \/ ChargerFlip \/ Press \/ Release \/ Fault
  \/ Elapse \/ Run \/ ChargePass \/ SleepPass \/ WalkEnd

RunFresh == RunPass(cable, FALSE, FALSE, FALSE) /\ UNCHANGED reqN

Spec == Init /\ [][Next]_vars
          /\ WF_vars(Elapse) /\ WF_vars(RunFresh) /\ WF_vars(ChargePass)
          /\ WF_vars(SleepPass) /\ WF_vars(WalkEnd) /\ WF_vars(Release)

----------------------------------------------------------------------------
\* Properties

TypeOK == mode \in {"off", "run", "charge", "sleep", "walk", "recovery"}

\* The unit serves again after the pilot switched it off only once a press or,
\* in cable mode, a cable asks for it.
PilotOffHolds == (mode = "run" /\ phase = "Running") => ~pilotOff

\* Cable mode: with the cable in, a unit is off only because the pilot said so.
CableKeepsOn ==
  (Sw = "Cable" /\ cable /\ mode = "off") => pilotOff

\* Armed recovery displays START next to the button, so the wake button must be armed.
RecoveryButtonWakes ==
  (mode = "off" /\ recoveryArmed) => ButtonWakes

\* Normal cable-mode switch-off on Go keeps the button unarmed so a press does not enter DFU.
NoCableDfuOnOff ==
  (Prod = "Go" /\ Sw = "Cable" /\ mode = "off" /\ ~recoveryArmed) => ~ButtonWakes

\* The lamp is red only on the cable.
LitOnCable == (lit /\ ~cable) ~> (~lit \/ cable)
LitInChargePath == lit => mode = "charge"

\* What a fault resumes is what was under way.
UnderwayTrue ==
  /\ (mode = "run" /\ phase = "Running") => underway = "Running"
  /\ (mode = "charge" /\ ~pressed) => underway = "Charging"

\* Cable mode: a unit that saw its cable during this run switches off once it
\* stays out.
CableGoneEndsRun ==
  (Sw = "Cable" /\ mode = "run" /\ phase = "Running"
     /\ cableInRun /\ ~cable)
    ~> (cable \/ mode # "run" \/ phase # "Running")

\* The charge path ends once the cable is out.
ChargePathEnds == (mode = "charge" /\ ~cable) ~> (mode # "charge" \/ cable)

=============================================================================
