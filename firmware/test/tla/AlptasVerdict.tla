---------------------------- MODULE AlptasVerdict ----------------------------
EXTENDS Naturals

CONSTANTS Rules, MaxFrames

Versions == {2, 3, 4}
Subtypes == {0, 1}
MessageTypes == {"position", "other"}
Sents == {"now", "lastSecond", "otherBlock", "outside"}
Verdicts == {"none", "WAIT", "CRC", "TYPE", "OK", "DEC", "KEY"}

Frames == [crc : BOOLEAN, type : MessageTypes, subtype : Subtypes, version : Versions,
           sent : Sents, chance : BOOLEAN]

VARIABLES heard, frame, verdict, rxWait, rxType, rxMiskeyed, rxBad, misnamed

vars == <<heard, frame, verdict, rxWait, rxType, rxMiskeyed, rxBad, misnamed>>

Known(f) == f.type = "position" /\ f.subtype = 0 /\ f.version = 3

ClearOk(f) ==
    /\ f.type = "position"
    /\ ("subtype" \in Rules => f.subtype = 0)
    /\ ("version" \in Rules => f.version = 3)

Structured(f) ==
    /\ ("subtype" \notin Rules => f.subtype = 0)
    /\ ("version" \notin Rules => f.version = 3)

Decodes(f, at) == Structured(f) /\ (f.sent = at \/ f.chance)

Searched(f) == Structured(f) /\ f.sent \in {"lastSecond", "otherBlock"}

Verdict(f, fix, phaseValid) ==
    IF ~fix THEN "WAIT"
    ELSE IF ~f.crc THEN "CRC"
    ELSE IF ~ClearOk(f) THEN "TYPE"
    ELSE IF Decodes(f, "now") THEN "OK"
    ELSE IF ~phaseValid /\ Decodes(f, "lastSecond") THEN "OK"
    ELSE IF Searched(f) THEN "KEY"
    ELSE "DEC"

Init ==
    /\ heard = 0
    /\ frame = [crc |-> TRUE, type |-> "position", subtype |-> 0, version |-> 3, sent |-> "now",
                chance |-> FALSE]
    /\ verdict = "none"
    /\ rxWait = 0 /\ rxType = 0 /\ rxMiskeyed = 0 /\ rxBad = 0
    /\ misnamed = 0

Hear ==
    /\ heard < MaxFrames
    /\ \E f \in Frames, fix \in BOOLEAN, phaseValid \in BOOLEAN :
        LET v == Verdict(f, fix, phaseValid) IN
        /\ heard' = heard + 1
        /\ frame' = f
        /\ verdict' = v
        /\ rxWait' = IF v = "WAIT" THEN rxWait + 1 ELSE rxWait
        /\ rxType' = IF v = "TYPE" THEN rxType + 1 ELSE rxType
        /\ rxMiskeyed' = IF v = "KEY" THEN rxMiskeyed + 1 ELSE rxMiskeyed
        /\ rxBad' = IF v \in {"CRC", "DEC"} THEN rxBad + 1 ELSE rxBad
        /\ misnamed' = IF fix /\ f.crc /\ ~Known(f) /\ v # "TYPE" THEN misnamed + 1
                       ELSE misnamed

Next == Hear \/ (heard = MaxFrames /\ UNCHANGED vars)

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ heard \in 0..MaxFrames
    /\ frame \in Frames
    /\ verdict \in Verdicts
    /\ rxWait + rxType + rxMiskeyed + rxBad <= heard
    /\ misnamed \in 0..heard

UnknownNamedAsType == misnamed = 0

OnlyKnownRead == verdict = "OK" => Known(frame)

KnownNeverType == (Known(frame) /\ frame.crc) => verdict # "TYPE"
=============================================================================
