------------------------- MODULE AdslSoftVersioning -------------------------
EXTENDS Naturals

CONSTANTS Rules, Clients, TrafficForget, StatusForget

Gone == TrafficForget + StatusForget + 1
Versions == {0, 1}
MaxVersion == 1
Contents == {"plain", "absent", "motion"}
Bursts == {"none", "armed", "checking"}

VARIABLES maxV, placed, tv, close, declared, dv, unread, content, burst, bv, fine

vars == <<maxV, placed, tv, close, declared, dv, unread, content, burst, bv, fine>>

MaxOf(c) == IF declared[c] # Gone THEN dv[c] ELSE tv[c]

Constrains(c) == placed[c] # Gone /\ close[c]

Readable == IF \E c \in Clients : Constrains(c) /\ MaxOf(c) = 0 THEN 0 ELSE MaxVersion

Encoded == IF content = "plain" THEN 0 ELSE 1

Encode(armed, version) ==
    IF Encoded <= Readable THEN armed /\ version = Encoded
    ELSE IF content = "absent" THEN armed /\ version = 0
    ELSE IF "hold" \in Rules THEN ~armed /\ version = 0
    ELSE armed /\ version = Encoded

Init ==
    /\ maxV \in [Clients -> Versions]
    /\ placed = [c \in Clients |-> Gone]
    /\ tv = [c \in Clients |-> 0]
    /\ close = [c \in Clients |-> FALSE]
    /\ declared = [c \in Clients |-> Gone]
    /\ dv = [c \in Clients |-> 0]
    /\ unread = FALSE
    /\ content \in Contents
    /\ burst = "none"
    /\ bv = 0
    /\ fine = TRUE

HearTraffic ==
    \E c \in Clients, v \in Versions, near \in BOOLEAN :
        /\ v <= maxV[c]
        /\ placed' = [placed EXCEPT ![c] = 0]
        /\ tv' = [tv EXCEPT ![c] = v]
        /\ close' = [close EXCEPT ![c] = near]
        /\ unread' = TRUE
        /\ UNCHANGED <<maxV, declared, dv, content, burst, bv, fine>>

HearStatus ==
    \E c \in Clients :
        /\ declared' = [declared EXCEPT ![c] = 0]
        /\ dv' = [dv EXCEPT ![c] = maxV[c]]
        /\ unread' = TRUE
        /\ UNCHANGED <<maxV, placed, tv, close, content, burst, bv, fine>>

Older(age, forget) == IF age = Gone \/ age + 1 > forget THEN Gone ELSE age + 1

Tick ==
    \E near \in [Clients -> BOOLEAN], own \in Contents :
        /\ placed' = [c \in Clients |-> Older(placed[c], TrafficForget)]
        /\ declared' = [c \in Clients |-> Older(declared[c], StatusForget)]
        /\ close' = near
        /\ content' = own
        /\ unread' =
               (unread \/ ("age_revises" \in Rules /\ (placed' # placed \/ declared' # declared)) \/
                close' # close)
        /\ UNCHANGED <<maxV, tv, dv, burst, bv, fine>>

Arm ==
    /\ burst = "none"
    /\ \E armed \in BOOLEAN, version \in Versions :
        /\ Encode(armed, version)
        /\ burst' = IF armed THEN "armed" ELSE "none"
        /\ bv' = version
    /\ unread' = FALSE
    /\ UNCHANGED <<maxV, placed, tv, close, declared, dv, content, fine>>

Pass ==
    /\ unread' = FALSE
    /\ IF "reread" \in Rules /\ burst = "armed" /\ bv = 1 /\ bv > Readable
       THEN \E armed \in BOOLEAN, version \in Versions :
                /\ Encode(armed, version)
                /\ burst' = IF armed THEN "armed" ELSE "none"
                /\ bv' = version
       ELSE UNCHANGED <<burst, bv>>
    /\ UNCHANGED <<maxV, placed, tv, close, declared, dv, content, fine>>

Check ==
    /\ burst = "armed"
    /\ burst' = "checking"
    /\ fine' = (fine /\ (bv <= Readable \/ unread))
    /\ UNCHANGED <<maxV, placed, tv, close, declared, dv, unread, content, bv>>

Key ==
    /\ burst = "checking"
    /\ burst' = "none"
    /\ UNCHANGED <<maxV, placed, tv, close, declared, dv, unread, content, bv, fine>>

Next == HearTraffic \/ HearStatus \/ Tick \/ Arm \/ Pass \/ Check \/ Key

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ maxV \in [Clients -> Versions] /\ tv \in [Clients -> Versions]
    /\ dv \in [Clients -> Versions] /\ close \in [Clients -> BOOLEAN]
    /\ placed \in [Clients -> 0..TrafficForget \cup {Gone}]
    /\ declared \in [Clients -> 0..StatusForget \cup {Gone}]
    /\ content \in Contents /\ burst \in Bursts /\ bv \in Versions

ReadableByEveryCloseClient == fine
=============================================================================
