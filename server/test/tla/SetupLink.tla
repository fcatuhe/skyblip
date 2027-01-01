----------------------------- MODULE SetupLink -----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Quiet == [key |-> None, via |-> None, about |-> None]
Say(k, v, a) == [key |-> k, via |-> v, about |-> a]
Others == {"none", "partner", "claimed", "stranger"}

VARIABLES tier, image, kind, blocked, near, narrow, other,
          granted, starts, cable, pulled, boot, link, phone, handed,
          stage, picking, notice, owed

world == <<tier, image, kind, blocked, near, narrow, other>>
vars == <<world, granted, starts, cable, pulled, boot, link, phone, handed, stage, picking, notice, owed>>

HasUsb == tier \in {"both", "usb"}
HasBle == tier \in {"both", "ble"}

Init ==
    /\ tier \in {"both", "usb", "ble", "none"}
    /\ image \in {"old", "new"}
    /\ kind \in {"new_go", "go", "bravo"}
    /\ granted \in BOOLEAN /\ (granted => HasUsb)
    /\ blocked \in BOOLEAN /\ (blocked => HasUsb)
    /\ near \in BOOLEAN /\ (~near => tier = "both")
    /\ narrow \in BOOLEAN /\ (narrow => tier = "both" /\ kind = "new_go")
    /\ other \in Others /\ (~HasUsb => other \in {"none", "partner"})
    /\ starts \in BOOLEAN /\ (~starts => HasUsb)
    /\ cable = TRUE /\ pulled = FALSE /\ link = None /\ phone = "none" /\ handed = FALSE
    /\ boot = IF HasUsb THEN "down" ELSE "up"
    /\ stage = CASE HasUsb -> "start" [] tier = "ble" -> "connect" [] OTHER -> "elsewhere"
    /\ picking = None /\ notice = Quiet /\ owed = Quiet

Up == boot = "up" /\ starts
Port == HasUsb /\ cable /\ Up /\ image = "new"

FailedHere == notice # Quiet

ConnectWays ==
    (IF HasUsb /\ (Fix("image") => image = "new") /\ (~HasBle \/ FailedHere \/ ~Fix("ble_first")) THEN {"usb"} ELSE {})
    \cup (IF HasBle THEN {"ble"} ELSE {})
    \cup (IF HasUsb /\ ~HasBle /\ (FailedHere \/ (Fix("image") /\ image = "old") \/ (Fix("choice") /\ image = "new")) THEN {"phone"} ELSE {})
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
    /\ stage' = "connect" /\ boot' = "down" /\ link' = None /\ phone' = "none" /\ handed' = FALSE
    /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, picking>>

Boots ==
    /\ stage # "start" /\ boot = "down"
    /\ boot' = "up"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, link, phone, handed, stage, picking, notice, owed>>

FleetLinks ==
    /\ ~Fix("asks") /\ Port /\ granted /\ ~blocked /\ link = None
    /\ stage \in {"connect", "activating", "done"}
    /\ link' = "usb"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, phone, handed, stage, picking, notice, owed>>

Click(v) ==
    /\ v \in Ways \cap {"usb", "ble"}
    /\ picking' = v
    /\ IF stage = "activating" /\ v = "usb" /\ notice.via = "ble"
       THEN UNCHANGED <<notice, owed>>
       ELSE notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed, stage>>

Joins(v) ==
    /\ link' = v
    /\ IF stage = "activating"
       THEN /\ picking' = None /\ UNCHANGED stage
            /\ IF v = "usb" /\ notice.via = "ble" /\ ~Fix("reenter")
               THEN UNCHANGED <<notice, owed>>
               ELSE notice' = Quiet /\ owed' = Quiet
       ELSE Onboard

PickUsb ==
    /\ picking = "usb" /\ Port
    /\ granted' = TRUE
    /\ IF blocked
       THEN Fails(Say("usb_unreachable", "usb", "mine"), Say("usb_unreachable", "usb", "mine")) /\ UNCHANGED <<link, stage>>
       ELSE Joins("usb")
    /\ UNCHANGED <<world, starts, cable, pulled, boot, phone, handed>>

PickWrong ==
    /\ picking = "usb" /\ other \in {"claimed", "stranger"}
    /\ LET n == Say(IF other = "claimed" THEN "claimed" ELSE "not_verified", None, "picked") IN Fails(n, n)
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed, stage>>

BleJoins ==
    /\ picking = "ble" /\ Up /\ near
    /\ Joins("ble")
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, phone, handed>>

BleFails ==
    /\ picking = "ble" /\ Up
    /\ Fails(Say("unreachable", "ble", "mine"), Say("unreachable", "ble", "mine"))
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed, stage>>

Close ==
    /\ picking # None
    /\ Fails(Say("not_listed", picking, "mine"), Say("not_listed", picking, "mine"))
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed, stage>>

ScanConnect ==
    /\ stage = "connect" /\ "phone" \in Ways /\ boot = "up"
    /\ IF starts
       THEN /\ stage' = "phone" /\ phone' = IF link = None THEN "linked" ELSE "refused"
            /\ notice' = Quiet /\ owed' = Quiet
       ELSE Fails(Say("not_listed", "ble", "mine"), Say("not_listed", "ble", "mine")) /\ UNCHANGED <<stage, phone>>
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, handed, picking>>

UsePhone ==
    /\ stage = "activating" /\ "phone" \in Ways /\ Up
    /\ stage' = "phone"
    /\ link' = IF Fix("release") THEN None ELSE link
    /\ phone' = IF Fix("release") \/ link = None THEN "linked" ELSE "refused"
    /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, handed, picking>>

HandOff ==
    /\ stage = "done" /\ tier = "both" /\ ~handed
    /\ handed' = TRUE
    /\ link' = IF Fix("release") THEN None ELSE link
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, phone, stage, picking, notice, owed>>

ScanDone ==
    /\ stage = "done" /\ handed /\ phone = "none"
    /\ phone' = IF link = None THEN "linked" ELSE "refused"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, handed, stage, picking, notice, owed>>

Again ==
    /\ "again" \in Ways /\ cable
    /\ stage' = "start" /\ starts' = TRUE /\ link' = None /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, granted, cable, pulled, boot, phone, handed, picking>>

Activated ==
    /\ stage = "activating" /\ link # None /\ ~FailedHere /\ picking = None
    /\ \/ /\ ~(link = "ble" /\ narrow)
          /\ stage' = IF other = "partner" THEN "pairing" ELSE "aircraft"
          /\ UNCHANGED <<picking, notice, owed>>
       \/ /\ link = "ble" /\ narrow
          /\ Fails(Say("small_mtu", "ble", "mine"), Say("small_mtu", "ble", "mine")) /\ UNCHANGED stage
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed>>

Lost(v) == Say("link_lost", v, "mine")

Unplug ==
    /\ HasUsb /\ cable /\ ~pulled /\ stage \in {"connect", "activating", "pairing", "aircraft"}
    /\ cable' = FALSE /\ pulled' = TRUE
    /\ link' = IF link = "usb" THEN None ELSE link
    /\ IF link = "usb" /\ stage = "activating"
       THEN Fails(Lost("usb"), Lost(IF Fix("words") THEN "usb" ELSE "ble"))
       ELSE UNCHANGED <<picking, notice, owed>>
    /\ UNCHANGED <<world, granted, starts, boot, phone, handed, stage>>

Replug ==
    /\ ~cable /\ cable' = TRUE
    /\ UNCHANGED <<world, granted, starts, pulled, boot, link, phone, handed, stage, picking, notice, owed>>

Settles ==
    /\ \/ stage = "pairing" /\ stage' = "aircraft"
       \/ stage = "aircraft" /\ stage' = "done"
    /\ UNCHANGED <<world, granted, starts, cable, pulled, boot, link, phone, handed, picking, notice, owed>>

Rest == stage \in {"done", "phone", "elsewhere"} /\ UNCHANGED vars

Next ==
    \/ Install \/ Boots \/ FleetLinks
    \/ Click("usb") \/ Click("ble") \/ PickUsb \/ PickWrong \/ BleJoins \/ BleFails \/ Close
    \/ ScanConnect \/ UsePhone \/ HandOff \/ ScanDone \/ Again
    \/ Activated \/ Unplug \/ Replug \/ Settles \/ Rest

Spec == Init /\ [][Next]_vars

FairSpec ==
    /\ Spec
    /\ WF_vars(Install) /\ SF_vars(Boots) /\ WF_vars(Replug) /\ WF_vars(Settles) /\ SF_vars(Activated)
    /\ SF_vars(Click("usb")) /\ SF_vars(Click("ble")) /\ WF_vars(Close)
    /\ SF_vars(PickUsb) /\ SF_vars(BleJoins) /\ SF_vars(ScanConnect) /\ SF_vars(UsePhone) /\ SF_vars(Again)

TypeOK ==
    /\ stage \in {"start", "connect", "activating", "pairing", "aircraft", "done", "phone", "elsewhere"}
    /\ link \in {None, "usb", "ble"} /\ picking \in {None, "usb", "ble"}
    /\ phone \in {"none", "linked", "refused"} /\ handed \in BOOLEAN

NoDeadEnd == Ways # {} /\ FailedHere => Ways \cap Works # {}

NoBrokenAction == ("usb" \in Ways => HasUsb /\ image = "new") /\ ("ble" \in Ways => HasBle)

BluetoothFirst == stage = "connect" /\ HasBle /\ ~FailedHere => "usb" \notin ConnectWays

NothingOpensUnasked == stage = "connect" /\ picking = None => link = None

PhoneGetsTheClaim == phone # "refused"

BothOffered ==
    stage = "connect" /\ picking = None /\ HasUsb /\ ~HasBle /\ image = "new" => {"usb", "phone"} \subseteq Ways

AccurateNotice ==
    /\ owed # Quiet => notice = owed
    /\ notice.key = "not_listed" /\ notice.via = "usb" => image = "new"

CableBeforePhone == notice.key = "small_mtu" /\ "usb" \in Works /\ picking = None => "usb" \in Ways

UsbSwitchActivates == stage = "activating" /\ link = "usb" /\ picking = None => notice.via # "ble"

Finishes == <>(stage \in {"done", "phone", "elsewhere"})

=============================================================================
