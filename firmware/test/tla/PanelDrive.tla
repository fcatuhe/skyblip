---------------------------- MODULE PanelDrive ----------------------------
(* Go e-paper panel drive and analog rail management across
   products/skyblip_go/services/screen.cpp (ScreenService::tick, rest_rails,
   wipe_glass) and hardware/parts/ssd1681/ssd1681.cpp (present, paint_black,
   rest, ready):
   - Standard vs Held (powered) panel drive, changeable at any time over the link
   - Resting the analog rails after kRailsHoldMs (5 s) in Held mode or at once
     when Standard mode finds rails up outside a wipe
   - Keeping rails up between paint_black (Change::Wiped) and the page frame
     drawn right behind it
   - Re-inking a panel that fades unpowered (CA FE) whenever rails come back up
   - Thermal hold (!refresh_allowed). *)
EXTENDS Naturals

CONSTANTS FixRest, FadesUnpowered, MaxEvents

Drives == {"Standard", "Held"}
Changes == {"None", "Asked", "Wiped"}

VARIABLES
  drive,          \* settings_.panel_drive: "Standard" or "Held"
  driverDrive,    \* Ssd1681::drive_ (updated in ScreenService::present)
  presentedOnce,  \* ScreenService::presented_once_
  panelWaiting,   \* ScreenService::panel_waiting_
  change,         \* ScreenService::change_
  dirty,          \* ScreenService::dirty_
  holdT,          \* "fresh" (< 5 s since last_present_ms_) or "old" (>= 5 s)
  thermalHold,    \* thermal() == Thermal::Hold
  glassKnown,     \* Ssd1681::glass_known_
  refreshing,     \* Ssd1681::refreshing_
  railsUp,        \* Ssd1681::rails_up_ and physical chip rails_on
  faded,          \* CA FE panel: static ink faded while rails were down
  events          \* bound on external events

vars == <<drive, driverDrive, presentedOnce, panelWaiting, change, dirty,
          holdT, thermalHold, glassKnown, refreshing, railsUp, faded, events>>

Init ==
  /\ drive \in Drives
  /\ driverDrive = "Standard"
  /\ presentedOnce = FALSE
  /\ panelWaiting = FALSE
  /\ change = "Asked"
  /\ dirty = TRUE
  /\ holdT = "fresh"
  /\ thermalHold = FALSE
  /\ glassKnown = FALSE
  /\ refreshing = FALSE
  /\ railsUp = FALSE
  /\ faded = FALSE
  /\ events = 0

SwitchDrive ==
  /\ events < MaxEvents
  /\ drive' = IF drive = "Held" THEN "Standard" ELSE "Held"
  /\ events' = events + 1
  /\ UNCHANGED <<driverDrive, presentedOnce, panelWaiting, change, dirty,
                 holdT, thermalHold, glassKnown, refreshing, railsUp, faded>>

PageChange ==
  /\ events < MaxEvents
  /\ dirty' = TRUE
  /\ change' = IF change = "Wiped" THEN "Wiped" ELSE "Asked"
  /\ events' = events + 1
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, holdT,
                 thermalHold, glassKnown, refreshing, railsUp, faded>>

ContentChange ==
  /\ events < MaxEvents
  /\ ~dirty
  /\ dirty' = TRUE
  /\ events' = events + 1
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, change,
                 holdT, thermalHold, glassKnown, refreshing, railsUp, faded>>

ToggleThermal ==
  /\ events < MaxEvents
  /\ thermalHold' = ~thermalHold
  /\ events' = events + 1
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, change,
                 dirty, holdT, glassKnown, refreshing, railsUp, faded>>

PanelFinish ==
  /\ refreshing
  /\ refreshing' = FALSE
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, change, dirty,
                 holdT, thermalHold, glassKnown, railsUp, faded, events>>

ElapseHold ==
  /\ presentedOnce /\ holdT = "fresh"
  /\ holdT' = "old"
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, change, dirty,
                 thermalHold, glassKnown, refreshing, railsUp, faded, events>>

PanelFade ==
  /\ FadesUnpowered /\ ~railsUp /\ ~refreshing /\ glassKnown /\ ~faded
  /\ faded' = TRUE
  /\ UNCHANGED <<drive, driverDrive, presentedOnce, panelWaiting, change, dirty,
                 holdT, thermalHold, glassKnown, refreshing, railsUp, events>>

Tick ==
  LET
    ready1 == ~refreshing
    pw1 == IF panelWaiting THEN ~ready1 ELSE panelWaiting
    canRest == IF FixRest
               THEN presentedOnce /\ change # "Wiped" /\ ready1 /\ railsUp /\
                    (drive = "Standard" \/ holdT = "old")
               ELSE drive = "Held" /\ presentedOnce /\ holdT = "old" /\ ready1 /\ railsUp
    rails2 == IF canRest THEN FALSE ELSE railsUp
    ref2 == IF canRest THEN TRUE ELSE refreshing
    pw2 == IF canRest THEN TRUE ELSE pw1
    blocked == change # "Wiped" /\ thermalHold
    ready2 == ~ref2
    canDraw == ~blocked /\ dirty /\ ready2
  IN
  IF ~canDraw THEN
    /\ panelWaiting' = IF blocked THEN ~ready2 ELSE pw2
    /\ railsUp' = rails2
    /\ refreshing' = ref2
    /\ UNCHANGED <<drive, driverDrive, presentedOnce, change, dirty, holdT,
                   thermalHold, glassKnown, faded, events>>
  ELSE IF change = "Asked" THEN
    /\ panelWaiting' = TRUE
    /\ railsUp' = TRUE
    /\ refreshing' = TRUE
    /\ glassKnown' = TRUE
    /\ presentedOnce' = TRUE
    /\ holdT' = "fresh"
    /\ dirty' = TRUE
    /\ change' = "Wiped"
    /\ faded' = FALSE
    /\ UNCHANGED <<drive, driverDrive, thermalHold, events>>
  ELSE
    LET full == ~glassKnown
        reink == ~full /\ FadesUnpowered /\ ~rails2
        newRails == IF full THEN FALSE ELSE (drive = "Held")
    IN
    /\ driverDrive' = drive
    /\ panelWaiting' = TRUE
    /\ railsUp' = newRails
    /\ refreshing' = TRUE
    /\ glassKnown' = TRUE
    /\ presentedOnce' = TRUE
    /\ holdT' = "fresh"
    /\ dirty' = FALSE
    /\ change' = "None"
    /\ faded' = IF full \/ reink \/ change = "Wiped" THEN FALSE ELSE faded
    /\ UNCHANGED <<drive, thermalHold, events>>

Next ==
  \/ SwitchDrive \/ PageChange \/ ContentChange \/ ToggleThermal
  \/ PanelFinish \/ ElapseHold \/ PanelFade \/ Tick

Spec == Init /\ [][Next]_vars /\ WF_vars(PanelFinish) /\ WF_vars(ElapseHold) /\ WF_vars(Tick)

WipeKeepsRails == (change = "Wiped") => railsUp

RailsEventuallyRest ==
  (railsUp /\ ~dirty /\ change = "None") ~> (~railsUp \/ dirty \/ change # "None")

StandardModeRests ==
  (drive = "Standard" /\ railsUp /\ ~dirty /\ change = "None")
    ~> (~railsUp \/ drive # "Standard" \/ dirty \/ change # "None")

=============================================================================
