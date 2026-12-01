---------------------------- MODULE AlptasVerdict ----------------------------
EXTENDS Integers

CONSTANTS Rules, Receivers, Drift, KeyWindow

MessageTypes == {"position", "other"}
Verdicts == {"none", "WAIT", "CRC", "TYPE", "OK", "DEC", "KEY"}

FramesAt(r) == [crc : BOOLEAN, type : MessageTypes, subtype : {0, 1}, version : {2, 3, 4},
                maxVersion : {3, 15}, sent : (r - Drift)..(r + Drift), rated : BOOLEAN,
                plausible : BOOLEAN, chance : BOOLEAN]

VARIABLES heard, receiver, frame, fix, phaseValid, verdict

vars == <<heard, receiver, frame, fix, phaseValid, verdict>>

Known(f) == f.type = "position" /\ f.subtype = 0 /\ f.version = 3

VersionReads(f) == f.version = 3 /\ ("versionNibble" \notin Rules => f.maxVersion = 3)

ClearOk(f) ==
    /\ f.type = "position"
    /\ ("subtypeInClear" \in Rules => f.subtype = 0)
    /\ ("versionInClear" \in Rules => VersionReads(f))

Structured(f) ==
    /\ ("subtypeAfterKey" \in Rules => f.subtype = 0)
    /\ ("versionAfterKey" \in Rules => VersionReads(f))

RightKey(f, at) == f.sent \div 16 = at \div 16

TimeBitsMatch(f, at) ==
    LET apart == (f.sent % 16) - (at % 16) IN
    IF f.rated \/ "unratedWindow" \notin Rules THEN apart = 0 ELSE apart \in -1..1

Opens(f, at) ==
    /\ Structured(f) /\ RightKey(f, at) /\ TimeBitsMatch(f, at)
    /\ ("rangeGate" \in Rules => f.plausible)

Attempt(f, at, otherwise) ==
    IF Opens(f, at) THEN {"OK"}
    ELSE IF Structured(f) /\ f.chance /\ ~RightKey(f, at) THEN {"OK"} \cup otherwise
    ELSE otherwise

KeyFound(f, r) ==
    /\ Structured(f)
    /\ ("unratedSearch" \in Rules => ~f.rated)
    /\ f.sent - r \in -KeyWindow..KeyWindow

Search(f, r) ==
    IF "keySearch" \notin Rules THEN {"DEC"}
    ELSE IF Structured(f) /\ f.chance THEN {"DEC", "KEY"}
    ELSE IF KeyFound(f, r) /\ f.sent # r THEN {"KEY"}
    ELSE {"DEC"}

Retry(f, r, phase) ==
    IF "retry" \in Rules /\ ~phase THEN Attempt(f, r - 1, Search(f, r)) ELSE Search(f, r)

VerdictsOf(f, r, hasFix, phase) ==
    IF ~hasFix THEN {"WAIT"}
    ELSE IF ~f.crc THEN {"CRC"}
    ELSE IF ~ClearOk(f) THEN {"TYPE"}
    ELSE Attempt(f, r, Retry(f, r, phase))

Init ==
    /\ heard = FALSE
    /\ receiver \in Receivers
    /\ frame \in FramesAt(receiver)
    /\ fix = TRUE
    /\ phaseValid = TRUE
    /\ verdict = "none"

Hear ==
    /\ ~heard
    /\ heard' = TRUE
    /\ \E hasFix \in BOOLEAN, phase \in BOOLEAN :
        /\ fix' = hasFix
        /\ phaseValid' = phase
        /\ verdict' \in VerdictsOf(frame, receiver, hasFix, phase)
    /\ UNCHANGED <<receiver, frame>>

Next == Hear \/ (heard /\ UNCHANGED vars)

Spec == Init /\ [][Next]_vars

Readable == heard /\ fix /\ frame.crc

TypeOK ==
    /\ heard \in BOOLEAN /\ fix \in BOOLEAN /\ phaseValid \in BOOLEAN
    /\ receiver \in Receivers /\ frame \in FramesAt(receiver) /\ verdict \in Verdicts

UnknownNamedAsType == (Readable /\ ~Known(frame)) => verdict = "TYPE"

KnownNeverType == (Readable /\ Known(frame)) => verdict # "TYPE"

OnlyKnownRead == verdict = "OK" => Known(frame)

KeyedAt(f, at) ==
    /\ f.sent \div 16 = at \div 16
    /\ (f.sent = at \/ (~f.rated /\ f.sent - at \in -1..1))

KeyedNow(f, r, phase) == KeyedAt(f, r) \/ (~phase /\ KeyedAt(f, r - 1))

ReadWhenKeyed ==
    (Readable /\ Known(frame) /\ frame.plausible /\ KeyedNow(frame, receiver, phaseValid))
        => verdict = "OK"

ReadOnlyWhenKeyed ==
    (verdict = "OK" /\ ~frame.chance)
        => frame.plausible /\ KeyedNow(frame, receiver, phaseValid)

KeyNamesOffset ==
    (Readable /\ Known(frame) /\ ~frame.rated /\ ~frame.chance /\ verdict # "OK"
     /\ frame.sent # receiver /\ frame.sent - receiver \in -KeyWindow..KeyWindow)
        => verdict = "KEY"

KeyOnlyWhenOffset == verdict = "KEY" => (frame.chance \/ (~frame.rated /\ frame.sent # receiver))
=============================================================================
