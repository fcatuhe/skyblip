----------------------------- MODULE BriefingTabs -----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

Transports == {"usb", "ble"}

VARIABLES t1, t2, tab1, work1, silent1, tab2, notice2, spoiled

vars == <<t1, t2, tab1, work1, silent1, tab2, notice2, spoiled>>

Init ==
    /\ t1 \in Transports
    /\ t2 \in Transports
    /\ tab1 \in {"connecting", "linked"}
    /\ work1 \in {"idle", "busy"} /\ (tab1 = "connecting" => work1 = "idle")
    /\ silent1 \in BOOLEAN /\ (silent1 => tab1 = "linked")
    /\ tab2 = "init"
    /\ notice2 = "none"
    /\ spoiled = FALSE

FailUnchecked ==
    /\ tab2' = "refused"
    /\ notice2' =
        IF t1 = "usb" /\ t2 = "usb"
        THEN IF Fix("usb_notice") THEN "other_tab_usb" ELSE "usb_unreachable_linux"
        ELSE "claimed"
    /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>

Tab1Connects ==
    /\ tab1 = "connecting"
    /\ tab1' = "linked"
    /\ UNCHANGED <<t1, t2, work1, silent1, tab2, notice2, spoiled>>

Tab1Wakes ==
    /\ silent1 /\ silent1' = FALSE
    /\ UNCHANGED <<t1, t2, tab1, work1, tab2, notice2, spoiled>>

Restore2 ==
    /\ tab2 = "init"
    /\ IF tab1 = "offline"
       THEN /\ tab2' = "linked" /\ notice2' = "none"
            /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
       ELSE IF Fix("restore_guard")
            THEN /\ tab2' = "restored" /\ notice2' = "none"
                 /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
            ELSE FailUnchecked

ClickConnect2 ==
    /\ tab2 \in {"restored", "refused"}
    /\ IF tab1 = "offline"
       THEN /\ tab2' = "linked" /\ notice2' = "none"
            /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
       ELSE IF silent1
            THEN IF Fix("timeout_refuse")
                 THEN /\ tab2' = "refused"
                      /\ notice2' = IF t1 = "usb" /\ t2 = "usb" THEN "other_tab_usb" ELSE "other_tab_busy"
                      /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
                 ELSE /\ tab2' = "linked" /\ notice2' = "none"
                      /\ spoiled' = (spoiled \/ work1 = "busy")
                      /\ UNCHANGED <<t1, t2, tab1, work1, silent1>>
            ELSE IF Fix("handoff")
                 THEN IF work1 = "busy"
                      THEN IF Fix("busy_guard")
                           THEN /\ tab2' = "refused" /\ notice2' = "other_tab_busy"
                                /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
                           ELSE /\ tab1' = "offline" /\ work1' = "idle"
                                /\ tab2' = "linked" /\ notice2' = "none"
                                /\ spoiled' = TRUE
                                /\ UNCHANGED <<t1, t2, silent1>>
                      ELSE IF tab1 = "connecting" /\ ~Fix("cancel_connect")
                           THEN /\ tab2' = "linked" /\ notice2' = "none"
                                /\ UNCHANGED <<t1, t2, tab1, work1, silent1, spoiled>>
                           ELSE /\ tab1' = "offline" /\ tab2' = "linked" /\ notice2' = "none"
                                /\ UNCHANGED <<t1, t2, work1, silent1, spoiled>>
                 ELSE FailUnchecked

Tab1Finishes ==
    /\ tab1 = "linked" /\ work1 = "busy"
    /\ work1' = "idle"
    /\ UNCHANGED <<t1, t2, tab1, silent1, tab2, notice2, spoiled>>

Tab1Leaves ==
    /\ tab1 = "linked" /\ work1 = "idle" /\ ~silent1
    /\ tab1' = "offline"
    /\ UNCHANGED <<t1, t2, work1, silent1, tab2, notice2, spoiled>>

Rest == tab2 = "linked" /\ UNCHANGED vars

Next ==
    \/ Tab1Connects
    \/ Tab1Wakes
    \/ Restore2
    \/ ClickConnect2
    \/ Tab1Finishes
    \/ Tab1Leaves
    \/ Rest

Spec == Init /\ [][Next]_vars

FairSpec ==
    /\ Spec
    /\ WF_vars(Restore2)
    /\ WF_vars(Tab1Connects)
    /\ WF_vars(Tab1Wakes)
    /\ WF_vars(Tab1Finishes)
    /\ SF_vars(ClickConnect2)

TypeOK ==
    /\ t1 \in Transports /\ t2 \in Transports
    /\ tab1 \in {"connecting", "linked", "offline"}
    /\ work1 \in {"idle", "busy"}
    /\ silent1 \in BOOLEAN
    /\ tab2 \in {"init", "restored", "linked", "refused"}
    /\ notice2 \in {"none", "other_tab_busy", "other_tab_usb", "usb_unreachable_linux", "claimed"}
    /\ spoiled \in BOOLEAN

SingleOwner == ~(tab1 = "linked" /\ tab2 = "linked")

NoStolenWork == ~spoiled

NoMisleadingPermissionError == notice2 # "usb_unreachable_linux"

NoFalseClaimed == notice2 # "claimed"

TabTwoSettles == <>(tab2 = "linked")

=============================================================================
