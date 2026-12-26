--------------------------- MODULE UnifiedBriefingJourney ---------------------------
CONSTANT Fixes
Fix(x) == x \in Fixes
Profiles == {"full", "usb", "serial", "ble", "desktop", "ios"}
Products == {"go", "bravo", "skypost"}
Serial(p) == p \in {"full", "usb", "serial"}
Picker(p) == p \in {"full", "usb"}
Bluetooth(p) == p \in {"full", "ble"}

VARIABLES product, browser, initial, market, s
vars == <<product,browser,initial,market,s>>
Station == product = "skypost"
DevOnly == market = "dev_only"
NeedsConsent == Station /\ initial = "factory" /\ DevOnly
Track == IF NeedsConsent \/ market = "running_dev" THEN "development" ELSE "release"
Tracks == {"release","beta","development"}
OfferedTracks == IF Station /\ Fix("channel") THEN {Track} ELSE Tracks
Catalog == {<<p,t>> : p \in Products, t \in Tracks} \
           (IF DevOnly THEN {<<"skypost","release">>} ELSE {})
Available == {a \in Catalog : a[1] = product /\ a[2] \in OfferedTracks}
Current == IF s.receiver = "none" THEN browser ELSE s.receiver
Writer == IF Station THEN "esp_rom" ELSE "uf2"
CanInstall == IF Station THEN Serial(Current) ELSE Picker(Current)
CanLink == Bluetooth(Current) \/ (Serial(Current) /\ initial # "old_ble")
Target == <<product,"A">>
Needed == {"identity","settings"} \cup (IF initial = "factory" THEN {"build"} ELSE {})
          \cup (IF product # "bravo" THEN {"address"} ELSE {})
Init ==
    /\ product \in Products /\ browser \in Profiles
    /\ initial \in {"factory","running","old_ble"}
    /\ market \in (IF ~Station THEN {"stable"} ELSE IF initial = "factory"
                  THEN {"stable","dev_only"} ELSE {"stable","dev_only","running_dev"})
    /\ s = [page |-> "home", shell |-> "briefing", receiver |-> "none",
            approved |-> "none", report |-> "none",
            resume |-> "none", target |-> Target, proof |-> {}, flashed |-> FALSE,
            interrupted |-> FALSE, pending |-> "none", notice |-> "none",
            done |-> FALSE, selection |-> <<>>, outcome |-> "none"]

Works ==
    CASE s.page = "home" -> {"add","restore"}
      [] s.page = "discover" -> IF initial = "factory" THEN {"install"}
                                ELSE IF CanLink THEN {"adopt"} ELSE {"handoff"}
      [] s.page = "install" ->
             IF ~CanInstall THEN {"handoff"}
             ELSE IF NeedsConsent /\ Fix("consent") THEN {"approve_dev_3952","wait"}
             ELSE {Writer}
      [] s.page = "flash" -> {"write"}
      [] s.page = "connect" -> (IF CanLink THEN {"probe"} ELSE {}) \cup
                                (IF s.receiver = "none" \/ ~CanLink THEN {"handoff"} ELSE {})
      [] s.page = "handoff" -> IF Fix("return") THEN {"receive","continue"} ELSE {"receive"}
      [] s.page = "address" -> {"read_address"}
      [] s.page = "onboard" -> {"configure"}
      [] s.page = "done" -> {"open"}
      [] s.page = "device" -> IF Available = {} THEN {"wait"} ELSE {"select"}
      [] s.page = "review" -> {"update"}
      [] s.page = "update" -> {"restart"}
      [] s.page = "verify" -> {"read_report"}
      [] s.page = "report" -> {"show_result"}
      [] s.page = "recover" -> {"reconcile"}
      [] OTHER -> {}
Offers == IF Fix("handoff") THEN Works ELSE Works \ {"handoff"}
Home ==
    /\ s.page = "home" /\ \E a \in Offers :
       s' = [s EXCEPT !.page = "discover",
             !.shell = IF Station /\ ~Fix("shell") THEN "station" ELSE @]
Discover ==
    /\ s.page = "discover" /\ \E a \in Offers \ {"handoff"} :
       s' = [s EXCEPT !.page = IF a = "adopt" THEN "connect" ELSE "install"]
Give ==
    /\ "handoff" \in Offers
    /\ s' = [s EXCEPT !.resume = s.page, !.page = "handoff", !.proof = {}]
Receive ==
    /\ s.page = "handoff"
    /\ \E r \in (IF s.receiver = "none" THEN {"full","desktop","ios"} ELSE {"full"}) :
         s' = [s EXCEPT !.page = s.resume, !.resume = "none", !.receiver = r,
               !.target = IF Fix("ticket") THEN @ ELSE <<product,"B">>]
Continue ==
    /\ "continue" \in Offers
    /\ s' = [s EXCEPT !.page = s.resume, !.resume = "none"]
WaitForRelease ==
    /\ "wait" \in Offers
    /\ s' = [s EXCEPT !.page = "end", !.outcome = "wait", !.notice = "no_stable_image"]
StartFlash ==
    /\ s.page = "install"
    /\ \E a \in Offers \cap {Writer,"approve_dev_3952"} :
         s' = [s EXCEPT !.page = "flash", !.pending = "flash",
               !.approved = IF a = "approve_dev_3952" THEN "dev-3952" ELSE "none"]
Written ==
    /\ s.page = "flash"
    /\ s' = [s EXCEPT !.page = IF Fix("verify") THEN "connect" ELSE "done",
             !.flashed = TRUE, !.pending = "install", !.done = ~Fix("verify")]
Probe ==
    /\ s.page = "connect" /\ "probe" \in Offers
    /\ s' = [s EXCEPT !.page = IF product = "bravo" THEN "onboard" ELSE "address",
             !.pending = "setup", !.proof = {"identity"} \cup (IF s.flashed THEN {"build"} ELSE {})]
ReadAddress ==
    /\ s.page = "address"
    /\ s' = [s EXCEPT !.page = "onboard", !.proof = @ \cup {"address"}]
Configure ==
    /\ s.page = "onboard"
    /\ s' = [s EXCEPT !.page = "done", !.done = TRUE, !.pending = "none",
             !.proof = @ \cup {"settings"}]
Open ==
    /\ s.page = "done"
    /\ s' = [s EXCEPT !.page = "device"]
Select ==
    /\ s.page = "device" /\ "select" \in Offers
    /\ \E a \in Catalog :
        /\ (a[1] = product \/ ~Fix("catalog")) /\ a[2] \in OfferedTracks
        /\ s' = [s EXCEPT !.page = "review", !.selection = a]
Update ==
    /\ s.page = "review"
    /\ s' = [s EXCEPT !.page = "update", !.pending = "update"]
Restart ==
    /\ s.page = "update"
    /\ s' = [s EXCEPT !.page = "verify"]
ReadReport ==
    /\ s.page = "verify"
    /\ \E result \in {"confirmed","rollback","not_found"} :
       s' = [s EXCEPT !.page = "report", !.report = result]
Publish ==
    /\ s.page = "report"
    /\ s' = [s EXCEPT !.page = "end", !.pending = IF s.report = "not_found" THEN @ ELSE "none",
             !.notice = IF s.report = "not_found" THEN "connect_to_check" ELSE s.report,
             !.outcome = IF Fix("verdict") THEN s.report ELSE "confirmed"]
Drop ==
    /\ ~s.interrupted /\ s.page \in {"flash","connect","address","onboard","update","verify"}
    /\ s' = [s EXCEPT !.page = "recover", !.interrupted = TRUE,
             !.pending = IF Fix("retain") THEN IF @ = "none" THEN "setup" ELSE @ ELSE "none",
             !.notice = IF Fix("notice") THEN "connect_to_check" ELSE "none"]
Reconcile ==
    /\ s.page = "recover" /\ Fix("resume")
    /\ IF s.pending = "flash" THEN
          \E running \in BOOLEAN :
             s' = [s EXCEPT !.page = IF running THEN "connect" ELSE "end",
                   !.flashed = running, !.notice = IF running THEN "none" ELSE "reinstall_by_hand",
                   !.outcome = IF running THEN "none" ELSE "manual_recovery"]
       ELSE s' = [s EXCEPT !.page = IF s.pending = "update" THEN "verify" ELSE "connect",
                  !.notice = "none"]

Step == /\ UNCHANGED <<product,browser,initial,market>>
        /\ (Home \/ Discover \/ Give \/ Receive \/ Continue \/ WaitForRelease \/ StartFlash \/
            Written \/ Probe \/ ReadAddress \/ Publish \/
            Configure \/ Open \/ Select \/ Update \/ Restart \/ ReadReport \/ Drop \/ Reconcile)
Next == Step \/ (s.page \in {"end","recover"} /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step) /\ SF_vars(Receive /\ UNCHANGED <<product,browser,initial,market>>)
TypeOK == s.pending \in {"none","install","flash","setup","update"}
OneBriefing == s.shell = "briefing"
MatchingArtifact == s.selection # <<>> => s.selection[1] = product
StationTrackIsFixed == s.selection # <<>> /\ Station => s.selection[2] = Track
DevNeedsConsent == NeedsConsent /\ (s.pending = "flash" \/ s.flashed) => s.approved = "dev-3952"
CanContinueHere == s.page = "handoff" => ENABLED Continue
SameDevice == s.target = Target
NoSilentAbandonment == (s.page = "recover" => s.pending # "none" /\ s.notice = "connect_to_check")
                       /\ (s.page = "end" /\ s.pending # "none" =>
                           s.notice \in {"connect_to_check","reinstall_by_hand"})
NoDeadEnd == s.page # "end" => Offers # {} /\ Offers \cap Works # {} /\ ENABLED Step
DoneMeansVerified == s.done => Needed \subseteq s.proof
OutcomeIsHonest == s.page = "end" =>
    CASE s.outcome = "wait" -> s.notice = "no_stable_image" /\ DevOnly
      [] s.outcome = "manual_recovery" -> s.notice = "reinstall_by_hand" /\ ~s.done
      [] OTHER -> s.done /\ s.report # "none" /\ s.outcome = s.report
JourneySettles == <>(s.page = "end")
=============================================================================
