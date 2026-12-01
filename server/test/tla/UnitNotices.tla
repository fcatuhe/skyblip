---------------------------- MODULE UnitNotices ----------------------------
EXTENDS Naturals, FiniteSets

CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"
Pages == {"home", "device", "firmware"}
Tasks == {"set", "capture", "fetch", "browsers", "pair", "dfu", "install", "recovery"}
Link == {"timeout", "claimed", "link_lost", "unreachable", "not_back"}
Keys == Link \cup {"saved", "armed", "paired", "expired", "low_power", "in_flight", "cancelled",
                   "read_failed", "bravo_lost", "unlinked", "not_approved"}
Region == [set |-> "settings", capture |-> "capture", fetch |-> "send", browsers |-> "browsers",
           pair |-> "tango", dfu |-> "firmware", recovery |-> "firmware", install |-> "firmware"]
Regions == {"rail", "notes", "settings", "capture", "send", "browsers", "tango", "firmware"}

NoNotice == [key |-> None, during |-> None, about |-> None]
NoAsk == [page |-> None, region |-> None]
NoOut == [page |-> None, region |-> None, key |-> None, cause |-> None]
NoPairing == [key |-> None, self |-> FALSE]

VARIABLES page, phase, task, notice, refused, swap, flat, air, trusted, pairing, rail, asked, out

vars == <<page, phase, task, notice, refused, swap, flat, air, trusted, pairing, rail, asked, out>>

During(t) ==
    CASE t \in {"set", "capture", "pair", "browsers"} -> t
      [] t = "fetch" -> IF Fix("fetch") THEN "fetch" ELSE "capture"
      [] OTHER -> None

About(t) == IF t \in {"dfu", "install", "recovery"} THEN "dfu" ELSE t

Worded(t, k) ==
    \/ t \in {"set", "pair"} /\ k = "timeout"
    \/ ~Fix("claims") /\ t = "browsers" /\ k = "timeout"

Cause(k) ==
    CASE k = "timeout" -> "unanswered"
      [] k = "low_power" -> "charge"
      [] k = "in_flight" -> "landing"
      [] k = "cancelled" -> "refused"
      [] k = "bravo_lost" -> "go_lost_bravo"
      [] k = "unlinked" -> "partner_dropped"
      [] OTHER -> k

Linked == phase \in {"ready", "busy"}
Idle == phase = "ready" /\ ~refused /\ ~air
Prompting == phase = "busy" /\ task \in {"set", "capture", "pair"}
RefusedHere == refused /\ notice.key = "cancelled"
Landed(k) == ~(Fix("landing") /\ air /\ k = "in_flight")
Claimed == notice.during # None /\ Worded(notice.during, notice.key)

Visible(r) ==
    CASE r = "rail" -> TRUE
      [] r = "notes" -> page \in {"device", "firmware"}
      [] r \in {"settings", "capture", "send"} -> page = "device" /\ Linked /\ ~Prompting
      [] r = "browsers" -> page = "device" /\ Linked /\ trusted /\ ~Prompting
      [] r = "tango" -> page = "device" /\ ((Linked /\ ~air) \/ pairing # NoPairing)
      [] r = "firmware" -> page = "firmware" /\ (Linked \/ phase = "rebooting")

Line(r, src, c, x) == [region |-> r, src |-> src, cause |-> c, about |-> x]

NoticeInNotes ==
    /\ notice.key \in Link /\ ~refused
    /\ IF Fix("everywhere") THEN TRUE ELSE page = "device"
    /\ IF Fix("claims") THEN ~Claimed ELSE notice.during # "set"

NotesLines ==
    (IF refused THEN {Line("notes", "refused", "refused", "any")} ELSE {})
    \cup (IF air THEN {Line("notes", "lock", "landing", "any")} ELSE {})
    \cup (IF NoticeInNotes THEN {Line("notes", "notice", Cause(notice.key), notice.about)} ELSE {})

InSection(t) ==
    CASE t \in {"capture", "fetch"} -> notice.key \notin Link
      [] t \in {"set", "browsers"} -> ~Fix("claims") \/ notice.key \notin Link \/ Worded(t, notice.key)

SectionLines(r, t) ==
    IF notice.during = t /\ ~RefusedHere /\ Landed(notice.key) /\ InSection(t)
    THEN {Line(r, "notice", Cause(notice.key), notice.about)} ELSE {}

Battery == ~swap \/ (Fix("battery") /\ notice.key = "low_power" /\ notice.during = None)

NoticeInFirmware ==
    /\ notice.key # None /\ notice.during = None /\ ~RefusedHere /\ Landed(notice.key)
    /\ Fix("everywhere") => notice.key \notin Link
    /\ Fix("battery") => notice.key # "low_power"

FirmwareLines ==
    (IF NoticeInFirmware THEN {Line("firmware", "notice", Cause(notice.key), notice.about)} ELSE {})
    \cup (IF Battery THEN {Line("firmware", "battery", "charge", "dfu")} ELSE {})
    \cup (IF flat /\ ~(Fix("battery") /\ Battery) THEN {Line("firmware", "flat", "charge", "dfu")} ELSE {})

InNotes(k) == (k \in Link /\ ~Worded("pair", k)) \/ k = "cancelled"

PairingSays(k) == IF k = "link_lost" THEN "go_lost_bravo" ELSE Cause(k)

TangoLines ==
    IF pairing = NoPairing \/ (Fix("tango") /\ pairing.self /\ InNotes(pairing.key))
       \/ (pairing.self /\ ~Landed(pairing.key)) THEN {}
    ELSE {Line("tango", "pairing", PairingSays(pairing.key), "pair")}

RailLines == IF rail = None THEN {} ELSE {Line("rail", "notice", rail, "connect")}

Lines(r) ==
    CASE r = "notes" -> NotesLines
      [] r = "settings" -> SectionLines(r, "set")
      [] r = "capture" -> SectionLines(r, "capture")
      [] r = "send" -> IF Fix("fetch") THEN SectionLines(r, "fetch") ELSE {}
      [] r = "browsers" -> SectionLines(r, "browsers")
      [] r = "tango" -> TangoLines
      [] r = "firmware" -> FirmwareLines
      [] r = "rail" -> RailLines

Shown == UNION {Lines(r) : r \in {q \in Regions : Visible(q)}}

Init ==
    /\ page = "home" /\ phase = "offline" /\ task = None /\ notice = NoNotice
    /\ refused = FALSE /\ swap \in BOOLEAN /\ flat \in BOOLEAN /\ air = FALSE /\ trusted = FALSE
    /\ pairing = NoPairing /\ rail = None /\ asked = NoAsk /\ out = NoOut

Outcome(k, c) ==
    IF asked = NoAsk THEN NoOut ELSE [page |-> asked.page, region |-> asked.region, key |-> k, cause |-> c]

Navigate ==
    /\ \E p \in Pages \ {page} : page' = p
    /\ pairing' = NoPairing /\ rail' = None /\ asked' = NoAsk /\ out' = NoOut
    /\ UNCHANGED <<phase, task, notice, refused, swap, flat, air, trusted>>

Connect ==
    /\ phase = "offline"
    /\ \/ /\ phase' = "ready" /\ notice' = NoNotice /\ out' = NoOut /\ rail' = None
          /\ page' = IF page = "home" THEN "device" ELSE page
       \/ /\ notice' = [key |-> "unreachable", during |-> None, about |-> "connect"]
          /\ out' = [page |-> page, region |-> IF page = "home" THEN "rail" ELSE "notes",
                     key |-> "unreachable", cause |-> "unreachable"]
          /\ rail' = IF page = "home" THEN "unreachable" ELSE None
          /\ UNCHANGED <<page, phase>>
    /\ asked' = NoAsk
    /\ UNCHANGED <<task, refused, swap, flat, air, trusted, pairing>>

Ask(t) ==
    /\ Idle /\ Visible(Region[t])
    /\ page = IF t \in {"dfu", "recovery"} THEN "firmware" ELSE "device"
    /\ t = "browsers" => trusted
    /\ phase' = "busy" /\ task' = t /\ notice' = NoNotice
    /\ asked' = [page |-> page, region |-> Region[t]] /\ out' = NoOut
    /\ pairing' = IF t = "pair" THEN NoPairing ELSE pairing
    /\ UNCHANGED <<page, refused, swap, flat, air, trusted, rail>>

Refusals(t) ==
    {"expired", "cancelled", "timeout", "claimed"}
    \cup (IF air THEN {"in_flight"} ELSE {})
    \cup (IF ~swap /\ t \in {"set", "dfu"} THEN {"low_power"} ELSE {})

Outcomes(t) ==
    CASE t = "set" -> {"saved"} \cup Refusals(t)
      [] t = "capture" -> {"armed"} \cup Refusals(t)
      [] t = "pair" -> {"paired", "bravo_lost"} \cup Refusals(t)
      [] t \in {"dfu", "recovery"} -> Refusals(t)
      [] t = "fetch" -> {"read_failed"}
      [] t = "browsers" -> {"timeout", "claimed"}
      [] t = "install" -> {"not_approved", "timeout"}

Answer ==
    /\ phase = "busy"
    /\ \E k \in Outcomes(task) :
        /\ notice' = [key |-> k, during |-> During(task), about |-> About(task)]
        /\ refused' = (refused \/ k = "cancelled")
        /\ trusted' = (trusted \/ k \in {"saved", "armed", "paired"})
        /\ pairing' = IF task = "pair" THEN [key |-> k, self |-> TRUE] ELSE pairing
        /\ out' = Outcome(k, Cause(k))
    /\ phase' = "ready" /\ task' = None /\ asked' = NoAsk
    /\ UNCHANGED <<page, swap, flat, air, rail>>

Grant ==
    /\ phase = "busy" /\ task \in {"dfu", "recovery", "install"}
    /\ \/ task = "dfu" /\ task' = "install" /\ UNCHANGED phase
       \/ task \in {"recovery", "install"} /\ phase' = "rebooting" /\ task' = None
    /\ UNCHANGED <<page, notice, refused, swap, flat, air, trusted, pairing, rail, asked, out>>

PartnerDrops ==
    /\ phase = "busy" /\ task = "pair"
    /\ pairing' = [key |-> IF Fix("tango") THEN "unlinked" ELSE "link_lost", self |-> FALSE]
    /\ out' = Outcome("unlinked", "partner_dropped")
    /\ phase' = "ready" /\ task' = None /\ asked' = NoAsk
    /\ UNCHANGED <<page, notice, refused, swap, flat, air, trusted, rail>>

Drop ==
    /\ Linked
    /\ IF phase = "busy" /\ task = "install"
       THEN /\ phase' = "rebooting" /\ UNCHANGED <<notice, pairing, asked, out>>
       ELSE /\ phase' = "offline" /\ asked' = NoAsk
            /\ notice' = IF phase = "busy" THEN [key |-> "link_lost", during |-> None, about |-> "any"] ELSE notice
            /\ pairing' = IF phase = "busy" /\ task = "pair" THEN [key |-> "link_lost", self |-> TRUE] ELSE pairing
            /\ out' = IF phase = "busy" /\ asked # NoAsk
                      THEN [page |-> asked.page, region |-> "notes", key |-> "link_lost", cause |-> "link_lost"]
                      ELSE NoOut
    /\ task' = None /\ refused' = FALSE
    /\ UNCHANGED <<page, swap, flat, air, trusted, rail>>

Back ==
    /\ phase = "rebooting"
    /\ \/ phase' = "ready" /\ UNCHANGED <<notice, out>>
       \/ /\ phase' = "offline" /\ notice' = [key |-> "not_back", during |-> None, about |-> "dfu"]
          /\ out' = IF page = "home" THEN NoOut
                    ELSE [page |-> page, region |-> "notes", key |-> "not_back", cause |-> "not_back"]
    /\ UNCHANGED <<page, task, refused, swap, flat, air, trusted, pairing, rail, asked>>

Charge == swap' = ~swap /\ UNCHANGED <<page, phase, task, notice, refused, flat, air, trusted, pairing, rail, asked, out>>

Fly == air' = ~air /\ UNCHANGED <<page, phase, task, notice, refused, swap, flat, trusted, pairing, rail, asked, out>>

Next ==
    \/ Navigate \/ Connect \/ Answer \/ Grant \/ PartnerDrops \/ Drop \/ Back \/ Charge \/ Fly
    \/ \E t \in {"set", "capture", "fetch", "browsers", "pair", "dfu", "recovery"} : Ask(t)

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ page \in Pages
    /\ phase \in {"offline", "ready", "busy", "rebooting"}
    /\ task \in Tasks \cup {None}
    /\ notice.key \in Keys \cup {None}
    /\ notice.during \in Tasks \cup {None}

Home(o) ==
    CASE o.key \in Link /\ ~(o.region \in {"settings", "tango"} /\ o.key = "timeout")
            -> IF o.region = "rail" THEN "rail" ELSE "notes"
      [] o.key = "cancelled" -> "notes"
      [] o.key = "in_flight" /\ air -> "notes"
      [] OTHER -> o.region

Said(o) == IF o.key = "in_flight" /\ air THEN "landing" ELSE o.cause

Same(l, m) == l.cause = m.cause /\ (l.about = m.about \/ "any" \in {l.about, m.about})

SaidOnce == \A l, m \in Shown : Same(l, m) => l = m

SaidWhereAsked ==
    out # NoOut /\ page = out.page => \E l \in Shown : l.region = Home(out) /\ l.cause = Said(out)

SaidTrue == \A l \in Shown : l.cause = "go_lost_bravo" => pairing.key = "bravo_lost"

=============================================================================
