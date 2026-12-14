--------------------------- MODULE FirmwareChannel ---------------------------
EXTENDS Naturals

CONSTANTS Fixes, MaxBuild, MaxMoves, KeyedFrom, Browsers

Tracks == {"release", "beta", "dev"}
NoImage == [t |-> "none", v |-> 0]
Nobody == "nobody"

Key(t) == IF t = "dev" THEN "dev" ELSE "prod"
Trusts(b) == IF b = "dev" THEN {"dev", "prod"} ELSE {"prod"}
Image(t, v) == [t |-> t, v |-> v]

VARIABLES boot, run, shelf, clock, want, lastBy, flag, moves,
          viewer, held, record, pending, at, tick

vars == <<boot, run, shelf, clock, want, lastBy, flag, moves,
          viewer, held, record, pending, at, tick>>
unit == <<boot, run, shelf, clock>>
browsers == <<viewer, record, pending, at>>

Init ==
    /\ clock = 1
    /\ shelf = {Image("release", 1), Image("dev", 1)}
    /\ boot \in {"prod", "dev"}
    /\ run \in {i \in shelf : Key(i.t) \in Trusts(boot)}
    /\ want = "follow"
    /\ lastBy = Nobody
    /\ flag \in IF "choice" \in Fixes THEN {FALSE} ELSE BOOLEAN
    /\ moves = 0
    /\ viewer = CHOOSE b \in Browsers : TRUE
    /\ held = [ch |-> "none", at |-> 0]
    /\ record = [b \in Browsers |-> "none"]
    /\ pending = [b \in Browsers |-> FALSE]
    /\ at = [b \in Browsers |-> 0]
    /\ tick = 0

Keyed == run.v >= KeyedFrom
Trusted(i) == Key(i.t) \in Trusts(boot)
Accepts(i) == Trusted(i) /\ (run.t = "dev" \/ i.v >= run.v)
Wanted == IF want = "follow" THEN run.t ELSE want

TrackShown ==
    IF "track" \in Fixes THEN run.t
    ELSE IF run.t = "dev" THEN "dev" ELSE "release"

Unsent(b) ==
    /\ pending[b]
    /\ ~(Keyed /\ "time" \in Fixes /\ held.at > at[b])

Channel(b) ==
    IF "choice" \notin Fixes THEN
        IF "track" \in Fixes THEN TrackShown
        ELSE IF TrackShown = "dev" THEN "dev"
        ELSE IF flag THEN "beta" ELSE "release"
    ELSE IF Unsent(b) THEN record[b]
    ELSE IF Keyed /\ held.ch # "none" THEN held.ch
    ELSE IF record[b] # "none" THEN record[b]
    ELSE TrackShown

On(c) == CASE c = "release" -> {"release"}
           [] c = "beta" -> {"beta", "release"}
           [] OTHER -> {"dev"}

Newest(S) == CHOOSE i \in S : \A j \in S : j.v <= i.v

Target == Newest({i \in shelf : i.t \in On(Channel(viewer))})
Hops == {i \in shelf : i.t = "dev" /\ Accepts(i)}

Say ==
    IF TrackShown \in On(Channel(viewer)) /\ Target.v <= run.v THEN "current"
    ELSE IF ~Trusted(Target) THEN IF "cable" \in Fixes THEN "cable" ELSE "current"
    ELSE IF Accepts(Target) THEN "update"
    ELSE IF "hop" \in Fixes /\ boot = "dev" /\ Hops # {} THEN "hop"
    ELSE IF "wait" \in Fixes THEN "wait" ELSE "current"

Offer == CASE Say = "update" -> Target
           [] Say = "hop" -> Newest(Hops)
           [] OTHER -> NoImage

Publish(t) ==
    /\ clock < MaxBuild
    /\ clock' = clock + 1
    /\ shelf' = shelf \cup {Image(t, clock + 1), Image("dev", clock + 1)}
    /\ UNCHANGED <<boot, run, want, lastBy, flag, moves, viewer, held, record, pending, at, tick>>

Choose(w) ==
    /\ moves < MaxMoves /\ w # Channel(viewer)
    /\ moves' = moves + 1 /\ tick' = tick + 1
    /\ want' = w /\ lastBy' = viewer
    /\ record' = IF "record" \in Fixes THEN [record EXCEPT ![viewer] = w] ELSE record
    /\ at' = [at EXCEPT ![viewer] = tick + 1]
    /\ IF Keyed
       THEN /\ held' = [ch |-> w, at |-> tick + 1]
            /\ pending' = [pending EXCEPT ![viewer] = FALSE]
       ELSE /\ held' = held
            /\ pending' = [pending EXCEPT ![viewer] = "record" \in Fixes /\ "pending" \in Fixes]
    /\ UNCHANGED <<unit, flag, viewer>>

Stale ==
    /\ Keyed
    /\ \/ pending[viewer]
       \/ "record" \in Fixes /\ held.ch # "none" /\ record[viewer] # held.ch

Sync ==
    /\ Keyed
    /\ \/ /\ pending[viewer]
          /\ IF Unsent(viewer)
             THEN held' = [ch |-> record[viewer], at |-> at[viewer]] /\ record' = record
             ELSE held' = held /\ record' = [record EXCEPT ![viewer] = held.ch]
          /\ pending' = [pending EXCEPT ![viewer] = FALSE]
       \/ /\ ~pending[viewer] /\ "record" \in Fixes
          /\ held.ch # "none" /\ record[viewer] # held.ch
          /\ record' = [record EXCEPT ![viewer] = held.ch]
          /\ held' = held /\ pending' = pending
    /\ UNCHANGED <<unit, want, lastBy, flag, moves, viewer, at, tick>>

Switch(b) ==
    /\ moves < MaxMoves /\ b # viewer
    /\ viewer' = b /\ moves' = moves + 1
    /\ UNCHANGED <<unit, want, lastBy, flag, held, record, pending, at, tick>>

Enroll ==
    /\ "choice" \notin Fixes /\ moves < MaxMoves
    /\ flag' = ~flag /\ moves' = moves + 1
    /\ UNCHANGED <<unit, want, lastBy, viewer, held, record, pending, at, tick>>

Install ==
    /\ Offer # NoImage
    /\ "adopt" \in Fixes => ~Stale
    /\ run' = IF Accepts(Offer) THEN Offer ELSE run
    /\ UNCHANGED <<boot, shelf, clock, want, lastBy, flag, moves, viewer, held, record, pending, at, tick>>

PickOther(i) ==
    /\ moves < MaxMoves /\ Accepts(i)
    /\ run' = i /\ moves' = moves + 1
    /\ UNCHANGED <<boot, shelf, clock, want, lastBy, flag, viewer, held, record, pending, at, tick>>

Cable(t) ==
    /\ moves < MaxMoves
    /\ boot' = IF t = "dev" THEN "dev" ELSE "prod"
    /\ run' = Newest({i \in shelf : i.t = t})
    /\ moves' = moves + 1
    /\ UNCHANGED <<shelf, clock, want, lastBy, flag, viewer, held, record, pending, at, tick>>

FollowCable ==
    /\ Say = "cable"
    /\ boot' = "dev"
    /\ run' = Newest({i \in shelf : i.t = "dev"})
    /\ UNCHANGED <<shelf, clock, want, lastBy, flag, moves, viewer, held, record, pending, at, tick>>

Next ==
    \/ \E t \in Tracks : Publish(t)
    \/ \E w \in Tracks : Choose(w)
    \/ Sync
    \/ \E b \in Browsers : Switch(b)
    \/ Enroll
    \/ Install
    \/ \E i \in shelf : PickOther(i)
    \/ \E t \in {"release", "dev"} : Cable(t)
    \/ FollowCable

Spec == Init /\ [][Next]_vars /\ WF_vars(Install) /\ WF_vars(FollowCable) /\ WF_vars(Sync)

Known == want = "follow" \/ lastBy = viewer \/ (Keyed /\ ~pending[lastBy])

TypeOK ==
    /\ boot \in {"prod", "dev"}
    /\ run \in shelf
    /\ want \in Tracks \cup {"follow"}
    /\ held.ch \in Tracks \cup {"none"}
    /\ Say \in {"current", "update", "hop", "cable", "wait"}

DevRunsOnDevBootloader == run.t = "dev" => boot = "dev"

TrackIsTold == TrackShown = run.t

OfferIsAccepted == Offer # NoImage => Accepts(Offer)

ChannelIsChoice == Known => Channel(viewer) = Wanted

CurrentIsTrue ==
    Known /\ Say = "current" =>
        /\ run.t \in On(Wanted)
        /\ \A i \in shelf : i.t \in On(Wanted) => i.v <= run.v

CableIsNeeded == Known /\ Say = "cable" => boot = "prod" /\ Wanted = "dev"

WaitIsReal ==
    Known /\ Say = "wait" =>
        /\ boot = "prod"
        /\ \A i \in shelf : i.t \in On(Wanted) => i.v < run.v

Settles == <>[](Say \in {"current", "wait"})

=============================================================================
