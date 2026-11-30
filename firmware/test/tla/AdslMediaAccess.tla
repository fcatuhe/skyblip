--------------------------- MODULE AdslMediaAccess ---------------------------
EXTENDS Integers

CONSTANTS Rules, MayForce, Second, WindowFirst, WindowLast, Floor, Ceiling, ForceAfter, Quiet,
          Attempts, OtherForces, Excuses

None == -1
Base == Quiet
Phases == {"wait", "armed", "sent", "lost"}

VARIABLES now, k, phase, at, first, firstK, forcedAt, others, keyAt, keyForced, quiet, deferred,
          tight, silenced

vars == <<now, k, phase, at, first, firstK, forcedAt, others, keyAt, keyForced, quiet, deferred,
          tight, silenced>>

Min(a, b) == IF a < b THEN a ELSE b

Opens(n) == Base + n * Second + WindowFirst

LastInstant(n) == Base + n * Second + WindowLast

Later(n) == {m \in Attempts : m > n}

Silenced(t, f) == f # None /\ t > f /\ t < f + Quiet

Silent(t, f) == f # None /\ t < f + Quiet

Init ==
    /\ now = 0
    /\ k = 0
    /\ phase = "wait"
    /\ at = None
    /\ first = None
    /\ firstK = None
    /\ forcedAt \in {None} \cup 0..(Base - 1)
    /\ others = 0
    /\ keyAt = None
    /\ keyForced = FALSE
    /\ quiet = TRUE
    /\ deferred = None
    /\ tight = FALSE
    /\ silenced = FALSE

GiveUpSecond ==
    IF Later(k) = {} THEN /\ phase' = "lost" /\ k' = k
    ELSE /\ phase' = "wait"
         /\ k' = CHOOSE m \in Later(k) : \A o \in Later(k) : m <= o

Arm ==
    /\ phase = "wait"
    /\ \E i \in Opens(k)..LastInstant(k) :
        /\ i >= now
        /\ now' = i
        /\ IF Silenced(i, forcedAt)
           THEN /\ GiveUpSecond /\ at' = None /\ silenced' = TRUE
                /\ UNCHANGED tight
           ELSE /\ phase' = "armed" /\ at' = i /\ k' = k
                /\ tight' = (tight \/ i + Floor > LastInstant(k))
                /\ UNCHANGED silenced
    /\ UNCHANGED <<first, firstK, forcedAt, others, keyAt, keyForced, quiet, deferred>>

Key(t, forced) ==
    /\ phase' = "sent" /\ keyAt' = t /\ keyForced' = forced /\ at' = None
    /\ quiet' = ~Silenced(t, forcedAt)
    /\ forcedAt' = IF forced THEN t ELSE forcedAt

Clear ==
    /\ phase = "armed"
    /\ Key(at, FALSE)
    /\ now' = at
    /\ UNCHANGED <<k, first, firstK, others, deferred, tight, silenced>>

Busy ==
    /\ phase = "armed"
    /\ LET fresh == first = None \/ ("turn" \notin Rules /\ firstK # k)
           first1 == IF fresh THEN at ELSE first
           last == LastInstant(k)
           room == IF "cut" \in Rules THEN Min(last - at, Ceiling) ELSE Ceiling
           waited == at - first1 >= ForceAfter
       IN
       /\ first' = first1
       /\ firstK' = IF fresh THEN k ELSE firstK
       /\ CASE "silent" \in Rules /\ Silent(at, forcedAt) ->
                   /\ GiveUpSecond /\ at' = None /\ silenced' = TRUE
                   /\ UNCHANGED <<forcedAt, keyAt, keyForced, quiet, deferred>>
            [] last <= at \/ room < Floor ->
                   /\ GiveUpSecond /\ at' = None
                   /\ UNCHANGED <<forcedAt, keyAt, keyForced, quiet, deferred, silenced>>
            [] MayForce /\ waited ->
                   /\ Key(at + Floor, TRUE) /\ k' = k
                   /\ UNCHANGED <<deferred, silenced>>
            [] OTHER ->
                   \E units \in Floor..room :
                       /\ phase' = "armed" /\ at' = at + units /\ k' = k
                       /\ deferred' = units
                       /\ UNCHANGED <<forcedAt, keyAt, keyForced, quiet, silenced>>
    /\ now' = at
    /\ UNCHANGED <<others, tight>>

OtherForced ==
    /\ phase \in {"wait", "armed"}
    /\ others < OtherForces
    /\ \E t \in now..LastInstant(k) :
        /\ phase = "armed" => t < at
        /\ forcedAt = None \/ t >= forcedAt + Quiet
        /\ now' = t
        /\ forcedAt' = t
        /\ others' = others + 1
        /\ IF phase = "armed" /\ "withdraw" \in Rules /\ Silenced(at, t)
           THEN /\ GiveUpSecond /\ at' = None /\ silenced' = TRUE
           ELSE UNCHANGED <<phase, k, at, silenced>>
    /\ UNCHANGED <<first, firstK, keyAt, keyForced, quiet, deferred, tight>>

Done ==
    /\ phase \in {"sent", "lost"}
    /\ UNCHANGED vars

Next == Arm \/ Clear \/ Busy \/ OtherForced \/ Done

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ phase \in Phases /\ k \in Attempts /\ others \in 0..OtherForces
    /\ keyForced \in BOOLEAN /\ quiet \in BOOLEAN /\ tight \in BOOLEAN /\ silenced \in BOOLEAN

ForcedAfterThreeSeconds == (phase = "sent" /\ keyForced) => keyAt - first >= ForceAfter

QuietAfterForce == phase = "sent" => quiet

BackoffWithinC2 == deferred = None \/ deferred \in Floor..Ceiling

InsideTheSlot == phase = "sent" => keyAt <= LastInstant(k)

GroundTurnGetsThrough == (MayForce /\ phase = "lost") => ((Excuses /\ tight) \/ silenced)
=============================================================================
