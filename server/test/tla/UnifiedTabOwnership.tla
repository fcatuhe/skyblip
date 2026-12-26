--------------------------- MODULE UnifiedTabOwnership ---------------------------
CONSTANT Fixes
Fix(x) == x \in Fixes
Links == {"ble","usb","serial_rom"}
Rom == "303a:1001"
Runtime == "1209:5afe"
VARIABLES first, second, s
vars == <<first,second,s>>
Flash == s.one \in {"flashing","absent","enumerating","verify"}
Protected == Flash \/ s.one \in {"activating","uploading"}
OwnsOne == s.one \notin {"released","start","pending"}
OwnsTwo == s.two = "linked"
Init ==
    /\ first \in Links /\ second \in Links
    /\ s = [one |-> "start", two |-> "start", pid |-> IF first = "serial_rom" THEN Rom ELSE Runtime,
            target |-> second, notice |-> "none", watched |-> FALSE, hijacked |-> FALSE,
            spoiled |-> FALSE, late |-> FALSE, lease |-> "free"]

ObserveOne ==
    /\ s.one = "start" /\ s.lease = "free"
    /\ s' = [s EXCEPT !.one = "pending"]
AcquireOne ==
    /\ s.one = "pending"
    /\ s' = IF s.lease = "free" \/ ~Fix("atomic")
            THEN [s EXCEPT !.one = "connecting", !.lease = "one"]
            ELSE [s EXCEPT !.one = "released"]
Begin ==
    /\ s.one = "connecting"
    /\ \E a \in (IF first = "serial_rom" THEN {"flashing"}
                 ELSE {"idle","activating","uploading"}) :
        s' = [s EXCEPT !.one = a]
Unplug ==
    /\ s.one = "flashing"
    /\ s' = [s EXCEPT !.one = "absent", !.pid = "gone"]
FlashAbort ==
    /\ s.one \in {"flashing","absent"}
    /\ s' = [s EXCEPT !.one = "released", !.pid = Rom,
             !.lease = IF Fix("abort") THEN "free" ELSE @]
Enumerate ==
    /\ s.one = "absent"
    /\ s' = [s EXCEPT !.one = "enumerating", !.pid = Runtime]
WatchSerial ==
    /\ s.pid = Runtime /\ ~s.watched
    /\ \E source \in {"same_tab","second_tab"} :
       LET opens == s.lease = "free" \/ (Flash /\ ~Fix("watch"))
       IN s' = [s EXCEPT !.watched = TRUE, !.hijacked = Flash /\ opens,
                !.notice = IF source = "second_tab" /\ ~opens THEN "deferred" ELSE @]
Verify ==
    /\ s.one = "enumerating"
    /\ s' = [s EXCEPT !.one = "verify"]
Release ==
    /\ s.one \in {"verify","idle","activating","uploading"}
    /\ s' = [s EXCEPT !.one = "released", !.lease = "free"]

Request ==
    /\ s.two = "start"
    /\ s' = [s EXCEPT !.two = "waiting"]
MatchesPort == (s.target \in {"ble","usb"} /\ s.pid = Runtime)
               \/ (s.target = "serial_rom" /\ s.pid = Rom)
Reprobe ==
    /\ s.two \in {"waiting","refused"} /\ s.lease = "free" /\ ~MatchesPort
    /\ s' = [s EXCEPT !.target = IF s.pid = Rom THEN "serial_rom" ELSE "usb",
             !.notice = "mode_changed"]
AcquireTwo ==
    /\ MatchesPort \/ ~Fix("pid")
    /\ s.two \in {"waiting","refused"}
    /\ s.lease = "free" \/ (~Fix("lease") /\ s.one = "idle")
    /\ s' = [s EXCEPT !.two = "linked", !.lease = "two", !.notice = "none"]
Refuse ==
    /\ s.two = "waiting" /\ s.lease = "one"
    /\ \E wake \in {"timeout","reply"} :
       LET reason == IF wake = "timeout" /\ ~Fix("timeout") THEN "linux_permission"
                     ELSE IF Protected THEN "busy" ELSE "other_tab"
       IN s' = [s EXCEPT !.two = "refused", !.notice = reason]
Relinquish ==
    /\ s.two = "waiting" /\ OwnsOne /\ (~Protected \/ ~Fix("busy"))
    /\ s' = [s EXCEPT !.one = "released", !.late = s.one = "connecting",
             !.lease = "free", !.spoiled = Protected]
LateConnect ==
    /\ s.late
    /\ s' = [s EXCEPT !.late = FALSE, !.one = IF Fix("cancel") THEN @ ELSE "idle"]

Step ==
    /\ UNCHANGED <<first,second>>
    /\ (ObserveOne \/ AcquireOne \/ Begin \/ Unplug \/ FlashAbort \/ Enumerate \/ WatchSerial \/
        Verify \/ Release \/ Request \/ Reprobe \/ AcquireTwo \/ Refuse \/ Relinquish \/ LateConnect)
Next == Step \/ (OwnsTwo /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step /\ (s.notice # "mode_changed" \/ Fix("retry")))
TypeOK == s.pid \in {Rom,Runtime,"gone"} /\ s.lease \in {"free","one","two"}
SingleOwner == ~(OwnsOne /\ OwnsTwo)
NoMidFlashHijack == ~s.hijacked /\ (Flash => s.lease = "one")
NoStolenWork == ~s.spoiled
NoMisleadingError == s.notice \in {"none","busy","other_tab","deferred","mode_changed"}
RightPort == OwnsTwo => MatchesPort
CancelledStaysClosed == OwnsOne => s.lease = "one"
AbortReleases == s.one = "released" /\ s.pid = Rom => s.lease # "one"
TabSettles == <>OwnsTwo
=============================================================================
