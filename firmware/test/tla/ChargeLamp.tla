----------------------------- MODULE ChargeLamp -----------------------------
EXTENDS Naturals

CONSTANTS Rules, CableMode

Socs == {"Off", "Boot", "Charge", "Run", "Down", "Parked"}
Causes == {"Vbus", "Button", "Restart", "None"}
Leds == {"dark", "red", "status"}
Reasons == {"switchOff", "full", "unplug", "cableGone", "None"}
Underways == {"Running", "SwitchingOff", "Charging"}

VARIABLES cable, started, full, held, soc, cause, led, wanted, underway, settled, reason, cableSeen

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

Plug ==
    /\ ~cable
    /\ cable' = TRUE /\ started' = FALSE
    /\ IF soc = "Off"
       THEN soc' = "Boot" /\ cause' = "Vbus"
       ELSE UNCHANGED <<soc, cause>>
    /\ settled' = IF "resettle" \in Rules /\ soc = "Charge" THEN FALSE ELSE settled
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

Drain ==
    /\ ~cable /\ full /\ soc \in {"Off", "Charge", "Run"}
    /\ full' = FALSE
    /\ UNCHANGED <<cable, started, held, soc, cause, led, wanted, underway, settled, reason, cableSeen>>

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

Hold ==
    /\ soc = "Run" /\ held
    /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "switchOff"
    /\ underway' = IF "underway" \in Rules THEN "SwitchingOff" ELSE underway
    /\ UNCHANGED <<cable, started, full, held, cause, settled, cableSeen>>

Crash ==
    /\ \/ soc \in {"Charge", "Run"}
       \/ soc \in {"Down", "Parked"}
    /\ soc' = "Boot" /\ cause' = "Restart" /\ led' = "dark"
    /\ UNCHANGED <<cable, started, full, held, wanted, underway, settled, reason, cableSeen>>

-----------------------------------------------------------------------------

EnterCharge ==
    /\ soc' = "Charge" /\ led' = "dark" /\ settled' = FALSE
    /\ underway' = IF "underway" \in Rules THEN "Charging" ELSE "Running"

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
    /\ "settle" \in Rules => (started \/ ~cable)
    /\ settled' = TRUE
    /\ UNCHANGED <<cable, started, full, held, soc, cause, led, wanted, underway, reason, cableSeen>>

ChargeEnd ==
    /\ soc = "Charge"
    /\ ~cable \/ (settled /\ ~chg)
    /\ soc' = "Parked" /\ led' = "dark"
    /\ reason' = IF cable THEN "full" ELSE "unplug"
    /\ cableSeen' = cable
    /\ UNCHANGED <<cable, started, full, held, cause, wanted, underway, settled>>

CableGone ==
    /\ CableMode /\ soc = "Run" /\ ~cable
    /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "cableGone"
    /\ underway' = IF "underway" \in Rules THEN "SwitchingOff" ELSE underway
    /\ UNCHANGED <<cable, started, full, held, cause, settled, cableSeen>>

Park ==
    /\ soc = "Down"
    /\ soc' = "Parked" /\ cableSeen' = cable
    /\ UNCHANGED <<cable, started, full, held, cause, led, wanted, underway, settled, reason>>

PowerOff ==
    /\ soc = "Parked" /\ ~held
    /\ LET seen == IF "recheck" \in Rules THEN cable ELSE cableSeen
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

OffIsDark == soc = "Off" => led = "dark"

RedOnlyInTheChargePath == led = "red" => soc = "Charge"

RunsOnlyWhenWanted == soc = "Run" => wanted

NoSilentCharge == soc = "Off" => ~(cable /\ ~full)

CrashesStop == <>[][~Crash]_vars

ChargingTurnsRed ==
    CrashesStop => ((soc = "Charge" /\ chg) ~> (led = "red" \/ ~chg \/ soc # "Charge"))

UnpluggedGoesOff ==
    CrashesStop => ((soc = "Charge" /\ ~cable) ~> (soc \in {"Off", "Run"} \/ cable \/ held))

FullGoesOff ==
    CrashesStop => ((soc = "Charge" /\ cable /\ full) ~> (soc # "Charge" \/ ~cable))

=============================================================================
