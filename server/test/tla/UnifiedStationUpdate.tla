--------------------------- MODULE UnifiedStationUpdate ---------------------------
EXTENDS Naturals
CONSTANT Fixes
Fix(x) == x \in Fixes
VARIABLES link, key, fault, s
vars == <<link,key,fault,s>>
Prod == key = "production"
TrialNeeds == {"wifi","feed","pps","radio","rollback_600s"}
StationHealth == {"wifi","feed","pps","radio"} \
                 (IF fault = "indoor" THEN {"pps"} ELSE {})
Older == fault = "older"
GoodImage == fault \notin {"bad_key","bad_hash","foreign","wrong_version"}
WifiEligible == fault \notin {"recent_traffic","low","indoor","refused_image"}
WifiOwns == s.wifi \in {"downloading","verifying","swap"}
LocalOwns == s.local \in {"prompt","upload","staged","swap"}
Reserved == LocalOwns /\ (s.local # "prompt" \/ Fix("reserve"))
ProductionPolicy == Prod /\ Fix("key")
Swapped == s.source # "none"
End == s.outcome # "pending"
Init ==
    /\ link \in {"ble","usb","wifi"} /\ key \in {"production","development"}
    /\ fault \in {"none","older","low","power_loss","indoor","bad_key","bad_hash",
                  "foreign","wrong_version","recent_traffic","refused_image","confirm_failed"}
    /\ s = [local |-> IF link = "wifi" THEN "none" ELSE "offer", wifi |-> "idle",
            prompt |-> FALSE, seconds |-> 0, warned |-> {}, rejected |-> FALSE, locked |-> FALSE,
            bound |-> "A", current |-> "A", sent |-> "none", powered |-> fault # "low",
            source |-> "none", trial |-> "none", confirmed |-> FALSE,
            returned |-> "unknown", report |-> "none", outcome |-> "pending"]

WifiCheck ==
    /\ s.wifi = "idle" /\ ~Reserved
    /\ LET accept == WifiEligible /\ ~(Older /\ ProductionPolicy)
       IN s' = [s EXCEPT !.wifi = IF accept THEN "downloading" ELSE "deferred",
                !.outcome = IF ~accept /\ link = "wifi" THEN "deferred" ELSE @]
WifiChunk ==
    /\ s.wifi = "downloading" /\ ~Reserved
    /\ s' = [s EXCEPT !.wifi = "verifying"]
Download ==
    /\ s.local = "offer"
    /\ s' = [s EXCEPT !.local = "fetch", !.warned = IF Fix("warning") THEN TrialNeeds ELSE {}]
SwitchDevice ==
    /\ s.local = "fetch" /\ s.current = "A"
    /\ s' = [s EXCEPT !.current = "B"]
Request ==
    /\ s.local = "fetch"
    /\ LET refuse == (~s.powered \/ (Older /\ ProductionPolicy) \/ fault \in {"foreign","bad_hash"}
                      \/ (s.current # s.bound /\ Fix("target")))
           ask == link = "ble" /\ ~refuse
       IN IF WifiOwns /\ Fix("quiesce")
          THEN s' = [s EXCEPT !.local = "busy"]
          ELSE s' = [s EXCEPT !.local = IF refuse THEN "refused" ELSE IF ask THEN "prompt" ELSE "upload",
                !.sent = IF refuse THEN "none" ELSE s.current,
                !.wifi = IF WifiOwns \/ refuse \/ (ask /\ ~Fix("reserve")) THEN @ ELSE "paused",
                !.prompt = ask, !.seconds = IF ask THEN 30 ELSE 0,
                !.outcome = IF refuse THEN "refused" ELSE @]
Answer ==
    /\ s.local = "prompt"
    /\ \E a \in {"cancel","expire","approve","disconnect"} :
        LET approve == a = "approve"
        IN s' = [s EXCEPT !.local = IF approve THEN "upload" ELSE "closed",
                 !.prompt = a = "expire" /\ ~Fix("expiry"), !.seconds = 0,
                 !.rejected = a = "cancel", !.locked = a = "cancel" /\ Fix("lockout"),
                 !.wifi = IF approve \/ ~Fix("release_staging") THEN "paused" ELSE "idle",
                 !.outcome = IF approve THEN @ ELSE a]
Upload ==
    /\ s.local = "upload"
    /\ \E a \in {"complete","cancel","drop"} :
         s' = [s EXCEPT !.local = IF a = "complete" THEN "staged"
                                  ELSE IF a = "cancel" /\ ~Fix("cancel") THEN @ ELSE "closed",
               !.rejected = a = "cancel", !.locked = a = "cancel" /\ Fix("lockout"),
               !.wifi = IF a = "complete" \/ ~Fix("release_staging") THEN @ ELSE "idle",
               !.outcome = IF a = "complete" THEN @ ELSE a]
LosePower ==
    /\ s.powered /\ fault = "power_loss" /\ (s.local = "staged" \/ s.wifi = "verifying")
    /\ s' = [s EXCEPT !.powered = FALSE]

Commit(origin) ==
    /\ IF origin = "wifi" THEN s.wifi = "verifying" /\ ~Reserved ELSE s.local = "staged"
    /\ LET bad == (~s.powered /\ Fix("power")) \/ (~GoodImage /\ Fix("image"))
       IN IF bad THEN s' = [s EXCEPT !.outcome = "refused", !.local = "closed", !.wifi = "idle"]
          ELSE s' = [s EXCEPT !.source = origin, !.trial = "boot", !.prompt = FALSE,
                     !.wifi = IF origin = "wifi" THEN "swap" ELSE "paused",
                     !.local = IF origin = "wifi" THEN "closed" ELSE "swap"]

Reboot ==
    /\ s.trial = "boot"
    /\ s' = [s EXCEPT !.trial = "proving", !.seconds = 600, !.local = "closed", !.wifi = "idle"]
Prove ==
    /\ s.trial = "proving"
    /\ LET healthy == {"wifi","feed","radio","pps"} \subseteq StationHealth /\ fault # "confirm_failed"
       IN s' = [s EXCEPT !.trial = IF healthy THEN "confirmed" ELSE "reverted",
                !.confirmed = healthy, !.seconds = 0]
Reconcile ==
    /\ s.trial \in {"confirmed","reverted"}
    /\ \E result \in {"matching","other_device","wrong_build","absent"} :
       LET displaced == s.source = "wifi" /\ link # "wifi"
           verified == result = "matching" /\ s.confirmed /\ ~displaced
       IN s' = [s EXCEPT !.returned = result, !.report = s.trial,
                !.outcome = CASE verified \/ ~Fix("verdict") -> "success"
                             [] displaced -> "check_autonomous_update"
                             [] result = "matching" -> "rollback"
                             [] OTHER -> "connect_to_check"]

Step == /\ ~End /\ UNCHANGED <<link,key,fault>>
        /\ IF Swapped THEN Reboot \/ Prove \/ Reconcile
           ELSE WifiCheck \/ WifiChunk \/ Download \/ SwitchDevice \/ Request \/ Answer \/
                Upload \/ LosePower \/ Commit("wifi") \/ Commit("local")
RepeatRequest ==
    /\ End /\ s.rejected /\ ~s.locked /\ link = "ble"
    /\ s' = [s EXCEPT !.prompt = TRUE, !.seconds = 30, !.local = "prompt"]
    /\ UNCHANGED <<link,key,fault>>
Next == Step \/ RepeatRequest \/ (End /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step /\ (s.local # "prompt" \/ Fix("deadline"))
                                /\ (s.trial # "proving" \/ Fix("trial_timer")))
TypeOK == s.seconds \in {0,30,600} /\ s.source \in {"none","wifi","local"}
OneStagingOwner == ~(LocalOwns /\ WifiOwns)
ProdNeverDowngrades == Prod /\ Older => ~WifiOwns /\ ~LocalOwns /\ ~Swapped
AttemptBoundToTarget == s.sent = "none" \/ s.sent = s.bound
TrialNeedsAreSaid == s.local \in {"fetch","prompt","upload","staged","swap"} => TrialNeeds \subseteq s.warned
PromptShownMeansDeviceAsks == s.prompt => s.local = "prompt" /\ s.seconds = 30 /\ link = "ble"
CancelClosesWindow == s.rejected => s.local \notin {"upload","staged"}
RefusalLocksPeer == s.rejected => ~s.prompt /\ s.local # "prompt"
PromptReleasesStaging == s.outcome \in {"expire","cancel","disconnect","drop"} => s.wifi # "paused"
NoUnsafeSwap == Swapped => s.powered /\ GoodImage /\ (s.source = "wifi" => WifiEligible)
SuccessRequiresConfirmation == s.outcome = "success" =>
    s.confirmed /\ s.returned = "matching" /\ s.report = "confirmed" /\
    ((s.source = "wifi" /\ link = "wifi") \/ (s.source = "local" /\ s.sent = s.bound))
UpdateResolves == <>End
StationTrialResolves == (s.trial = "proving") ~> (s.trial \in {"confirmed","reverted"})
=============================================================================
