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
BleFailed == s.failure # None /\ s.via = "ble"
Cable == IF Fix("cable") /\ HasUsb /\ BleFailed THEN {"usb"} ELSE {}
CanInstall == IF Station THEN Serial(Current) ELSE Picker(Current)
InstallTicket == <<product,None,"build2">>
Code == s.stage \in {"qr","install_qr"}
Actions ==
    CASE s.stage = "connect" ->
           (IF Local = {} THEN {} ELSE {Preferred}) \cup Cable \cup
           (IF CanSend THEN {"handoff"} ELSE {})
      [] Code -> IF Fix("return") THEN {"scan","continue"} ELSE {"scan"}
      [] s.stage = "help" -> {"off","busy"} \cup Cable \cup (IF Fix("new") THEN {"new"} ELSE {})
      [] s.stage = "new" -> IF CanInstall THEN {"install"} ELSE {"transfer"}
      [] s.stage = "configure" -> IF Station /\ Fix("fields") THEN {"station"} ELSE {"aircraft"}
      [] s.stage = "pair" -> {"pair"}
      [] s.stage = "retry" -> {"retry"}
      [] OTHER -> {}
Works == CASE s.stage = "connect" -> Local \cup {"handoff"}
           [] Code -> {"scan","continue"}
           [] s.stage = "help" -> {"off","busy","new"} \cup Local
           [] s.stage = "new" -> IF CanInstall THEN {"install"} ELSE {"transfer"}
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
            leaked |-> {}, health |-> {}, issues |-> {}, editWifi |-> FALSE, saysReady |-> FALSE]

Choose ==
    /\ s.stage \in {"connect","help"} /\ \E a \in Offers \cap Local :
       s' = [s EXCEPT !.via = a, !.stage = "probe",
             !.expected = IF s.stale /\ ~Fix("stale") THEN <<product,"FFFF","old">> ELSE Ticket,
             !.stale = FALSE]

Give ==
    /\ CanSend /\ (s.stage = "configure" \/ (s.stage = "connect" /\ "handoff" \in Offers))
    /\ s' = [s EXCEPT !.ticket = Ticket, !.stage = "qr", !.read = FALSE,
             !.claimed = @ /\ ~Fix("release")]

Receive ==
    /\ Code /\ ~s.claimed
    /\ \E r \in (IF s.received \/ s.stage = "install_qr" THEN {"full"}
                 ELSE {"full","ble","ios","desktop"}) :
          s' = [s EXCEPT !.received = TRUE, !.receiver = r, !.via = None,
                !.stage = IF s.stage = "install_qr" THEN "new"
                          ELSE IF Fix("reprobe") THEN "connect" ELSE "configure",
                !.expected = s.ticket, !.ticket = None, !.stale = FALSE,
                !.failure = None, !.spent = s.received \/ s.stage = "install_qr"]
Continue ==
    /\ Code /\ "continue" \in Offers
    /\ s' = [s EXCEPT !.stage = IF s.stage = "install_qr" THEN "new"
                      ELSE IF Fix("continue_probe") THEN "connect" ELSE "configure",
             !.ticket = None, !.read = FALSE, !.claimed = FALSE]
Explain ==
    /\ s.stage = "help"
    /\ \E reason \in Offers \ {"usb"} :
         s' = [s EXCEPT !.stage = IF reason = "new" THEN "new" ELSE "connect"]
Install ==
    /\ s.stage = "new"
    /\ IF "install" \in Offers THEN
          s' = [s EXCEPT !.stage = "connect", !.expected = Ticket,
                !.failure = None, !.via = None, !.read = FALSE]
       ELSE s' = [s EXCEPT !.stage = "install_qr", !.ticket = InstallTicket, !.via = None]

ActivationStage == IF (NeedsAddress \/ ~Fix("bravo")) /\ ~s.address
                   THEN "activate" ELSE "configure"

Probe ==
    /\ s.stage = "probe"
    /\ \E reply \in (IF s.spent THEN {"match"}
                     ELSE IF s.received THEN (IF s.via = "ble" THEN {"match","small_mtu"} ELSE {"match"})
                     ELSE (IF image = "new" THEN {"empty"} ELSE {}) \cup
                        {"match","wrong_id","wrong_build","unconfirmed","claimed"} \cup
                        (IF s.via = "ble" THEN {"small_mtu"} ELSE {})) :
         IF reply = "match" /\ s.expected = Ticket THEN
            s' = [s EXCEPT !.read = TRUE, !.claimed = TRUE,
                  !.stage = IF s.unlocked /\ Fix("reconcile") THEN "configure" ELSE ActivationStage,
                  !.failure = None, !.address = @ \/ s.unlocked]
         ELSE
            s' = [s EXCEPT !.stage = IF reply = "empty" THEN "help" ELSE "retry", !.failure = reply, !.spent = TRUE]

Retry ==
    /\ s.stage = "retry"
    /\ s' = [s EXCEPT !.stage = "connect", !.claimed = FALSE, !.read = FALSE]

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
    /\ \E h \in (IF Station THEN (SUBSET {"bad_password","no_pps"}) \cup {{"unknown"}} ELSE {{"unknown"}}) :
         LET issues == IF Fix("join") \/ "no_pps" \notin h THEN h ELSE {"no_pps"}
         IN s' = [s EXCEPT !.health = h, !.stage = "done", !.issues = issues,
                  !.editWifi = "bad_password" \in issues,
                  !.saysReady = Station /\ (~Fix("health") \/ h = {})]
Drop ==
    /\ ~s.spent /\ s.stage \in {"activate","read_address","read_settings","peer"}
    /\ s' = [s EXCEPT !.stage = "retry", !.failure = "lost", !.spent = TRUE,
             !.read = FALSE, !.claimed = FALSE]
Step ==
    /\ UNCHANGED <<browser,product,pair,image>>
    /\ (Choose \/ Give \/ Receive \/ Continue \/ Explain \/ Install \/ Probe \/ Retry \/ Unlock \/ ReadAddress \/
        Save \/ ReadSettings \/ Pair \/ ReadPeer \/ Check \/ Drop)
Next == Step \/ (s.stage = "done" /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step /\ (~Code \/ Fix("handoff_progress"))
                                /\ (s.stage # "read_settings" \/ Fix("readback_progress")))
                 /\ SF_vars(Receive /\ UNCHANGED <<browser,product,pair,image>> /\ Fix("handoff_progress"))

TypeOK == Current \in Profiles /\ s.via \in {None,"ble","usb"}
NoDeadEnd == /\ s.stage # "done" => ENABLED Step
             /\ s.stage \in {"connect","configure","pair","qr","install_qr","help","new","retry"} =>
                 Offers # {} /\ Offers \subseteq Works
CableBeforePhone == s.stage \in {"connect","help"} /\ BleFailed /\ HasUsb =>
    "usb" \in Offers /\ (HasBle => s.stage = "help" \/ "ble" \in Offers)
ClosedChooserHasExit == s.stage = "help" => {"off","new","busy"} \subseteq Offers
CanContinueHere == IF Code THEN "continue" \in Offers /\ ENABLED Continue ELSE s.ticket = None
ReleaseBeforeHandoff == Code => ~s.claimed /\ s.ticket = (IF s.stage = "qr" THEN Ticket ELSE InstallTicket)
ResumeRequiresProbe == s.stage \in {"activate","configure","done"} =>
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
DoneSaysOnlyWhatIsKnown == s.saysReady => Station /\ s.health = {}
FailedJoinIsSaid == "bad_password" \in s.health => s.health \subseteq s.issues /\ s.editWifi
HandoffCompletes == Code ~> (s.read /\ s.claimed /\ s.expected = Ticket)
OnboardingCompletes == <>(s.stage = "done")
=============================================================================
