---------------------------- MODULE InstallPark ----------------------------
(* Shell shutdown for Install with ScreenService park_for_install, settle_park
   and Ssd1681 panel busy / deep sleep:
     products/common/shell.h (wind_down, drive_shutdown, install_once_parked)
     core/power/shutdown.cpp (ShutdownSequencer, ButtonRelease)
     products/skyblip_go/services/screen_park.cpp (park, settle_park, sleep_panel)
     hardware/parts/ssd1681/ssd1681.cpp (ready, present, paint_black, power_off) *)
EXTENDS Naturals

CONSTANTS WaitGlassOnInstall

VARIABLES
  phase,      \* ShutdownPhase: "Parking", "AwaitRelease", "Off"
  parkT,      \* kParkSettleMs timer: "fresh" | "old"
  relT,       \* kReleaseSettleMs timer: "none" | "fresh" | "old"
  released,   \* ShutdownSequencer::released_
  btn,        \* platform_.button_down()
  presses,    \* bound on button re-presses during park
  mayPresent, \* ScreenService::may_present_park_frame()
  parkStep,   \* ScreenService::park_: "Wipe", "Frame", "Sleep", "None"
  panelBusy,  \* Ssd1681::refreshing_ (in-flight refresh before or during park)
  glass,      \* on the e-paper glass: "old", "black", "parked"
  asleep,     \* Ssd1681::asleep_ (deep sleep entered, HV rails off)
  rebooted,   \* config_link_.install() called
  badReboot   \* rebooted before panel slept or before a presentable park frame drew

vars == <<phase, parkT, relT, released, btn, presses, mayPresent, parkStep,
          panelBusy, glass, asleep, rebooted, badReboot>>

Init ==
  /\ phase = "Parking"
  /\ parkT = "fresh"
  /\ relT = "none"
  /\ released = FALSE
  /\ btn \in {FALSE, TRUE}
  /\ presses = 0
  /\ mayPresent \in {FALSE, TRUE}
  /\ parkStep = IF mayPresent THEN "Wipe" ELSE "Sleep"
  /\ panelBusy \in {FALSE, TRUE}
  /\ glass = "old"
  /\ asleep = FALSE
  /\ rebooted = FALSE
  /\ badReboot = FALSE

\* Panel finishes an in-flight refresh (or hits kBusyTimeoutMs and recovers)
PanelReady ==
  /\ ~rebooted /\ panelBusy
  /\ panelBusy' = FALSE
  /\ UNCHANGED <<phase, parkT, relT, released, btn, presses, mayPresent,
                 parkStep, glass, asleep, rebooted, badReboot>>

PressBtn ==
  /\ ~rebooted /\ ~btn /\ presses < 1
  /\ btn' = TRUE /\ presses' = presses + 1
  /\ UNCHANGED <<phase, parkT, relT, released, mayPresent, parkStep,
                 panelBusy, glass, asleep, rebooted, badReboot>>

ReleaseBtn ==
  /\ ~rebooted /\ btn
  /\ btn' = FALSE
  /\ UNCHANGED <<phase, parkT, relT, released, presses, mayPresent, parkStep,
                 panelBusy, glass, asleep, rebooted, badReboot>>

ParkSettleElapse ==
  /\ ~rebooted /\ parkT = "fresh"
  /\ parkT' = "old"
  /\ UNCHANGED <<phase, relT, released, btn, presses, mayPresent, parkStep,
                 panelBusy, glass, asleep, rebooted, badReboot>>

RelSettleElapse ==
  /\ ~rebooted /\ relT = "fresh"
  /\ relT' = "old"
  /\ UNCHANGED <<phase, parkT, released, btn, presses, mayPresent, parkStep,
                 panelBusy, glass, asleep, rebooted, badReboot>>

\* One pass of Shell::wind_down:
\*   shutdown_.tick -> drive_shutdown -> settle_glass -> install_once_parked
WindDown ==
  /\ ~rebooted
  /\ LET
       phase1 == CASE phase = "Parking" /\ parkT = "old" -> "AwaitRelease"
                   [] phase = "AwaitRelease" /\ ~btn /\ relT = "old" -> "Off"
                   [] OTHER -> phase
       relT1 == IF phase \in {"AwaitRelease", "Off"} THEN
                  IF btn THEN "none"
                  ELSE IF relT = "none" THEN "fresh" ELSE relT
                ELSE relT
       released1 == IF phase \in {"AwaitRelease", "Off"} THEN (~btn /\ relT1 = "old") ELSE released
       \* As-was drive_shutdown called install() as soon as phase entered Off,
       \* before settle_glass ran and without checking glass_parking()
       earlyInstall == ~WaitGlassOnInstall /\ phase1 = "Off" /\ phase # "Off"
       canStep == ~earlyInstall /\ parkStep # "None" /\ ~panelBusy
       parkStep2 == IF ~canStep THEN parkStep
                    ELSE CASE parkStep = "Wipe" -> "Frame"
                           [] parkStep = "Frame" -> "Sleep"
                           [] parkStep = "Sleep" -> "None"
       panelBusy2 == IF canStep /\ parkStep \in {"Wipe", "Frame"} THEN TRUE ELSE panelBusy
       glass2 == IF ~canStep THEN glass
                 ELSE CASE parkStep = "Wipe" -> "black"
                        [] parkStep = "Frame" -> "parked"
                        [] OTHER -> glass
       asleep2 == IF canStep /\ parkStep = "Sleep" THEN TRUE ELSE asleep
       lateReboot == ~earlyInstall /\ phase1 = "Off" /\ released1 /\ parkStep2 = "None"
       didReboot == earlyInstall \/ lateReboot
       glassBad == (mayPresent /\ glass2 # "parked") \/ ~asleep2 \/ panelBusy2
     IN
     /\ phase' = phase1
     /\ relT' = relT1
     /\ released' = released1
     /\ parkStep' = parkStep2
     /\ panelBusy' = panelBusy2
     /\ glass' = glass2
     /\ asleep' = asleep2
     /\ rebooted' = didReboot
     /\ badReboot' = (badReboot \/ (didReboot /\ glassBad))
  /\ UNCHANGED <<parkT, btn, presses, mayPresent>>

Next == PanelReady \/ PressBtn \/ ReleaseBtn \/ ParkSettleElapse \/ RelSettleElapse \/ WindDown

Spec == Init /\ [][Next]_vars
        /\ WF_vars(PanelReady) /\ WF_vars(ReleaseBtn)
        /\ WF_vars(ParkSettleElapse) /\ WF_vars(RelSettleElapse) /\ WF_vars(WindDown)

TypeOK ==
  /\ phase \in {"Parking", "AwaitRelease", "Off"}
  /\ parkStep \in {"Wipe", "Frame", "Sleep", "None"}
  /\ glass \in {"old", "black", "parked"}

GlassParkedBeforeReboot == ~badReboot
EventuallyReboots == <>(rebooted)
=============================================================================
