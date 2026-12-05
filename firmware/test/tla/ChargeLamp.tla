----------------------------- MODULE ChargeLamp -----------------------------
EXTENDS Naturals

CONSTANTS Rules, CableMode, Product

ASSUME Product \in {"go", "bravo"}

ChargesWhileOff == Product = "bravo"

ButtonWakes == Product = "bravo" \/ ~CableMode

Socs == {"Off", "Boot", "Charge", "Run", "Down", "Parked"}
Causes == {"Vbus", "Button", "Restart", "None"}
Leds == {"dark", "red", "status"}
Reasons == {"switchOff", "full", "unplug", "cableGone", "None"}
Underways == {"Running", "SwitchingOff", "Charging"}

VARIABLES cable, started, full, held, soc, cause, led, wanted, underway, settled, reason,
          aloft, armed, hold, due, cableSeen, leftCable, shellDown

world == <<cable, started, full, held>>
watch == <<aloft, armed, hold, due>>
parking == <<cableSeen, leftCable, shellDown>>

vars == <<world, soc, cause, led, wanted, underway, settled, reason, watch, parking>>

chg == cable /\ started /\ ~full

Lamp == IF "lamp" \in Rules /\ soc = "Run" /\ hold THEN "offSoon" ELSE led

TypeOK ==
    /\ cable \in BOOLEAN /\ started \in BOOLEAN /\ full \in BOOLEAN /\ held \in BOOLEAN
    /\ soc \in Socs /\ cause \in Causes /\ led \in Leds /\ wanted \in BOOLEAN
    /\ underway \in Underways /\ settled \in BOOLEAN /\ reason \in Reasons
    /\ aloft \in BOOLEAN /\ armed \in BOOLEAN /\ hold \in BOOLEAN /\ due \in BOOLEAN
    /\ cableSeen \in BOOLEAN /\ leftCable \in BOOLEAN /\ shellDown \in BOOLEAN

Init ==
    /\ cable = FALSE /\ started = FALSE /\ full \in BOOLEAN /\ held = FALSE
    /\ soc = "Off" /\ cause = "None" /\ led = "dark" /\ wanted = FALSE
    /\ underway = "Running" /\ settled = FALSE /\ reason = "None"
    /\ aloft = FALSE /\ armed = FALSE /\ hold = FALSE /\ due = FALSE
    /\ cableSeen = FALSE /\ leftCable = FALSE /\ shellDown = FALSE

-----------------------------------------------------------------------------

Plug ==
    /\ ~cable
    /\ cable' = TRUE /\ started' = FALSE
    /\ IF soc = "Off"
       THEN soc' = "Boot" /\ cause' = "Vbus"
       ELSE UNCHANGED <<soc, cause>>
    /\ settled' = IF "resettle" \in Rules /\ soc = "Charge" THEN FALSE ELSE settled
    /\ UNCHANGED <<full, held, led, wanted, underway, reason, watch, parking>>

Unplug ==
    /\ cable
    /\ cable' = FALSE /\ started' = FALSE
    /\ leftCable' = (leftCable \/ soc = "Down" \/ (soc = "Parked" /\ shellDown))
    /\ UNCHANGED <<full, held, soc, cause, led, wanted, underway, settled, reason, watch,
                   cableSeen, shellDown>>

ChargerStarts ==
    /\ cable /\ ~started
    /\ started' = TRUE
    /\ UNCHANGED <<cable, full, held, soc, cause, led, wanted, underway, settled, reason, watch,
                   parking>>

ChargeEnds ==
    /\ chg
    /\ full' = TRUE
    /\ UNCHANGED <<cable, started, held, soc, cause, led, wanted, underway, settled, reason, watch,
                   parking>>

Drain ==
    /\ ~cable /\ full /\ soc \in {"Off", "Charge", "Run"}
    /\ full' = FALSE
    /\ UNCHANGED <<cable, started, held, soc, cause, led, wanted, underway, settled, reason, watch,
                   parking>>

Press ==
    /\ ~held
    /\ held' = TRUE
    /\ CASE soc = "Off" /\ ButtonWakes ->
              soc' = "Boot" /\ cause' = "Button"
              /\ UNCHANGED <<led, wanted, underway>>
         [] soc = "Charge" ->
              soc' = "Run" /\ led' = "status" /\ wanted' = TRUE /\ underway' = "Running"
              /\ UNCHANGED cause
         [] OTHER -> UNCHANGED <<soc, cause, led, wanted, underway>>
    /\ UNCHANGED <<cable, started, full, settled, reason, watch, parking>>

Release ==
    /\ held
    /\ held' = FALSE
    /\ UNCHANGED <<cable, started, full, soc, cause, led, wanted, underway, settled, reason, watch,
                   parking>>

Hold ==
    /\ soc = "Run" /\ held
    /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "switchOff"
    /\ underway' = IF "underway" \in Rules THEN "SwitchingOff" ELSE underway
    /\ leftCable' = ~cable
    /\ UNCHANGED <<world, cause, settled, watch, cableSeen, shellDown>>

Crash ==
    /\ \/ soc \in {"Charge", "Run"}
       \/ soc \in {"Down", "Parked"}
    /\ soc' = "Boot" /\ cause' = "Restart" /\ led' = "dark"
    /\ UNCHANGED <<world, wanted, underway, settled, reason, watch, parking>>

Takeoff ==
    /\ soc = "Run" /\ ~aloft
    /\ aloft' = TRUE
    /\ UNCHANGED <<world, soc, cause, led, wanted, underway, settled, reason, armed, hold, due,
                   parking>>

Land ==
    /\ aloft
    /\ aloft' = FALSE
    /\ UNCHANGED <<world, soc, cause, led, wanted, underway, settled, reason, armed, hold, due,
                   parking>>

-----------------------------------------------------------------------------

EnterCharge ==
    /\ soc' = "Charge" /\ led' = "dark" /\ settled' = FALSE
    /\ underway' = IF "underway" \in Rules THEN "Charging" ELSE "Running"

StayOff ==
    /\ soc' = "Off" /\ led' = "dark"
    /\ UNCHANGED <<underway, settled>>

OffTheCable ==
    IF ChargesWhileOff THEN EnterCharge ELSE StayOff

Fresh ==
    /\ aloft' = FALSE /\ armed' = FALSE /\ hold' = FALSE /\ due' = FALSE
    /\ leftCable' = FALSE /\ shellDown' = FALSE

Boot ==
    /\ soc = "Boot"
    /\ CASE cause = "Restart" /\ underway = "Charging" ->
              OffTheCable /\ UNCHANGED <<wanted, reason, cableSeen>>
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
              OffTheCable /\ UNCHANGED <<wanted, reason, cableSeen>>
    /\ cause' = "None"
    /\ Fresh
    /\ UNCHANGED world

ChargeShows ==
    /\ soc = "Charge" /\ chg /\ led # "red"
    /\ led' = "red"
    /\ UNCHANGED <<cable, started, full, held, soc, cause, wanted, underway, settled, reason, watch,
                   parking>>

ChargeSettles ==
    /\ soc = "Charge" /\ ~settled
    /\ "settle" \in Rules => (started \/ ~cable)
    /\ settled' = TRUE
    /\ UNCHANGED <<cable, started, full, held, soc, cause, led, wanted, underway, reason, watch,
                   parking>>

ChargeEnd ==
    /\ soc = "Charge"
    /\ ~cable \/ (settled /\ ~chg)
    /\ soc' = "Parked" /\ led' = "dark"
    /\ reason' = IF cable THEN "full" ELSE "unplug"
    /\ cableSeen' = cable
    /\ UNCHANGED <<world, cause, wanted, underway, settled, watch, leftCable, shellDown>>

Elapse ==
    /\ soc = "Run" /\ hold /\ ~due
    /\ due' = TRUE
    /\ UNCHANGED <<world, soc, cause, led, wanted, underway, settled, reason, aloft, armed, hold,
                   parking>>

Watch ==
    /\ soc = "Run" /\ CableMode
    /\ LET seen == armed \/ cable
           counting == /\ ~cable
                       /\ "arm" \in Rules => seen
                       /\ ~("aloft" \in Rules /\ aloft)
       IN IF hold /\ due /\ counting
          THEN /\ soc' = "Down" /\ led' = "dark" /\ wanted' = FALSE /\ reason' = "cableGone"
               /\ underway' = IF "underway" \in Rules THEN "SwitchingOff" ELSE underway
               /\ leftCable' = TRUE /\ armed' = seen
               /\ UNCHANGED <<world, cause, settled, aloft, hold, due, cableSeen, shellDown>>
          ELSE /\ armed' = seen /\ hold' = counting /\ due' = (due /\ counting)
               /\ UNCHANGED <<world, soc, cause, led, wanted, underway, settled, reason, aloft,
                              parking>>

Park ==
    /\ soc = "Down"
    /\ soc' = "Parked" /\ cableSeen' = cable /\ shellDown' = TRUE
    /\ leftCable' = (leftCable \/ ~cable)
    /\ UNCHANGED <<world, cause, led, wanted, underway, settled, reason, watch>>

PowerOff ==
    /\ soc = "Parked" /\ ~held
    /\ LET seen == IF "recheck" \in Rules THEN cable ELSE cableSeen
       IN CASE CableMode /\ shellDown /\ cable /\ (reason = "cableGone" \/ leftCable) ->
                 soc' = "Boot" /\ cause' = "Restart" /\ led' = "dark" /\ wanted' = TRUE
                 /\ underway' = "Running" /\ UNCHANGED settled
            [] ChargesWhileOff /\ reason \in {"switchOff", "unplug"} /\ seen ->
                 EnterCharge /\ UNCHANGED <<cause, wanted>>
            [] OTHER ->
                 soc' = "Off" /\ UNCHANGED <<cause, led, wanted, underway, settled>>
    /\ reason' = "None"
    /\ UNCHANGED <<world, watch, parking>>

World == Plug \/ Unplug \/ ChargeEnds \/ Drain \/ Press \/ Release \/ Hold \/ Crash \/ Takeoff
         \/ Land
SocStep == Boot \/ ChargeShows \/ ChargeSettles \/ ChargeEnd \/ Elapse \/ Watch \/ Park \/ PowerOff

Next == World \/ ChargerStarts \/ SocStep

Spec ==
    /\ Init /\ [][Next]_vars
    /\ WF_vars(ChargerStarts)
    /\ WF_vars(Boot) /\ WF_vars(ChargeShows) /\ WF_vars(ChargeSettles) /\ WF_vars(ChargeEnd)
    /\ WF_vars(Elapse) /\ WF_vars(Watch) /\ WF_vars(Park) /\ SF_vars(PowerOff)

-----------------------------------------------------------------------------

OffIsDark == soc = "Off" => led = "dark"

RedOnlyInTheChargePath == led = "red" => soc = "Charge"

RunsOnlyWhenWanted == soc = "Run" => wanted

NoSilentCharge == ChargesWhileOff => (soc = "Off" => ~(cable /\ ~full))

OffSoonOnlyRunningInCableMode == Lamp = "offSoon" => (soc = "Run" /\ CableMode)

CableOff == reason' = "cableGone" /\ reason # "cableGone"

WarnedBeforeCableOff == [][CableOff => Lamp = "offSoon"]_vars

NeverOffForTheCableAloft == [][CableOff => ~aloft]_vars

NeverOffForACableNeverSeen == [][CableOff => armed]_vars

CrashesStop == <>[][~Crash]_vars

ChargingTurnsRed ==
    CrashesStop => ((soc = "Charge" /\ chg) ~> (led = "red" \/ ~chg \/ soc # "Charge"))

UnpluggedGoesOff ==
    CrashesStop => ((soc = "Charge" /\ ~cable) ~> (soc \in {"Off", "Run"} \/ cable \/ held))

FullGoesOff ==
    CrashesStop => ((soc = "Charge" /\ cable /\ full) ~> (soc # "Charge" \/ ~cable))

OffSoonEnds ==
    CrashesStop => (Lamp = "offSoon" ~> Lamp # "offSoon")

PulledCableSwitchesOff ==
    CrashesStop =>
        ((CableMode /\ soc = "Run" /\ armed /\ ~cable /\ ~aloft) ~> (soc # "Run" \/ cable \/ aloft))

ReturnedCableRuns ==
    CrashesStop =>
        ((soc \in {"Down", "Parked"} /\ reason = "cableGone" /\ cable)
            ~> (soc = "Run" \/ ~cable \/ held \/ (cause = "Restart" /\ underway = "SwitchingOff")))

=============================================================================
