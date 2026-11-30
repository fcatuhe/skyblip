---------------------------- MODULE SixPackLevel ----------------------------
EXTENDS Naturals

CONSTANTS Rules, TicksPerSecond, WindowTick, MaxAgeTicks, PanelTicks, FloorTicks

Dash == "dash"
Level == "level"
StaleTicks == MaxAgeTicks + TicksPerSecond + PanelTicks
Ceiling == StaleTicks + 1

VARIABLES phase, speaking, heardAge, ownValid, glass, shownAge, panelBusy, sincePresent,
          windowRendered, ownshipRan, screenRan

vars == <<phase, speaking, heardAge, ownValid, glass, shownAge, panelBusy, sincePresent,
          windowRendered, ownshipRan, screenRan>>

Capped(n, ceiling) == IF n < ceiling THEN n + 1 ELSE ceiling

TypeOK ==
    /\ phase \in 0..(TicksPerSecond - 1)
    /\ speaking \in BOOLEAN /\ ownValid \in BOOLEAN /\ windowRendered \in BOOLEAN
    /\ ownshipRan \in BOOLEAN /\ screenRan \in BOOLEAN
    /\ heardAge \in 0..Ceiling /\ shownAge \in 0..Ceiling
    /\ glass \in {Dash, Level}
    /\ panelBusy \in 0..PanelTicks /\ sincePresent \in 0..FloorTicks

Init ==
    /\ phase = 0
    /\ speaking = FALSE
    /\ heardAge = Ceiling
    /\ ownValid = FALSE
    /\ glass = Dash
    /\ shownAge = 0
    /\ panelBusy = 0
    /\ sincePresent = FloorTicks
    /\ windowRendered = FALSE
    /\ ownshipRan = TRUE
    /\ screenRan = TRUE

Tick ==
    /\ ownshipRan /\ screenRan
    /\ \E sample \in BOOLEAN : speaking' = sample
    /\ phase' = (phase + 1) % TicksPerSecond
    /\ heardAge' = Capped(heardAge, Ceiling)
    /\ shownAge' = IF glass = Level THEN Capped(shownAge, Ceiling) ELSE 0
    /\ panelBusy' = IF panelBusy > 0 THEN panelBusy - 1 ELSE 0
    /\ sincePresent' = Capped(sincePresent, FloorTicks)
    /\ windowRendered' = IF phase' = 0 THEN FALSE ELSE windowRendered
    /\ ownshipRan' = FALSE
    /\ screenRan' = FALSE
    /\ UNCHANGED <<ownValid, glass>>

OwnshipPass ==
    /\ ~ownshipRan
    /\ LET active == heardAge <= MaxAgeTicks
       IN IF speaking
          THEN /\ heardAge' = 0
               /\ ownValid' = TRUE
          ELSE /\ heardAge' = heardAge
               /\ ownValid' = IF "expire" \in Rules /\ ~active THEN FALSE ELSE ownValid
    /\ ownshipRan' = TRUE
    /\ speaking' = FALSE
    /\ UNCHANGED <<phase, glass, shownAge, panelBusy, sincePresent, windowRendered, screenRan>>

ScreenPass ==
    /\ ~screenRan
    /\ \E dirty \in BOOLEAN, busy \in 1..PanelTicks :
        LET due == "second" \in Rules /\ phase = WindowTick /\ ~windowRendered
            renders == panelBusy = 0 /\ (due \/ (dirty /\ sincePresent >= FloorTicks))
        IN IF renders
           THEN /\ glass' = IF ownValid THEN Level ELSE Dash
                /\ shownAge' = IF ownValid THEN heardAge ELSE 0
                /\ panelBusy' = busy
                /\ sincePresent' = 0
                /\ windowRendered' = (windowRendered \/ phase = WindowTick)
           ELSE UNCHANGED <<glass, shownAge, panelBusy, sincePresent, windowRendered>>
    /\ screenRan' = TRUE
    /\ UNCHANGED <<phase, speaking, heardAge, ownValid, ownshipRan>>

Next == Tick \/ OwnshipPass \/ ScreenPass

Spec == Init /\ [][Next]_vars /\ WF_vars(Tick) /\ WF_vars(OwnshipPass) /\ WF_vars(ScreenPass)

NoStaleLevel == glass = Level => shownAge <= StaleTicks

Barometer == ownshipRan => heardAge = 0

LevelReturns == <>[]Barometer => <>[](glass = Level)

=============================================================================
