----------------------------- MODULE LinkChoice -----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Pages == {"home", "device", "activate", "tango"}
Quiet == [key |-> None, via |-> None]
Say(k, v) == [key |-> k, via |-> v]

VARIABLES tier, fixable, firmware, kind, known, stray,
          page, cable, granted, blocked, near, claim, link, held, away, work, spoiled,
          picking, tried, notice, owed, shown

world == <<tier, fixable, firmware, kind, known, stray>>
air == <<cable, granted, blocked, near, claim>>
joined == <<link, held, away, work, spoiled>>
said == <<tried, notice, owed>>
vars == <<world, page, air, joined, picking, said, shown>>

HasUsb == tier \in {"both", "usb"}
HasBle == tier \in {"both", "ble"}

Init ==
    /\ tier \in {"both", "usb", "ble", "none"}
    /\ fixable \in BOOLEAN /\ (fixable => ~HasBle)
    /\ firmware \in {"pre", "old", "new"}
    /\ kind \in {"new_go", "go", "bravo"}
    /\ known \in BOOLEAN /\ (known => firmware # "pre" /\ kind # "new_go")
    /\ stray \in BOOLEAN /\ (stray => HasUsb)
    /\ page \in Pages /\ (page = "activate" <=> kind = "new_go")
    /\ (page = "device" => known) /\ (page = "tango" => tier # "none")
    /\ cable \in BOOLEAN /\ near \in BOOLEAN
    /\ granted \in BOOLEAN /\ (granted => HasUsb /\ firmware = "new")
    /\ blocked \in BOOLEAN /\ (blocked => HasUsb)
    /\ claim \in {None, "external"} /\ (claim # None => firmware # "pre")
    /\ link = None /\ held = FALSE /\ away = None /\ work = "idle" /\ spoiled = FALSE
    /\ picking = None /\ tried = FALSE /\ notice = Quiet /\ owed = Quiet /\ shown = None

TooOld == known /\ firmware = "old"
UsbWay == HasUsb /\ (Fix("known") => ~TooOld)

Buttons ==
    IF link # None \/ picking # None \/ page \notin Pages THEN {}
    ELSE (IF UsbWay /\ (~HasBle \/ (Fix("ways") /\ tried) \/ ~Fix("ble_first")) THEN {"usb"} ELSE {})
         \cup (IF HasBle THEN {"ble"} ELSE {})

Links ==
    (IF HasUsb /\ page = "home" THEN {"setup"} ELSE {})
    \cup (IF HasUsb /\ Fix("ways") /\ (tried \/ (TooOld /\ ~HasBle)) THEN {"setup"} ELSE {})
    \cup (IF fixable /\ (~HasUsb \/ Fix("checklist")) THEN {"flag"} ELSE {})
    \cup (IF notice.key = "usb_unreachable" THEN {"access"} ELSE {})
    \cup (IF ~HasUsb /\ ((~HasBle /\ ~fixable) \/ (HasBle /\ page = "home") \/ (Fix("ways") /\ tried)) THEN {"elsewhere"} ELSE {})

Offers == Buttons \cup Links

Works ==
    (IF HasUsb /\ firmware = "new" /\ notice.key # "usb_unreachable" THEN {"usb"} ELSE {})
    \cup (IF HasBle /\ firmware # "pre" THEN {"ble"} ELSE {})
    \cup (IF fixable /\ (firmware # "pre" \/ ~HasUsb) THEN {"flag"} ELSE {})
    \cup (IF HasUsb /\ blocked /\ firmware = "new" THEN {"access"} ELSE {})
    \cup (IF HasUsb THEN {"setup"} ELSE {})
    \cup (IF ~HasUsb THEN {"elsewhere"} ELSE {})

Stuck == page \in Pages /\ tried /\ link = None /\ picking = None

Silent == page = "tango" /\ ~Fix("partner")
Fails(n) == tried' = TRUE /\ owed' = n /\ notice' = IF Silent THEN Quiet ELSE n
Clear == tried' = FALSE /\ owed' = Quiet /\ notice' = Quiet

Click(v) ==
    /\ v \in Buttons /\ work = "idle"
    /\ picking' = v /\ notice' = Quiet /\ owed' = Quiet
    /\ UNCHANGED <<world, page, air, joined, tried, shown>>

Joins(v) == link' = v /\ held' = (held \/ v = "ble") /\ away' = None /\ shown' = "unit" /\ Clear

PickUsb ==
    /\ picking = "usb" /\ cable /\ firmware = "new"
    /\ picking' = None /\ granted' = TRUE
    /\ IF ~blocked /\ claim = None THEN Joins("usb")
       ELSE /\ Fails(IF blocked THEN Say("usb_unreachable", "usb") ELSE Say("claimed", None))
            /\ shown' = "dead" /\ UNCHANGED <<link, held, away>>
    /\ UNCHANGED <<world, page, cable, blocked, near, claim, work, spoiled>>

PickStray ==
    /\ picking = "usb" /\ stray /\ page # "home"
    /\ picking' = None
    /\ IF page = "activate" /\ ~Fix("product")
       THEN shown' = "stray" /\ Clear
       ELSE /\ tried' = TRUE /\ owed' = Say("other_unit", None) /\ UNCHANGED shown
            /\ notice' = IF Fix("other") THEN Say("other_unit", None) ELSE Quiet
    /\ UNCHANGED <<world, page, air, joined>>

BleJoins ==
    /\ picking = "ble" /\ near /\ firmware # "pre" /\ claim = None
    /\ picking' = None /\ Joins("ble")
    /\ UNCHANGED <<world, page, air, work, spoiled>>

BleFails ==
    /\ picking = "ble" /\ near /\ firmware # "pre"
    /\ picking' = None
    /\ Fails(IF claim = None THEN Say("unreachable", "ble") ELSE Say("claimed", None))
    /\ UNCHANGED <<world, page, air, joined, shown>>

Close ==
    /\ picking # None
    /\ picking' = None /\ tried' = TRUE /\ owed' = Say("not_listed", picking)
    /\ notice' = IF Fix("closed") THEN Say("not_listed", picking) ELSE Quiet
    /\ UNCHANGED <<world, page, air, joined, shown>>

Auto == HasUsb /\ granted /\ firmware = "new" /\ ~blocked /\ claim = None
Guarded == work \in {"uploading", "rebooting"} \/ (Fix("activator") /\ work = "activating")

UsbTakes ==
    /\ link' = "usb" /\ away' = None /\ picking' = None /\ Clear
    /\ spoiled' = (spoiled \/ work = "activating")
    /\ work' = "idle" /\ UNCHANGED held
    /\ shown' = IF shown \in {"dead", "stray"} /\ ~Fix("candidate") THEN shown ELSE "unit"

PlugIn ==
    /\ ~cable /\ cable' = TRUE
    /\ IF Auto /\ link # "usb" /\ ~Guarded THEN UsbTakes ELSE UNCHANGED <<joined, picking, said, shown>>
    /\ UNCHANGED <<world, page, granted, blocked, near, claim>>

LateTake ==
    /\ cable /\ Auto /\ link = "ble" /\ work = "idle"
    /\ UsbTakes
    /\ UNCHANGED <<world, page, air>>

Unplug ==
    /\ cable /\ cable' = FALSE
    /\ IF link # "usb" THEN UNCHANGED <<joined, picking, said, shown>>
       ELSE /\ link' = None /\ work' = "idle" /\ picking' = None
            /\ away' = IF ~held THEN None ELSE IF Fix("fallback") THEN "returning" ELSE "left"
            /\ shown' = "dead"
            /\ IF work \in {"uploading", "activating"}
               THEN /\ tried' = TRUE /\ owed' = Say("link_lost", "usb")
                    /\ notice' = Say("link_lost", IF Fix("words") THEN "usb" ELSE "ble")
               ELSE Clear
            /\ UNCHANGED <<held, spoiled>>
    /\ UNCHANGED <<world, page, granted, blocked, near, claim>>

Returns ==
    /\ away = "returning" /\ near /\ claim = None /\ link = None
    /\ link' = "ble" /\ away' = None /\ shown' = "unit" /\ picking' = None /\ Clear
    /\ UNCHANGED <<world, page, air, held, work, spoiled>>

StartWork ==
    /\ link # None /\ work = "idle"
    /\ work' = IF kind = "new_go" THEN "activating" ELSE "uploading"
    /\ UNCHANGED <<world, page, air, link, held, away, spoiled, picking, said, shown>>

WorkSteps ==
    /\ work # "idle"
    /\ work' = IF work = "uploading" THEN "rebooting" ELSE "idle"
    /\ UNCHANGED <<world, page, air, link, held, away, spoiled, picking, said, shown>>

Walk ==
    /\ near' = ~near
    /\ IF near /\ link = "ble"
       THEN /\ link' = None /\ work' = "idle" /\ shown' = "dead"
            /\ IF work = "idle" THEN Clear ELSE tried' = TRUE /\ owed' = Say("link_lost", "ble") /\ notice' = owed'
       ELSE UNCHANGED <<link, work, said, shown>>
    /\ UNCHANGED <<world, page, cable, granted, blocked, claim, held, away, spoiled, picking>>

Remedy ==
    /\ blocked /\ "access" \in Links /\ blocked' = FALSE /\ Clear
    /\ UNCHANGED <<world, page, cable, granted, near, claim, joined, picking, shown>>

Release ==
    /\ claim # None /\ claim' = None
    /\ UNCHANGED <<world, page, cable, granted, blocked, near, joined, picking, said, shown>>

Navigate ==
    /\ picking = None /\ page \in Pages /\ kind # "new_go"
    /\ page' \in {"home", "tango"} \cup (IF known THEN {"device"} ELSE {})
    /\ page' # page /\ (page' = "tango" => tier # "none")
    /\ Clear /\ UNCHANGED <<world, air, joined, picking, shown>>

Follow(l) ==
    /\ l \in Links \cap Works \cap {"setup", "flag", "elsewhere"} /\ link = None /\ picking = None
    /\ page' = l /\ Clear
    /\ UNCHANGED <<world, air, joined, picking, shown>>

Rest == page \in {"setup", "flag", "elsewhere"} /\ UNCHANGED vars

Next ==
    \/ Click("usb") \/ Click("ble") \/ PickUsb \/ PickStray \/ BleJoins \/ BleFails \/ Close
    \/ PlugIn \/ LateTake \/ Unplug \/ Returns \/ StartWork \/ WorkSteps \/ Walk \/ Release \/ Remedy \/ Navigate
    \/ \E l \in {"setup", "flag", "elsewhere"} : Follow(l)
    \/ Rest

Spec == Init /\ [][Next]_vars

FairSpec ==
    /\ Spec
    /\ SF_vars(Click("usb")) /\ SF_vars(Click("ble")) /\ SF_vars(PickUsb /\ link' # None) /\ SF_vars(BleJoins) /\ WF_vars(Close)
    /\ SF_vars(PlugIn) /\ SF_vars(Walk) /\ WF_vars(Release) /\ SF_vars(Remedy)
    /\ SF_vars(Follow("setup")) /\ SF_vars(Follow("flag")) /\ SF_vars(Follow("elsewhere"))

TypeOK ==
    /\ page \in Pages \cup {"setup", "flag", "elsewhere"} /\ away \in {None, "returning", "left"} /\ link \in {None, "usb", "ble"} /\ picking \in {None, "usb", "ble"}
    /\ work \in {"idle", "uploading", "rebooting", "activating"}
    /\ shown \in {None, "unit", "dead", "stray"}

NoDeadEnd ==
    page \in Pages /\ link = None /\ picking = None /\ (tried \/ Buttons = {}) => Offers \cap Works # {}

NoNeedlessReinstall ==
    Stuck /\ Works \ {"setup", "elsewhere"} # {} => (Offers \cap Works) \ {"setup", "elsewhere"} # {}

NoBrokenAction ==
    /\ "usb" \in Buttons => HasUsb /\ ~TooOld
    /\ "ble" \in Buttons => HasBle

BluetoothFirst ==
    HasBle /\ ~tried => "usb" \notin Buttons

NoSilentFailure == Stuck => notice # Quiet

AccurateNotice == notice # Quiet => notice = owed

NoLostWork == ~spoiled

NoWrongUnit ==
    page = "activate" => shown # "stray" /\ (link # None => shown = "unit")

KeepsTheLink == away # "left"

Reaches == <>(link # None \/ page \in {"setup", "flag", "elsewhere"})

=============================================================================
