---------------------------- MODULE BravoAddress ----------------------------
CONSTANTS Rules, Addresses

Unset == 0
Addr == {Unset} \cup Addresses

VARIABLES goAddr, up, bravoAddr, fromGo, warnPaired, warnSet

vars == <<goAddr, up, bravoAddr, fromGo, warnPaired, warnSet>>

Adopt(a) ==
    IF a = Unset /\ ("clear" \notin Rules \/ ~fromGo) THEN <<bravoAddr, fromGo>>
    ELSE <<a, a # Unset>>

Init ==
    /\ goAddr \in Addr /\ up = FALSE
    /\ bravoAddr \in Addr /\ fromGo = FALSE
    /\ warnPaired = FALSE /\ warnSet = FALSE

-----------------------------------------------------------------------------

Switch ==
    /\ \E a \in Addr \ {goAddr} : goAddr' = a
    /\ UNCHANGED <<up, bravoAddr, fromGo, warnPaired, warnSet>>

Connect ==
    /\ ~up
    /\ up' = TRUE
    /\ bravoAddr' = Adopt(goAddr)[1] /\ fromGo' = Adopt(goAddr)[2]
    /\ UNCHANGED <<goAddr, warnPaired, warnSet>>

Drop ==
    /\ up
    /\ up' = FALSE
    /\ IF "down" \in Rules THEN warnPaired' = FALSE /\ warnSet' = FALSE
       ELSE UNCHANGED <<warnPaired, warnSet>>
    /\ UNCHANGED <<goAddr, bravoAddr, fromGo>>

Claim ==
    /\ up
    /\ bravoAddr' = Adopt(goAddr)[1] /\ fromGo' = Adopt(goAddr)[2]
    /\ <<bravoAddr', fromGo'>> # <<bravoAddr, fromGo>>
    /\ UNCHANGED <<goAddr, up, warnPaired, warnSet>>

Health ==
    /\ up
    /\ warnPaired' = TRUE /\ warnSet' = (bravoAddr # Unset)
    /\ <<warnPaired', warnSet'>> # <<warnPaired, warnSet>>
    /\ UNCHANGED <<goAddr, up, bravoAddr, fromGo>>

BriefingSetsBravo ==
    /\ \E a \in Addr : bravoAddr' = a
    /\ fromGo' = FALSE
    /\ UNCHANGED <<goAddr, up, warnPaired, warnSet>>

Next == Switch \/ Connect \/ Drop \/ Claim \/ Health \/ BriefingSetsBravo

Spec == Init /\ [][Next]_vars /\ SF_vars(Claim) /\ SF_vars(Health)

-----------------------------------------------------------------------------

TypeOK ==
    /\ goAddr \in Addr /\ up \in BOOLEAN /\ bravoAddr \in Addr /\ fromGo \in BOOLEAN
    /\ warnPaired \in BOOLEAN /\ warnSet \in BOOLEAN

FromGoMeansSet == fromGo => bravoAddr # Unset

Holds == IF goAddr = Unset THEN ~fromGo ELSE bravoAddr = goAddr

Warning == warnPaired /\ ~warnSet /\ goAddr = Unset
NoAddressAnywhere == up /\ bravoAddr = Unset /\ goAddr = Unset

BravoFollows == []<>up => \A a \in Addr : (goAddr = a) ~> (goAddr # a \/ Holds)

WarningFollows ==
    \A s \in BOOLEAN : (NoAddressAnywhere = s) ~> (NoAddressAnywhere # s \/ Warning = s)

=============================================================================
