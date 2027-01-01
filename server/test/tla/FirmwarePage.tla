---------------------------- MODULE FirmwarePage ----------------------------
EXTENDS Naturals

CONSTANT Fixed, NoticeMode

None == "none"
NoVersion == 0
Images == {"b1", "b2", "f2"}
Version(i) == IF i = "b1" THEN 1 ELSE 2
Newest == "b2"

Phases == {"offline", "ready", "asking", "confirming", "uploading", "installing", "rebooting"}
Working == {"asking", "confirming", "uploading", "installing", "rebooting"}
Linked == {"ready", "asking", "confirming", "uploading", "installing"}

VARIABLE s

Init ==
    \E d \in Images :
        s = [running |-> "b1", image |-> "confirmed", staged |-> None, flight |-> "ground",
             phase |-> "offline", task |-> None, file |-> None, refused |-> FALSE,
             attempted |-> NoVersion, restarted |-> FALSE, offered |-> FALSE,
             open |-> TRUE, picked |-> FALSE, taking |-> None, takingDisk |-> FALSE,
             shelf |-> None, fileFromShelf |-> FALSE, inputHeld |-> FALSE, disk |-> d,
             clicked |-> None, restartedSinceClick |-> FALSE, pickedSinceClick |-> FALSE,
             target |-> IF NoticeMode = "none" THEN Newest ELSE "b1",
             offeredTarget |-> None, secNotice |-> FALSE, secOwed |-> FALSE, fwNotice |-> FALSE,
             needsFull |-> FALSE, stashedSec |-> FALSE]

OfferInit ==
    s = [running |-> "b1", image |-> "confirmed", staged |-> None, flight |-> "ground",
         phase |-> "ready", task |-> None, file |-> None, refused |-> FALSE,
         attempted |-> NoVersion, restarted |-> FALSE, offered |-> FALSE,
         open |-> TRUE, picked |-> FALSE, taking |-> None, takingDisk |-> FALSE,
         shelf |-> None, fileFromShelf |-> FALSE, inputHeld |-> FALSE, disk |-> "b1",
         clicked |-> None, restartedSinceClick |-> FALSE, pickedSinceClick |-> FALSE,
         target |-> "b1", offeredTarget |-> None, secNotice |-> FALSE, secOwed |-> FALSE,
         fwNotice |-> FALSE, needsFull |-> FALSE, stashedSec |-> FALSE]

Idle == s.phase = "ready" /\ s.flight = "ground"
Asks == Idle /\ ~s.refused
Settling == s.phase = "ready" /\ s.image = "probation"
Busy == s.phase \in Working \/ s.image = "probation"
Done == s.attempted # NoVersion /\ (Fixed => s.restarted)
        /\ Version(s.running) = s.attempted /\ s.image = "confirmed"
Upgrade == IF s.file = None THEN None
           ELSE IF Version(s.file) > Version(s.running) THEN "true" ELSE "false"
InstallShown == ~(s.refused \/ (s.phase \in Working /\ s.phase # "asking") \/ Settling \/ Done
                  \/ (Upgrade = "false" /\ ~s.picked))
InstallEnabled == Asks /\ s.file # None /\ s.taking = None
Offered == s.open /\ InstallShown /\ InstallEnabled
CanPick == s.open /\ Idle /\ s.taking = None /\ ~Busy
NoRecord == s.restarted /\ s.attempted # NoVersion /\ Version(s.running) # s.attempted
            /\ s.image = "confirmed"

Step(t) == s' = IF ~Fixed /\ t.open /\ t.phase = "rebooting" THEN [t EXCEPT !.restarted = TRUE] ELSE t

Taking(t, i, disk) ==
    [t EXCEPT !.taking = i, !.takingDisk = disk, !.file = None, !.fileFromShelf = FALSE,
              !.attempted = IF Fixed THEN NoVersion ELSE t.attempted,
              !.restarted = IF Fixed THEN FALSE ELSE t.restarted]

Pick(i) ==
    /\ CanPick /\ i # s.shelf
    /\ Step([Taking(s, i, FALSE) EXCEPT !.picked = TRUE, !.inputHeld = FALSE, !.shelf = i,
                                        !.pickedSinceClick = TRUE])

ChooseFile ==
    /\ CanPick /\ ~s.inputHeld
    /\ Step([Taking(s, s.disk, TRUE) EXCEPT !.picked = TRUE, !.inputHeld = TRUE, !.shelf = None,
                                            !.pickedSinceClick = TRUE])

Rebuild == \E d \in Images \ {s.disk} : Step([s EXCEPT !.disk = d])

Fetched ==
    /\ s.taking # None
    /\ Step([s EXCEPT !.file = s.taking, !.fileFromShelf = ~s.takingDisk, !.taking = None,
                      !.takingDisk = FALSE])

OfferAllowed ==
    IF NoticeMode = "as_was" THEN ~s.secNotice /\ ~s.fwNotice /\ ~s.needsFull
    ELSE ~s.fwNotice /\ ~s.needsFull

OfferNewest ==
    IF NoticeMode = "none" THEN
        /\ s.phase \in Linked /\ s.file = None /\ s.taking = None /\ ~s.offered
        /\ Step([Taking(s, Newest, FALSE) EXCEPT !.offered = TRUE,
                                                 !.picked = IF Fixed THEN FALSE ELSE s.picked])
    ELSE
        /\ s.phase = "ready" /\ s.taking = None /\ ~s.picked
        /\ s.offeredTarget # s.target /\ OfferAllowed
        /\ Step([Taking(s, s.target, FALSE) EXCEPT !.offered = TRUE,
                                                   !.offeredTarget = s.target,
                                                   !.picked = FALSE,
                                                   !.secNotice = IF NoticeMode = "wipe_as_was" THEN FALSE ELSE s.secNotice])

FetchedNeedsFull ==
    /\ NoticeMode # "none" /\ s.taking = "b2" /\ ~s.needsFull
    /\ Step([s EXCEPT !.file = "b2", !.fileFromShelf = TRUE, !.taking = None, !.takingDisk = FALSE,
                      !.needsFull = TRUE,
                      !.stashedSec = IF NoticeMode = "fixed" THEN s.secNotice ELSE FALSE,
                      !.secNotice = FALSE])

UpgradeToFull ==
    /\ NoticeMode # "none" /\ s.phase = "ready" /\ s.needsFull /\ s.taking = None
    /\ Step([Taking(s, "f2", FALSE) EXCEPT !.needsFull = FALSE,
                                           !.secNotice = s.stashedSec,
                                           !.stashedSec = FALSE])

SaveSetting ==
    /\ NoticeMode # "none" /\ s.phase = "ready" /\ ~s.secNotice /\ ~s.needsFull
    /\ Step([s EXCEPT !.secNotice = TRUE, !.secOwed = TRUE])

FirmwareNotice ==
    /\ NoticeMode # "none" /\ s.phase = "ready" /\ ~s.fwNotice
    /\ Step([s EXCEPT !.fwNotice = TRUE])

SwitchChannel ==
    /\ NoticeMode # "none" /\ s.phase = "ready" /\ s.target = "b1"
    /\ Step([s EXCEPT !.target = "b2",
                      !.fwNotice = IF NoticeMode = "fixed" THEN FALSE ELSE s.fwNotice])

ClickInstall ==
    /\ Offered
    /\ Step([s EXCEPT !.attempted = Version(s.file), !.restarted = FALSE,
                      !.phase = "asking", !.task = "dfu",
                      !.inputHeld = IF Fixed THEN FALSE ELSE s.inputHeld,
                      !.clicked = s.file, !.restartedSinceClick = FALSE, !.pickedSinceClick = FALSE])

Pending == s.phase = "asking" /\ s.task = "dfu" /\ Step([s EXCEPT !.phase = "confirming"])

Grant ==
    /\ s.phase \in {"asking", "confirming"} /\ s.task = "dfu"
    /\ Step([s EXCEPT !.phase = "uploading", !.task = "install"])

RefuseOnGlass ==
    /\ s.phase = "confirming"
    /\ Step([s EXCEPT !.phase = "ready", !.task = None, !.refused = TRUE])

Unanswered ==
    /\ s.phase \in {"asking", "confirming"} /\ s.task = "dfu"
    /\ Step([s EXCEPT !.phase = "ready", !.task = None])

UploadFails == s.phase = "uploading" /\ Step([s EXCEPT !.phase = "ready", !.task = None])

Lands ==
    /\ s.phase = "uploading"
    /\ \/ Step([s EXCEPT !.phase = "asking", !.staged = s.file])
       \/ Step([s EXCEPT !.phase = "installing", !.task = None, !.staged = s.file])

Verdict ==
    /\ s.phase = "asking" /\ s.task = "install"
    /\ \/ Step([s EXCEPT !.phase = "installing", !.task = None])
       \/ Step([s EXCEPT !.phase = "ready", !.task = None, !.staged = None])

AwaitingRestart == s.phase = "installing" \/ (s.phase = "asking" /\ s.task = "install")

Restart ==
    /\ AwaitingRestart
    /\ \E outcome \in {"swap", "old", "reverted"} :
        Step([s EXCEPT !.phase = "rebooting", !.task = None, !.refused = FALSE,
                       !.running = IF outcome = "swap" THEN s.staged ELSE s.running,
                       !.image = CASE outcome = "swap" -> "probation"
                                   [] outcome = "old" -> "confirmed"
                                   [] OTHER -> "reverted",
                       !.staged = None,
                       !.restarted = IF Fixed /\ s.attempted # NoVersion THEN TRUE ELSE s.restarted,
                       !.restartedSinceClick = TRUE])

Back == s.phase = "rebooting" /\ Step([s EXCEPT !.phase = "ready"])

NotBack == s.phase = "rebooting" /\ Step([s EXCEPT !.phase = "offline"])

Settle == s.image = "probation" /\ Step([s EXCEPT !.image = "confirmed"])

Drop ==
    /\ s.phase \in Linked /\ ~AwaitingRestart
    /\ Step([s EXCEPT !.phase = "offline", !.task = None, !.refused = FALSE, !.offered = FALSE,
                      !.offeredTarget = None, !.secNotice = FALSE, !.secOwed = FALSE, !.fwNotice = FALSE,
                      !.needsFull = FALSE, !.stashedSec = FALSE])

Connect == s.phase = "offline" /\ Step([s EXCEPT !.phase = "ready"])

Fly == Step([s EXCEPT !.flight = IF s.flight = "ground" THEN "air" ELSE "ground"])

Leave == s.open /\ Step([s EXCEPT !.open = FALSE])

Return ==
    /\ ~s.open
    /\ Step([s EXCEPT !.open = TRUE, !.inputHeld = FALSE,
                      !.picked = IF Fixed THEN s.picked ELSE FALSE,
                      !.shelf = IF s.fileFromShelf THEN s.file ELSE None])

Next ==
    \/ \E i \in Images : Pick(i)
    \/ ChooseFile \/ Rebuild \/ Fetched \/ OfferNewest \/ ClickInstall
    \/ Pending \/ Grant \/ RefuseOnGlass \/ Unanswered \/ UploadFails \/ Lands \/ Verdict
    \/ Restart \/ Back \/ NotBack \/ Settle \/ Drop \/ Connect \/ Fly \/ Leave \/ Return

Spec == Init /\ [][Next]_s

TypeOK ==
    /\ s.phase \in Phases
    /\ s.running \in Images
    /\ s.file \in Images \cup {None}
    /\ s.taking \in Images \cup {None}
    /\ s.attempted \in {NoVersion, 1, 2}

PickIsInstallable ==
    Asks /\ s.open /\ s.pickedSinceClick /\ s.taking = None /\ ~Settling => Offered

NextBuildLoadable == CanPick /\ ~s.pickedSinceClick => ~s.inputHeld

DoneMeansInstalled ==
    Done => s.restartedSinceClick /\ s.clicked # None /\ Version(s.running) = Version(s.clicked)

SuccessIsSaid ==
    s.open /\ s.phase = "ready" /\ s.clicked # None /\ s.restartedSinceClick /\ ~s.pickedSinceClick
    /\ Version(s.running) = Version(s.clicked) /\ s.image = "confirmed"
    => Done

FailureIsSaid ==
    s.open /\ s.phase = "ready" /\ s.clicked # None /\ s.restartedSinceClick /\ ~s.pickedSinceClick
    /\ Version(s.running) # Version(s.clicked) /\ s.image = "confirmed"
    => NoRecord

OfferNext ==
    \/ OfferNewest \/ Fetched \/ FetchedNeedsFull \/ UpgradeToFull
    \/ SaveSetting \/ FirmwareNotice \/ SwitchChannel
    \/ (\E i \in {"b1", "b2"} : Pick(i))
    \/ Drop \/ Connect

OfferSpec == OfferInit /\ [][OfferNext]_s

SectionNoticeKept == (s.secOwed /\ ~s.needsFull) => s.secNotice

ChannelOfferEnabled ==
    (s.phase = "ready" /\ s.taking = None /\ ~s.picked /\ ~s.fwNotice /\ ~s.needsFull /\ s.offeredTarget # s.target)
    => OfferAllowed

=============================================================================
