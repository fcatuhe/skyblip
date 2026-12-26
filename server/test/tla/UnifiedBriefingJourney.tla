--------------------------- MODULE UnifiedBriefingJourney ---------------------------
CONSTANT Fixes
Fix(x) == x \in Fixes
Profiles == {"full", "usb", "serial", "ble", "desktop", "ios"}
Products == {"go", "bravo", "skypost"}
Serial(p) == p \in {"full", "usb", "serial"}
Picker(p) == p \in {"full", "usb"}
Bluetooth(p) == p \in {"full", "ble"}

VARIABLES product, browser, initial, s
vars == <<product,browser,initial,s>>
Station == product = "skypost"
AllowedTracks == IF Station THEN {"release"} ELSE {"release","beta","development"}
OfferedTracks == IF Fix("channel") THEN AllowedTracks ELSE {"release","beta","development"}
Catalog == {<<p,t>> : p \in Products, t \in {"release","beta","development"}}
Current == IF s.received THEN "full" ELSE browser
Writer == IF Station THEN "esp_rom" ELSE "uf2"
CanInstall == IF Station THEN Serial(Current) ELSE Picker(Current)
CanLink == Bluetooth(Current) \/ (Serial(Current) /\ initial # "old_ble")
Target == <<product,"A">>
Needed == {"identity","settings"} \cup (IF initial = "factory" THEN {"build"} ELSE {})
          \cup (IF product # "bravo" THEN {"address"} ELSE {})
Init ==
    /\ product \in Products /\ browser \in Profiles
    /\ initial \in {"factory","running","old_ble"}
    /\ s = [page |-> "home", shell |-> "briefing", received |-> FALSE,
            resume |-> "none", target |-> Target, proof |-> {}, flashed |-> FALSE,
            interrupted |-> FALSE, pending |-> "none", notice |-> "none",
            done |-> FALSE, selection |-> <<>>, outcome |-> "none", confirmed |-> FALSE]

Works ==
    CASE s.page = "home" -> {"add","restore"}
      [] s.page = "discover" -> IF initial = "factory" THEN {"install"}
                                ELSE IF CanLink THEN {"adopt"} ELSE {"handoff"}
      [] s.page = "install" -> IF CanInstall THEN {Writer} ELSE {"handoff"}
      [] s.page = "flash" -> {"write"}
      [] s.page = "connect" -> IF CanLink THEN {"probe"} ELSE {"handoff"}
      [] s.page = "handoff" -> {"receive"}
      [] s.page = "onboard" -> {"configure"}
      [] s.page = "done" -> {"open"}
      [] s.page = "device" -> {"select"}
      [] s.page = "review" -> {"update"}
      [] s.page = "update" -> {"restart"}
      [] s.page = "verify" -> {"read_report"}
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
    /\ s' = [s EXCEPT !.page = s.resume, !.received = TRUE,
             !.target = IF Fix("ticket") THEN @ ELSE <<product,"B">>]
StartFlash ==
    /\ s.page = "install" /\ Writer \in Offers
    /\ s' = [s EXCEPT !.page = "flash", !.pending = "flash"]
Written ==
    /\ s.page = "flash"
    /\ s' = [s EXCEPT !.page = IF Fix("verify") THEN "connect" ELSE "done",
             !.flashed = TRUE, !.pending = "install", !.done = ~Fix("verify")]
Probe ==
    /\ s.page = "connect" /\ "probe" \in Offers
    /\ s' = [s EXCEPT !.page = "onboard", !.pending = "setup",
             !.proof = {"identity"} \cup (IF s.flashed THEN {"build"} ELSE {})
                       \cup (IF product # "bravo" THEN {"address"} ELSE {})]
Configure ==
    /\ s.page = "onboard"
    /\ s' = [s EXCEPT !.page = "done", !.done = TRUE, !.pending = "none",
             !.proof = @ \cup {"settings"}]
Open ==
    /\ s.page = "done"
    /\ s' = [s EXCEPT !.page = "device"]
Select ==
    /\ s.page = "device"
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
       s' = [s EXCEPT !.page = "end", !.pending = IF result = "not_found" THEN @ ELSE "none",
             !.confirmed = result = "confirmed",
             !.notice = IF result = "not_found" THEN "connect_to_check" ELSE result,
             !.outcome = result]
Drop ==
    /\ ~s.interrupted /\ s.page \in {"flash","connect","onboard","update","verify"}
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

Step == /\ UNCHANGED <<product,browser,initial>>
        /\ (Home \/ Discover \/ Give \/ Receive \/ StartFlash \/ Written \/ Probe \/
            Configure \/ Open \/ Select \/ Update \/ Restart \/ ReadReport \/ Drop \/ Reconcile)
Next == Step \/ (s.page \in {"end","recover"} /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step)
TypeOK == s.pending \in {"none","install","flash","setup","update"}
OneBriefing == s.shell = "briefing"
MatchingArtifact == s.selection # <<>> => s.selection[1] = product
StationTrackIsFixed == s.selection # <<>> /\ Station => s.selection[2] = "release"
SameDevice == s.target = Target
NoSilentAbandonment == (s.page = "recover" => s.pending # "none" /\ s.notice = "connect_to_check")
                       /\ (s.page = "end" /\ s.pending # "none" =>
                           s.notice \in {"connect_to_check","reinstall_by_hand"})
NoDeadEnd == s.page # "end" => Offers # {} /\ Offers \cap Works # {} /\ ENABLED Step
DoneMeansVerified == s.done => Needed \subseteq s.proof
OutcomeIsHonest == s.page = "end" =>
    (s.outcome = "confirmed" => s.confirmed) /\ (s.outcome # "manual_recovery" => s.done)
JourneySettles == <>(s.page = "end")
=============================================================================
