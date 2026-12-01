---------------------------- MODULE SetupNotices ----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Quiet == [scope |-> None, key |-> None]
NoOut == [panel |-> None, cause |-> None]

VARIABLES support, resumed, build, installer, notice, failure, stage, trouble, pairFailure, saving, linked, said, out

vars == <<support, resumed, build, installer, notice, failure, stage, trouble, pairFailure, saving, linked, said, out>>

Init ==
    /\ support \in {"usb", "phone"}
    /\ resumed \in BOOLEAN
    /\ build \in BOOLEAN
    /\ installer = "idle" /\ notice = None /\ failure = None
    /\ stage = None /\ trouble = None /\ pairFailure = None /\ saving = FALSE
    /\ linked = FALSE /\ said = None /\ out = NoOut

Awaiting == stage = None /\ (installer = "written" \/ (installer = "idle" /\ resumed))
Verifies == installer = "written" \/ build

Panel ==
    CASE stage \in {"activating", "pairing"} -> "finish"
      [] stage = "aircraft" -> "aircraft"
      [] stage = "done" -> "done"
      [] Awaiting -> "connect"
      [] support = "phone" -> "phone"
      [] installer = "drive" -> "drive"
      [] OTHER -> "start"

Say(scope, key) == IF key = None THEN Quiet ELSE [scope |-> scope, key |-> key]

Message ==
    CASE Panel = "finish" -> Say("activation", trouble)
      [] Panel = "aircraft" -> IF said # None THEN Say("set", said) ELSE Say("pair", pairFailure)
      [] Panel = "connect" -> Say("setup", failure)
      [] Panel = "phone" -> IF Fix("phone") THEN Say("setup", failure) ELSE Quiet
      [] Panel \in {"start", "drive"} -> Say("setup", IF failure # None THEN failure ELSE notice)
      [] OTHER -> Quiet

Says(m) ==
    CASE m.scope = "pair" /\ m.key \in {"link_lost", "bravo_lost"} -> "go_lost_bravo"
      [] m.key = "unlinked" -> "partner_dropped"
      [] OTHER -> m.key

Expect(panel, cause) == out' = [panel |-> panel, cause |-> cause]

Install ==
    /\ Panel = "start" /\ support = "usb"
    /\ failure' = None
    /\ \/ \E k \in {"port_closed", "port_busy", "other_board"} : notice' = k /\ installer' = "idle" /\ Expect("start", k)
       \/ notice' = None /\ installer' = "drive" /\ out' = NoOut
    /\ UNCHANGED <<support, resumed, build, stage, trouble, pairFailure, saving, linked, said>>

ChooseDrive ==
    /\ Panel = "drive"
    /\ failure' = None
    /\ \/ \E k \in {"drive_closed", "download_failed", "write_failed"} : notice' = k /\ installer' = "drive" /\ Expect("drive", k)
       \/ notice' = None /\ installer' = "written" /\ out' = NoOut
    /\ UNCHANGED <<support, resumed, build, stage, trouble, pairFailure, saving, linked, said>>

Joined == stage' = "activating" /\ trouble' = None /\ linked' = TRUE

Connect ==
    /\ Panel \in {"connect", "phone"}
    /\ \/ failure' = "chooser_failed" /\ Expect(Panel, "chooser_failed") /\ UNCHANGED <<stage, trouble, linked>>
       \/ /\ failure' = CASE Fix("connect") -> "unreachable"
                          [] Panel = "connect" /\ Verifies -> "not_verified"
                          [] OTHER -> None
          /\ Expect(Panel, "unreachable") /\ UNCHANGED <<stage, trouble, linked>>
       \/ /\ Panel = "connect" /\ Verifies
          /\ failure' = "not_verified" /\ Expect(Panel, "not_verified") /\ UNCHANGED <<stage, trouble, linked>>
       \/ failure' = None /\ out' = NoOut /\ Joined
    /\ UNCHANGED <<support, resumed, build, installer, notice, pairFailure, saving, said>>

Activated ==
    /\ stage = "activating" /\ trouble = None /\ linked
    /\ \/ \E k \in {"cancelled", "server_daily_cap", "link_lost", "small_mtu"} :
          /\ trouble' = k /\ Expect("finish", k)
          /\ linked' = (k # "link_lost") /\ UNCHANGED stage
       \/ stage' \in {"pairing", "aircraft"} /\ out' = NoOut /\ UNCHANGED <<trouble, linked>>
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, pairFailure, saving, said>>

Retry ==
    /\ Panel = "finish" /\ trouble # None
    /\ Joined /\ out' = NoOut
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, pairFailure, saving, said>>

Paired ==
    /\ stage = "pairing"
    /\ stage' = "aircraft"
    /\ \/ pairFailure' = None /\ out' = NoOut
       \/ pairFailure' = "bravo_lost" /\ Expect("aircraft", "go_lost_bravo")
       \/ /\ pairFailure' = IF Fix("tango") THEN "unlinked" ELSE "link_lost"
          /\ Expect("aircraft", "partner_dropped")
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, trouble, saving, linked, said>>

Save ==
    /\ Panel = "aircraft" /\ ~saving
    /\ saving' = TRUE /\ said' = None /\ out' = NoOut
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, stage, trouble, pairFailure, linked>>

Saved ==
    /\ saving
    /\ \/ linked /\ stage' = "done" /\ saving' = FALSE /\ out' = NoOut /\ UNCHANGED <<said, linked>>
       \/ \E k \in {"timeout", "cancelled"} :
             /\ linked /\ said' = k /\ saving' = FALSE /\ Expect("aircraft", k) /\ UNCHANGED <<stage, linked>>
       \/ /\ linked' = FALSE /\ saving' = FALSE /\ UNCHANGED stage
          /\ said' = IF Fix("drop") \/ ~linked THEN "link_lost" ELSE None
          /\ Expect("aircraft", "link_lost")
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, trouble, pairFailure>>

Later ==
    /\ Panel = "aircraft" /\ ~saving
    /\ stage' = "done" /\ out' = NoOut
    /\ UNCHANGED <<support, resumed, build, installer, notice, failure, trouble, pairFailure, saving, linked, said>>

Rest == Panel = "done" /\ UNCHANGED vars

Next == Install \/ ChooseDrive \/ Connect \/ Activated \/ Retry \/ Paired \/ Save \/ Saved \/ Later \/ Rest

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ Panel \in {"start", "drive", "connect", "phone", "finish", "aircraft", "done"}
    /\ saving \in BOOLEAN /\ linked \in BOOLEAN

SaidOnPanel == out # NoOut /\ Panel = out.panel => Message # Quiet /\ Says(Message) = out.cause

QuietWhenDone == Panel = "done" => Message = Quiet

=============================================================================
