------------------------- MODULE ActivationNotices -------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Working == {"asking", "confirming", "registering"}

VARIABLES linked, activator, said, failure, unitNotice, out

vars == <<linked, activator, said, failure, unitNotice, out>>

Init ==
    /\ linked = FALSE /\ activator = "offline"
    /\ said = None /\ failure = None /\ unitNotice = None /\ out = None

Notice ==
    CASE linked /\ said # None -> said
      [] failure # None -> failure
      [] OTHER -> unitNotice

Message == IF linked /\ activator \in Working THEN "working" ELSE Notice

Find ==
    /\ ~linked
    /\ \/ failure' = "chooser_failed" /\ out' = "chooser_failed" /\ UNCHANGED <<linked, unitNotice>>
       \/ failure' = None /\ unitNotice' = "unreachable" /\ out' = "unreachable" /\ UNCHANGED linked
       \/ failure' = None /\ unitNotice' = None /\ linked' = TRUE /\ out' = None
    /\ UNCHANGED <<activator, said>>

Opens ==
    /\ linked /\ activator = "offline"
    /\ activator' = "ready" /\ said' = None
    /\ UNCHANGED <<linked, failure, unitNotice, out>>

Activate ==
    /\ linked /\ activator = "ready" /\ said \notin {"cancelled", "small_mtu"}
    /\ activator' = "asking" /\ said' = None /\ out' = None
    /\ UNCHANGED <<linked, failure, unitNotice>>

Answer ==
    /\ linked /\ activator \in Working
    /\ \/ activator = "asking" /\ activator' = "confirming" /\ UNCHANGED <<said, out>>
       \/ activator \in {"asking", "confirming"} /\ activator' = "registering" /\ UNCHANGED <<said, out>>
       \/ \E k \in {"cancelled", "small_mtu", "server_daily_cap", "expired"} :
             activator' = "ready" /\ said' = k /\ out' = k
    /\ UNCHANGED <<linked, failure, unitNotice>>

Drop ==
    /\ linked
    /\ linked' = FALSE /\ activator' = "offline"
    /\ said' = IF activator \in Working THEN "link_lost" ELSE said
    /\ out' = IF activator \in Working THEN "link_lost" ELSE None
    /\ failure' = IF Fix("activator") /\ activator \in Working THEN "link_lost" ELSE failure
    /\ UNCHANGED unitNotice

Reconnect ==
    /\ linked /\ said \in {"cancelled", "small_mtu"}
    /\ activator' = "ready" /\ said' = None /\ out' = None
    /\ UNCHANGED <<linked, failure, unitNotice>>

Next == Find \/ Opens \/ Activate \/ Answer \/ Drop \/ Reconnect

Spec == Init /\ [][Next]_vars

TypeOK == activator \in {"offline", "ready"} \cup Working

SaidOnPage == out # None => Message = out

=============================================================================
