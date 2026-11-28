----------------------------- MODULE ChargeLamp -----------------------------
(***************************************************************************)
(* Bravo's power states on the X1, as products/common/main_loop.h,        *)
(* common::Shell and core/power's boot_path and ChargePath run them: red   *)
(* while a switched-off unit charges, dark and SYSTEM OFF once the charge  *)
(* ends or the cable goes, the lamp left to alarms and status while the    *)
(* unit runs.                                                              *)
(*                                                                         *)
(* The world moves between any two steps: the cable, the charger's status  *)
(* line, the button and a crash. The SoC's steps are fair, the world's are *)
(* not. VBUS rising wakes SYSTEM OFF and nothing else does but the button, *)
(* held as a level wake. A reset clears the GPIOs, SYSTEM OFF keeps them.  *)
(*                                                                         *)
(* RecheckAtOff: the cable is read in the same step that enters SYSTEM     *)
(* OFF, not when the park began. RetainUnderway: power::Underway, kept     *)
(* through a reset, sends a restart back to what was under way.            *)
(* SettleOutlastsCharger: the charge path reads "full" only after the      *)
(* charger had time to assert its line. SettleFromPlug: every VBUS rising  *)
(* restarts that wait. CrashInShutdown lets the unit fault while it parks. *)
(* The code keeps every rule, and each config that drops one shows the     *)
(* counterexample a host test now holds.                                   *)
(***************************************************************************)
EXTENDS Naturals

CONSTANTS CableMode, RecheckAtOff, RetainUnderway, SettleOutlastsCharger, SettleFromPlug,
          CrashInShutdown

Socs == {"Off", "Boot", "Charge", "Run", "Down", "Parked"}
Causes == {"Vbus", "Button", "Restart", "None"}
Leds == {"dark", "red", "status"}
Reasons == {"switchOff", "full", "unplug", "cableGone", "None"}
Underways == {"Running", "SwitchingOff", "Charging"}

VARIABLES
    cable,      \* VBUS present
    started,    \* the charger asserted its line since the cable came
    full,       \* the cell is full
    held,       \* the button is down
    soc,
    cause,      \* why the SoC is booting
    led,
    wanted,     \* the pilot asked for a running unit, or cable mode did
    underway,   \* power::Underway in GPREGRET2, what a restart resumes
    settled,    \* the charge path waited long enough to read "full"
    reason,     \* why the unit is parking
    cableSeen   \* the cable as read when the park began

vars == <<cable, started, full, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

chg == cable /\ started /\ ~full

TypeOK ==
    /\ cable \in BOOLEAN /\ started \in BOOLEAN /\ full \in BOOLEAN /\ held \in BOOLEAN
    /\ soc \in Socs /\ cause \in Causes /\ led \in Leds /\ wanted \in BOOLEAN
    /\ underway \in Underways /\ settled \in BOOLEAN /\ reason \in Reasons
    /\ cableSeen \in BOOLEAN

Init ==
    /\ cable = FALSE /\ started = FALSE /\ full \in BOOLEAN /\ held = FALSE
    /\ soc = "Off" /\ cause = "None" /\ led = "dark" /\ wanted = FALSE
    /\ underway = "Running" /\ settled = FALSE /\ reason = "None" /\ cableSeen = FALSE

-----------------------------------------------------------------------------
(* The world *)

Plug ==
    /\ ~cable
    /\ cable' = TRUE /\ started' = FALSE
    /\ IF soc = "Off"
       THEN soc' = "Boot" /\ cause' = "Vbus"
       ELSE UNCHANGED <<soc, cause>>
    /\ settled' = IF SettleFromPlug /\ soc = "Charge" THEN FALSE ELSE settled
    /\ UNCHANGED <<full, held, led, wanted, underway, reason, cableSeen>>

Unplug ==
    /\ cable
    /\ cable' = FALSE /\ started' = FALSE
    /\ UNCHANGED <<full, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

ChargerStarts ==
    /\ cable /\ ~started
    /\ started' = TRUE
    /\ UNCHANGED <<cable, full, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

ChargeEnds ==
    /\ chg
    /\ full' = TRUE
    /\ UNCHANGED <<cable, started, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

(* A top-up on the cable is out of scope: the cell drains only off it, and *)
(* over hours, never inside a boot or a park                               *)
Drain ==
    /\ ~cable /\ full /\ soc \in {"Off", "Charge", "Run"}
    /\ full' = FALSE
    /\ UNCHANGED <<cable, started, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

(* A press in the charge path boots the unit, as a cable with the button held does *)
Press ==
    /\ ~held
    /\ held' = TRUE
    /\ CASE soc = "Off" ->
              soc' = "Boot" /\ cause' = "Button"
              /\ UNCHANGED <<led, wanted, underway>>
         [] soc = "Charge" ->
              soc' = "Run" /\ led' = "status" /\ wanted' = TRUE /\ underway' = "Running"
              /\ UNCHANGED cause
         [] OTHER -> UNCHANGED <<soc, cause, led, wanted, underway>>
    /\ UNCHANGED <<cable, started, full, settled, reason, cableSeen>>

Release ==
    /\ held
    /\ held' = FALSE
    /\ UNCHANGED <<cable, started, full, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

(* The 2 s hold: the product parks the lamp and begins the switch-off *)
Hold ==
    /\ soc = "Run" /\ held
    /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "switchOff"
    /\ underway' = IF RetainUnderway THEN "SwitchingOff" ELSE underway
    /\ UNCHANGED <<cable, started, full, held, cause, settled, cableSeen>>

Crash ==
    /\ \/ soc \in {"Charge", "Run"}
       \/ CrashInShutdown /\ soc \in {"Down", "Parked"}
    /\ soc' = "Boot" /\ cause' = "Restart" /\ led' = "dark"
    /\ UNCHANGED <<cable, started, full, held, wanted, underway, settled, reason, cableSeen>>

-----------------------------------------------------------------------------
(* The SoC *)

EnterCharge ==
    /\ soc' = "Charge" /\ led' = "dark" /\ settled' = FALSE
    /\ underway' = IF RetainUnderway THEN "Charging" ELSE "Running"

(* power::boot_path: the charge path on a VBUS wake, and a restart resumes underway *)
Boot ==
    /\ soc = "Boot"
    /\ CASE cause = "Restart" /\ underway = "Charging" ->
              EnterCharge /\ UNCHANGED <<wanted, reason, cableSeen>>
         [] cause = "Restart" /\ underway = "SwitchingOff" ->
              soc' = "Parked" /\ reason' = "switchOff" /\ cableSeen' = cable
              /\ UNCHANGED <<led, wanted, underway, settled>>
         [] cause = "Restart" ->
              soc' = "Run" /\ led' = "status"
              /\ UNCHANGED <<wanted, underway, settled, reason, cableSeen>>
         [] cause = "Button" \/ (cause = "Vbus" /\ (held \/ CableMode)) ->
              soc' = "Run" /\ led' = "status" /\ underway' = "Running" /\ wanted' = TRUE
              /\ UNCHANGED <<settled, reason, cableSeen>>
         [] OTHER ->
              EnterCharge /\ UNCHANGED <<wanted, reason, cableSeen>>
    /\ cause' = "None"
    /\ UNCHANGED <<cable, started, full, held>>

ChargeShows ==
    /\ soc = "Charge" /\ chg /\ led # "red"
    /\ led' = "red"
    /\ UNCHANGED <<cable, started, full, held, soc, cause, wanted, underway, settled, reason, cableSeen>>

ChargeSettles ==
    /\ soc = "Charge" /\ ~settled
    /\ SettleOutlastsCharger => (started \/ ~cable)
    /\ settled' = TRUE
    /\ UNCHANGED <<cable, started, full, held, soc, cause, led, wanted, underway, reason, cableSeen>>

ChargeEnd ==
    /\ soc = "Charge"
    /\ ~cable \/ (settled /\ ~chg)
    /\ soc' = "Parked" /\ led' = "dark"
    /\ reason' = IF cable THEN "full" ELSE "unplug"
    /\ cableSeen' = cable
    /\ UNCHANGED <<cable, started, full, held, cause, wanted, underway, settled>>

(* Cable mode: the cable gone for kCableGoneHoldMs runs the switch-off *)
CableGone ==
    /\ CableMode /\ soc = "Run" /\ ~cable
    /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "cableGone"
    /\ underway' = IF RetainUnderway THEN "SwitchingOff" ELSE underway
    /\ UNCHANGED <<cable, started, full, held, cause, settled, cableSeen>>

(* The park: the sign off, the settings flushed, the radio asleep *)
Park ==
    /\ soc = "Down"
    /\ soc' = "Parked" /\ cableSeen' = cable
    /\ UNCHANGED <<cable, started, full, held, cause, led, wanted, underway, settled, reason>>

(* main_loop: cable_returned() restarts a cable-mode unit, else system_off(), *)
(* once ShutdownPhase::AwaitRelease saw the button up                        *)
PowerOff ==
    /\ soc = "Parked" /\ ~held
    /\ LET seen == IF RecheckAtOff THEN cable ELSE cableSeen
       IN CASE reason = "cableGone" /\ cable ->
                 soc' = "Boot" /\ cause' = "Restart" /\ led' = "dark" /\ wanted' = TRUE
                 /\ underway' = "Running" /\ UNCHANGED settled
            [] reason \in {"switchOff", "unplug"} /\ seen ->
                 EnterCharge /\ UNCHANGED <<cause, wanted>>
            [] OTHER ->
                 soc' = "Off" /\ UNCHANGED <<cause, led, wanted, underway, settled>>
    /\ reason' = "None"
    /\ UNCHANGED <<cable, started, full, held, cableSeen>>

World == Plug \/ Unplug \/ ChargeEnds \/ Drain \/ Press \/ Release \/ Hold \/ Crash
SocStep == Boot \/ ChargeShows \/ ChargeSettles \/ ChargeEnd \/ CableGone \/ Park \/ PowerOff

Next == World \/ ChargerStarts \/ SocStep

Spec ==
    /\ Init /\ [][Next]_vars
    /\ WF_vars(ChargerStarts)
    /\ WF_vars(Boot) /\ WF_vars(ChargeShows) /\ WF_vars(ChargeSettles) /\ WF_vars(ChargeEnd)
    /\ WF_vars(CableGone) /\ WF_vars(Park) /\ SF_vars(PowerOff)

-----------------------------------------------------------------------------
(* Properties *)

(* SYSTEM OFF keeps the GPIOs, so a lamp left lit would run on the cell *)
OffIsDark == soc = "Off" => led = "dark"

RedOnlyInTheChargePath == led = "red" => soc = "Charge"

(* D1: a cable never brings the device up by itself *)
RunsOnlyWhenWanted == soc = "Run" => wanted

(* No unit sits in SYSTEM OFF, dark, while its cell charges *)
NoSilentCharge == soc = "Off" => ~(cable /\ ~full)

(* A unit that crashes for ever never settles, so the promises below hold *)
(* once the crashes stop                                                  *)
CrashesStop == <>[][~Crash]_vars

ChargingTurnsRed ==
    CrashesStop => ((soc = "Charge" /\ chg) ~> (led = "red" \/ ~chg \/ soc # "Charge"))

UnpluggedGoesOff ==
    CrashesStop => ((soc = "Charge" /\ ~cable) ~> (soc \in {"Off", "Run"} \/ cable \/ held))

FullGoesOff ==
    CrashesStop => ((soc = "Charge" /\ cable /\ full) ~> (soc # "Charge" \/ ~cable))

=============================================================================
