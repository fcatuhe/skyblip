----------------------------- MODULE SetupLink -----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Quiet == [key |-> None, via |-> None, about |-> None]
Say(k, v, a) == [key |-> k, via |-> v, about |-> a]
Others == {"none", "partner", "sibling", "claimed", "stranger", "uploading", "recovering"}

VARIABLES tier, was, image, kind, tagged, blocked, near, narrow, other,
          granted, starts, cable, pulled, boot, link, bystander, before,
          stage, tried, picking, notice, owed

world == <<tier, was, image, kind, tagged, blocked, near, narrow, other>>
vars == <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage, tried, picking, notice, owed>>

HasUsb == tier \in {"both", "usb"}
HasBle == tier \in {"both", "ble"}

Init ==
    /\ tier \in {"both", "usb", "ble", "none"}
    /\ was \in {"pre", "old", "new"} /\ image \in {"old", "new"}
    /\ kind \in {"new_go", "go", "bravo"}
    /\ tagged \in BOOLEAN /\ (was = "old" => ~tagged)
    /\ granted \in BOOLEAN /\ (granted => was = "new" /\ HasUsb)
    /\ blocked \in BOOLEAN /\ (blocked => HasUsb)
    /\ near \in BOOLEAN /\ (~near => tier = "both")
    /\ narrow \in BOOLEAN /\ (narrow => tier = "both" /\ kind = "new_go")
    /\ other \in Others /\ (~HasUsb => other \in {"none", "partner"})
    /\ starts \in BOOLEAN /\ (~starts => HasUsb)
    /\ cable = TRUE /\ pulled = FALSE /\ link = None /\ bystander = "asis" /\ before = TRUE
    /\ boot = IF HasUsb THEN "down" ELSE "up"
    /\ stage = CASE HasUsb -> "start" [] tier = "ble" -> "connect" [] OTHER -> "elsewhere"
    /\ tried = FALSE /\ picking = None /\ notice = Quiet /\ owed = Quiet

Up == boot = "up" /\ starts
Port == HasUsb /\ cable /\ Up /\ image = "new"

FailedHere == notice # Quiet

ConnectWays ==
    (IF HasUsb /\ (Fix("image") => image = "new") THEN {"usb"} ELSE {})
    \cup (IF HasBle THEN {"ble"} ELSE {})
    \cup (IF HasUsb /\ ~HasBle /\ (FailedHere \/ (Fix("image") /\ image = "old")) THEN {"phone"} ELSE {})
    \cup (IF HasUsb /\ notice.key \in {"not_listed", "not_verified"} THEN {"again"} ELSE {})
    \cup (IF Fix("ways") /\ HasUsb /\ FailedHere THEN {"phone", "again"} ELSE {})

FinishWays ==
    (IF HasUsb /\ image = "new" /\ (~HasBle \/ Fix("cable")) THEN {"usb"} ELSE {})
    \cup (IF HasBle THEN {"ble"} ELSE {})
    \cup (IF notice.key = "small_mtu" \/ (Fix("ways") /\ HasUsb) THEN {"phone"} ELSE {})

Ways ==
    CASE stage = "connect" /\ picking = None -> ConnectWays
      [] stage = "activating" /\ FailedHere /\ picking = None -> FinishWays
      [] OTHER -> {}

Works ==
    (IF HasUsb /\ image = "new" /\ starts /\ ~blocked THEN {"usb"} ELSE {})
    \cup (IF HasBle /\ near /\ starts /\ ~narrow THEN {"ble"} ELSE {})
    \cup (IF starts THEN {"phone"} ELSE {"again"})

Onboard ==
    /\ stage' = CASE kind = "new_go" -> "activating" [] other = "partner" -> "pairing" [] OTHER -> "aircraft"
    /\ notice' = Quiet /\ owed' = Quiet /\ picking' = None

Fails(n, said) == notice' = said /\ owed' = n /\ picking' = None

Install ==
    /\ stage = "start"
    /\ stage' = "connect" /\ boot' = "down" /\ link' = None /\ tried' = FALSE /\ before' = TRUE
    /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, bystander, picking>>

Boots ==
    /\ stage # "start" /\ boot = "down"
    /\ boot' = "up"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, link, bystander, before, stage, tried, picking, notice, owed>>

Held == other \in {"uploading", "recovering"} /\ bystander = "asis" /\ ~Fix("defer")
FleetReady == Port /\ granted /\ ~blocked /\ link = None /\ ~Held

FleetLinks ==
    /\ FleetReady /\ stage \in {"connect", "activating"}
    /\ link' = "usb"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, bystander, before, stage, tried, picking, notice, owed>>

Waiting == stage = "connect" /\ picking = None /\ HasUsb /\ ~tried /\ notice = Quiet
SetupReady == stage = "connect" /\ picking = None /\ link = "usb" /\ (Fix("late") \/ Waiting)

SetupTakes ==
    /\ SetupReady
    /\ tried' = TRUE /\ Onboard
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before>>

SetupTriesOther ==
    /\ Waiting
    /\ \/ /\ other = "claimed" /\ ~Fix("mine")
          /\ Fails(Quiet, Say("claimed", None, "other")) /\ UNCHANGED bystander
       \/ /\ other \in {"stranger", "sibling"} /\ ~tagged /\ ~Fix("mine")
          /\ other = "sibling" => ~before
          /\ Fails(Quiet, Say("not_verified", None, "other")) /\ bystander' = "kicked"
       \/ /\ other = "uploading" /\ bystander = "asis" /\ ~Fix("automatic")
          /\ bystander' = "lost" /\ UNCHANGED <<picking, notice, owed>>
    /\ tried' = TRUE
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, before, stage>>

SetupTriesMine ==
    /\ Waiting /\ Port /\ granted /\ blocked
    /\ tried' = TRUE
    /\ Fails(Say("usb_unreachable", "usb", "mine"), Say("usb_unreachable", "usb", "mine"))
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage>>

Click(v) ==
    /\ v \in Ways \cap {"usb", "ble"}
    /\ picking' = v /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage, tried>>

Joins(v) ==
    /\ link' = v
    /\ IF stage = "activating" THEN notice' = Quiet /\ owed' = Quiet /\ picking' = None /\ UNCHANGED stage ELSE Onboard

PickUsb ==
    /\ picking = "usb" /\ Port
    /\ granted' = TRUE
    /\ IF blocked
       THEN Fails(Say("usb_unreachable", "usb", "mine"), Say("usb_unreachable", "usb", "mine")) /\ UNCHANGED <<link, stage>>
       ELSE Joins("usb")
    /\ UNCHANGED <<world, starts, cable, pulled, boot, bystander, before, tried>>

PickWrong ==
    /\ picking = "usb" /\ other \in {"claimed", "stranger"}
    /\ LET n == Say(IF other = "claimed" THEN "claimed" ELSE "not_verified", None, "picked") IN Fails(n, n)
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage, tried>>

BleJoins ==
    /\ picking = "ble" /\ Up /\ near
    /\ Joins("ble")
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, bystander, before, tried>>

BleFails ==
    /\ picking = "ble" /\ Up
    /\ Fails(Say("unreachable", "ble", "mine"), Say("unreachable", "ble", "mine"))
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage, tried>>

Close ==
    /\ picking # None
    /\ IF Fix("late") /\ link = "usb"
       THEN IF stage = "connect" THEN Onboard ELSE picking' = None /\ UNCHANGED <<stage, notice, owed>>
       ELSE Fails(Say("not_listed", picking, "mine"), Say("not_listed", picking, "mine")) /\ UNCHANGED stage
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, tried>>

ToPhone ==
    /\ "phone" \in Ways
    /\ stage' = "phone" /\ link' = None /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, bystander, before, tried, picking>>

Again ==
    /\ "again" \in Ways /\ cable
    /\ stage' = "start" /\ starts' = TRUE /\ link' = None /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, cable, pulled, boot, bystander, before, tried, picking>>

Activated ==
    /\ stage = "activating" /\ link # None /\ ~FailedHere /\ picking = None
    /\ \/ /\ ~(link = "ble" /\ narrow)
          /\ stage' = IF other = "partner" THEN "pairing" ELSE "aircraft"
          /\ UNCHANGED <<picking, notice, owed>>
       \/ /\ link = "ble" /\ narrow
          /\ Fails(Say("small_mtu", "ble", "mine"), Say("small_mtu", "ble", "mine")) /\ UNCHANGED stage
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, tried>>

Rejoined ==
    /\ stage = "activating" /\ link = "usb" /\ FailedHere
    /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, stage, tried, picking>>

Lost(v) == Say("link_lost", v, "mine")

Unplug ==
    /\ HasUsb /\ cable /\ ~pulled /\ stage \in {"connect", "activating", "pairing", "aircraft"}
    /\ cable' = FALSE /\ pulled' = TRUE
    /\ link' = IF link = "usb" THEN None ELSE link
    /\ IF link = "usb" /\ stage = "activating"
       THEN Fails(Lost("usb"), Lost(IF Fix("words") THEN "usb" ELSE "ble"))
       ELSE UNCHANGED <<picking, notice, owed>>
    /\ UNCHANGED <<world, granted, starts, boot, bystander, before, stage, tried>>

Replug ==
    /\ ~cable /\ cable' = TRUE
    /\ UNCHANGED <<world, granted, starts, pulled, boot, link, bystander, before, stage, tried, picking, notice, owed>>

Reload ==
    /\ HasUsb /\ stage = "connect" /\ picking = None /\ before
    /\ before' = Fix("mine") /\ tried' = FALSE /\ notice' = Quiet /\ owed' = Quiet /\ link' = None
    /\ before # before'
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, bystander, stage, picking>>

Settles ==
    /\ \/ stage = "pairing" /\ stage' = "aircraft"
       \/ stage = "aircraft" /\ stage' = "done"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, bystander, before, tried, picking, notice, owed>>

Rest == stage \in {"done", "phone", "elsewhere"} /\ UNCHANGED vars

Next ==
    \/ Install \/ Boots \/ FleetLinks \/ SetupTakes \/ SetupTriesOther \/ SetupTriesMine
    \/ Click("usb") \/ Click("ble") \/ PickUsb \/ PickWrong \/ BleJoins \/ BleFails \/ Close \/ ToPhone \/ Again
    \/ Activated \/ Rejoined \/ Unplug \/ Replug \/ Reload \/ Settles \/ Rest

Spec == Init /\ [][Next]_vars

FairSpec ==
    /\ Spec
    /\ WF_vars(Install) /\ WF_vars(Boots) /\ WF_vars(FleetLinks) /\ WF_vars(SetupTakes)
    /\ WF_vars(Rejoined) /\ WF_vars(Replug) /\ WF_vars(Settles) /\ SF_vars(Activated)
    /\ SF_vars(Click("usb")) /\ SF_vars(Click("ble")) /\ WF_vars(Close)
    /\ SF_vars(PickUsb) /\ SF_vars(BleJoins) /\ SF_vars(ToPhone) /\ SF_vars(Again)

TypeOK ==
    /\ stage \in {"start", "connect", "activating", "pairing", "aircraft", "done", "phone", "elsewhere"}
    /\ link \in {None, "usb", "ble"} /\ picking \in {None, "usb", "ble"}
    /\ bystander \in {"asis", "kicked", "lost"}

NoDeadEnd == Ways # {} /\ FailedHere => Ways \cap Works # {}

NoBrokenAction == ("usb" \in Ways => HasUsb /\ image = "new") /\ ("ble" \in Ways => HasBle)

NoLostWork == bystander # "lost"

NoWrongUnit == notice.about # "other" /\ bystander # "kicked"

NoStrandedUnit ==
    stage = "connect" /\ picking = None /\ Port /\ granted /\ ~blocked => FleetReady \/ SetupReady

AccurateNotice ==
    /\ owed # Quiet => notice = owed
    /\ notice.key = "not_listed" /\ notice.via = "usb" => image = "new"

CableBeforePhone == notice.key = "small_mtu" /\ "usb" \in Works /\ picking = None => "usb" \in Ways

Finishes == <>(stage \in {"done", "phone", "elsewhere"})

=============================================================================
