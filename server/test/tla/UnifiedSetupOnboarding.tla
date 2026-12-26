------------------------ MODULE UnifiedSetupOnboarding ------------------------
CONSTANT Fixes
Fix(x) == x \in Fixes
Profiles == {"full", "usb", "serial", "ble", "desktop", "ios"}
Products == {"go", "bravo", "skypost"}
Serial(p) == p \in {"full", "usb", "serial"}
Picker(p) == p \in {"full", "usb"}
Bluetooth(p) == p \in {"full", "ble"}

VARIABLES browser, product, pair, image, s
vars == <<browser,product,pair,image,s>>
None == "none"
Station == product = "skypost"
NeedsAddress == product # "bravo"
Ticket == <<product,"3F2A","build2">>
Current == IF s.received THEN s.receiver ELSE browser
HasUsb == Serial(Current) /\ image # "old"
HasBle == Bluetooth(Current) /\ s.failure # "small_mtu"
Local == (IF HasUsb THEN {"usb"} ELSE {}) \cup (IF HasBle THEN {"ble"} ELSE {})
Preferred == IF HasBle THEN "ble" ELSE "usb"
CanSend == ~s.received \/ (Fix("forward") /\ Local = {})
Actions ==
    CASE s.stage = "connect" ->
           (IF Local = {} THEN {} ELSE {Preferred}) \cup
           (IF CanSend THEN {"handoff"} ELSE {})
      [] s.stage = "qr" -> {"scan"}
      [] s.stage = "configure" -> IF Station /\ Fix("fields") THEN {"station"} ELSE {"aircraft"}
      [] s.stage = "pair" -> {"pair"}
      [] s.stage = "retry" -> {"retry"}
      [] OTHER -> {}
Works == CASE s.stage = "connect" -> Local \cup (IF CanSend THEN {"handoff"} ELSE {})
           [] s.stage = "qr" -> {"scan"}
           [] s.stage = "configure" -> {"station","aircraft"}
           [] OTHER -> {"pair","retry"}
Offers == IF Fix("ways") \/ s.stage # "connect" \/ Local # {} THEN Actions ELSE {}
Sinks == {"cache","journal","qr","snapshot","diagnostics","prompt"}
Input == IF Station THEN {"ssid","name","passphrase"} ELSE {"aircraft"}
Visible == IF Fix("redact") THEN Input \ {"passphrase"} ELSE Input
Init ==
    /\ browser \in Profiles /\ product \in Products
    /\ pair \in BOOLEAN /\ (Station => ~pair)
    /\ image \in {"new","old","activated"}
    /\ s = [stage |-> "connect", via |-> None, claimed |-> FALSE, ticket |-> None,
            received |-> FALSE, receiver |-> None, read |-> FALSE,
            stale |-> TRUE, expected |-> Ticket, failure |-> None, spent |-> FALSE,
            address |-> image = "activated" /\ NeedsAddress, unlocked |-> FALSE,
            stored |-> FALSE, paired |-> FALSE, otherSide |-> FALSE,
            leaked |-> {}, health |-> "unknown", saysReady |-> FALSE]

Choose ==
    /\ s.stage = "connect" /\ \E a \in Offers \cap Local :
       s' = [s EXCEPT !.via = a, !.stage = "probe",
             !.expected = IF s.stale /\ ~Fix("stale") THEN <<product,"FFFF","old">> ELSE Ticket,
             !.stale = FALSE]

Give ==
    /\ CanSend /\ (s.stage = "configure" \/ (s.stage = "connect" /\ "handoff" \in Offers))
    /\ s' = [s EXCEPT !.ticket = Ticket, !.stage = "qr", !.read = FALSE,
             !.claimed = @ /\ ~Fix("release"), !.via = None, !.failure = None]

Receive ==
    /\ s.stage = "qr" /\ ~s.claimed
    /\ \E r \in {"full","ble"} :
          s' = [s EXCEPT !.received = TRUE, !.receiver = r,
                !.stage = IF Fix("reprobe") THEN "connect" ELSE "configure",
                !.expected = s.ticket, !.stale = FALSE]

ActivationStage == IF (NeedsAddress \/ ~Fix("bravo")) /\ ~s.address
                   THEN "activate" ELSE "configure"

Probe ==
    /\ s.stage = "probe"
    /\ \E reply \in (IF s.spent THEN {"match"}
                     ELSE {"match","wrong_id","wrong_build","unconfirmed","claimed"} \cup
                        (IF s.via = "ble" THEN {"small_mtu"} ELSE {})) :
         IF reply = "match" /\ s.expected = Ticket THEN
            s' = [s EXCEPT !.read = TRUE, !.claimed = TRUE,
                  !.stage = IF s.unlocked /\ Fix("reconcile") THEN "configure" ELSE ActivationStage,
                  !.failure = None, !.address = @ \/ s.unlocked]
         ELSE
            s' = [s EXCEPT !.stage = "retry", !.failure = reply, !.spent = TRUE]

Retry ==
    /\ s.stage = "retry"
    /\ s' = [s EXCEPT !.stage = "connect", !.via = None, !.claimed = FALSE, !.read = FALSE]

Unlock ==
    /\ s.stage = "activate"
    /\ s' = [s EXCEPT !.stage = IF Fix("address") THEN "read_address" ELSE "configure",
             !.unlocked = TRUE]
ReadAddress ==
    /\ s.stage = "read_address"
    /\ s' = [s EXCEPT !.address = TRUE, !.stage = "configure"]

Save ==
    /\ s.stage = "configure"
    /\ \E out \in Sinks :
       s' = [s EXCEPT !.stage = "read_settings",
             !.leaked = IF "passphrase" \in Visible THEN {out} ELSE {}]
ReadSettings ==
    /\ s.stage = "read_settings"
    /\ s' = [s EXCEPT !.stored = TRUE, !.stage = IF pair THEN "pair" ELSE "check"]
Pair ==
    /\ s.stage = "pair"
    /\ s' = [s EXCEPT !.paired = TRUE, !.stage = "peer"]
ReadPeer ==
    /\ s.stage = "peer"
    /\ \E result \in (IF s.spent THEN {"matched"} ELSE {"matched","timeout","wrong_partner"}) :
       IF result = "matched" \/ ~Fix("mutual") THEN
          s' = [s EXCEPT !.stage = "check", !.otherSide = result = "matched"]
       ELSE s' = [s EXCEPT !.stage = "retry", !.failure = result, !.spent = TRUE]
Check ==
    /\ s.stage = "check"
    /\ \E h \in (IF Station THEN {"unknown","bad_password","no_pps","ready"} ELSE {"unknown"}) :
         s' = [s EXCEPT !.health = h, !.stage = "done",
               !.saysReady = Station /\ (~Fix("health") \/ h = "ready")]
Drop ==
    /\ ~s.spent /\ s.stage \in {"activate","read_address","read_settings","peer"}
    /\ s' = [s EXCEPT !.stage = "retry", !.failure = "lost", !.spent = TRUE,
             !.read = FALSE, !.claimed = FALSE]
Step ==
    /\ UNCHANGED <<browser,product,pair,image>>
    /\ (Choose \/ Give \/ Receive \/ Probe \/ Retry \/ Unlock \/ ReadAddress \/
        Save \/ ReadSettings \/ Pair \/ ReadPeer \/ Check \/ Drop)
Next == Step \/ (s.stage = "done" /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step)

TypeOK == Current \in Profiles /\ s.via \in {None,"ble","usb"}
NoDeadEnd == s.stage \in {"connect","configure","pair","qr","retry"} =>
             Offers # {} /\ Offers \cap Works # {}
CableBeforePhone == s.stage = "connect" /\ s.failure = "small_mtu" /\ HasUsb => "usb" \in Offers
ReleaseBeforeHandoff == s.stage = "qr" => ~s.claimed /\ s.ticket = Ticket
ResumeRequiresProbe == s.received /\ s.stage \in {"activate","configure","done"} =>
                         s.read /\ s.claimed /\ s.expected = Ticket
StaleInstallCannotBind == s.stage = "probe" => s.expected = Ticket
SkypostNeverAsksAircraft == Station => "aircraft" \notin Offers /\ ~s.paired
BravoNeverActivates == product = "bravo" => s.stage # "activate" /\ ~s.unlocked
ActivatedOnlyAfterReadback == s.stage = "configure" /\ NeedsAddress => s.address
NoRepeatUnlock == s.unlocked => s.stage # "activate"
NoSecretExposure == s.leaked \cap Sinks = {}
DoneMeansVerified == s.stage = "done" =>
    s.read /\ s.expected = Ticket /\ s.stored /\ (NeedsAddress => s.address) /\
    (pair => s.paired /\ s.otherSide)
DoneSaysOnlyWhatIsKnown == s.saysReady => Station /\ s.health = "ready"
HandoffCompletes == (s.stage = "qr") ~> (s.received /\ s.stage = "done")
OnboardingCompletes == <>(s.stage = "done")
=============================================================================
