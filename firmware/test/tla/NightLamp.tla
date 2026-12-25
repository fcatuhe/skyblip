------------------------------ MODULE NightLamp ------------------------------
(* Night status-lamp dimming across skyBlip Go and a paired skyBlip Bravo.
   Models Go's front-light duty (context_.state.backlight_permille), immediate
   panel sleep on supply-warned shutdown (ScreenService::park -> sleep_panel),
   AlarmService::sign_off latching (sign_off_backlight_permille_), Go's
   BravoService sending PeerClaim on change, reconnect, and PeerPowerOff
   retries under BLE backpressure (power_off_backlight_permille_), and Bravo's
   PeerService applying claims only from its pinned Go, holding the dimmed
   level across a BLE link drop, and resetting to full brightness in tick()
   whenever !settings_.peer.pinned. *)
EXTENDS Naturals, Sequences

CONSTANTS
  Gos,
  LatchSignOff,    \* TRUE: AlarmService::sign_off latches backlight_permille
  LatchPowerOff,   \* TRUE: BravoService::request_power_off latches backlight_permille
  ResetInTick,     \* TRUE: PeerService::tick resets backlight_permille whenever !pinned
  MaxChanges,
  MaxDrops,
  MaxBusy

First == CHOOSE g \in Gos : TRUE
Levels == {0, 2, 20}

CautionDuty(bl) == IF bl = 0 THEN 1000 ELSE bl * 5

VARIABLES
  goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
  goPhase, goPinned, goOffOwed, goLink, goBusy, goResendOwed, toB,
  bPin, bOffer, bBl, bSignOffBl, bPhase, bTicked,
  goDuty, bDuty, goNightAtOff, bNightAtOff,
  changes, drops, busies

goVars == <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
            goPhase, goPinned, goOffOwed, goLink, goBusy, goResendOwed, toB>>
bravoVars == <<bPin, bOffer, bBl, bSignOffBl, bPhase, bTicked>>
ghostVars == <<goDuty, bDuty, goNightAtOff, bNightAtOff, changes, drops, busies>>
vars == <<goVars, bravoVars, ghostVars>>

GoEffectiveBl(g) == IF goPanelOn[g] THEN goBl[g] ELSE 0

Init ==
  /\ goBl = [g \in Gos |-> 0]
  /\ goPanelOn = [g \in Gos |-> TRUE]
  /\ goClaimedBl = [g \in Gos |-> 0]
  /\ goPowerOffBl = [g \in Gos |-> 0]
  /\ goSignOffBl = [g \in Gos |-> 0]
  /\ goPhase = [g \in Gos |-> "Run"]
  /\ goPinned = [g \in Gos |-> g = First]
  /\ goOffOwed = [g \in Gos |-> FALSE]
  /\ goLink = [g \in Gos |-> g = First]
  /\ goBusy = [g \in Gos |-> FALSE]
  /\ goResendOwed = [g \in Gos |-> FALSE]
  /\ toB = [g \in Gos |-> <<>>]
  /\ bPin = First
  /\ bOffer = "none"
  /\ bBl = 0
  /\ bSignOffBl = 0
  /\ bPhase = "Run"
  /\ bTicked = TRUE
  /\ goDuty = [g \in Gos |-> 0]
  /\ bDuty = 0
  /\ goNightAtOff = [g \in Gos |-> 0]
  /\ bNightAtOff = 0
  /\ changes = 0 /\ drops = 0 /\ busies = 0

\* ------------------------------------------------------------------ Go actions
GoSetBacklight(g, lv) ==
  /\ goPhase[g] = "Run" /\ goBl[g] # lv /\ changes < MaxChanges
  /\ goBl' = [goBl EXCEPT ![g] = lv]
  /\ changes' = changes + 1
  /\ UNCHANGED <<goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl, goPhase,
                 goPinned, goOffOwed, goLink, goBusy, goResendOwed, toB,
                 bravoVars, goDuty, bDuty, goNightAtOff, bNightAtOff,
                 drops, busies>>

\* BravoService::tick / came_up -> claim(now_ms) on change, reconnect, or pairing
GoSendClaim(g) ==
  /\ goPhase[g] = "Run" /\ goLink[g] /\ Len(toB[g]) < 1
  /\ (goClaimedBl[g] # GoEffectiveBl(g) \/ goResendOwed[g])
  /\ IF ~goBusy[g]
     THEN /\ toB' = [toB EXCEPT ![g] = Append(@,
                      [paired |-> goPinned[g], powerOff |-> FALSE, bl |-> GoEffectiveBl(g)])]
          /\ goClaimedBl' = [goClaimedBl EXCEPT ![g] = GoEffectiveBl(g)]
          /\ goResendOwed' = [goResendOwed EXCEPT ![g] = FALSE]
     ELSE UNCHANGED <<toB, goClaimedBl, goResendOwed>>
  /\ UNCHANGED <<goBl, goPanelOn, goPowerOffBl, goSignOffBl, goPhase,
                 goPinned, goOffOwed, goLink, goBusy, bravoVars, ghostVars>>

\* Shell::drive_shutdown: request_peer_power_off, alarm.sign_off, park_glass
GoStartShutdown(g, sleepNow) ==
  /\ goPhase[g] = "Run" /\ g = First
  /\ goPhase' = [goPhase EXCEPT ![g] = "SignOff"]
  /\ goNightAtOff' = [goNightAtOff EXCEPT ![g] = GoEffectiveBl(g)]
  /\ goSignOffBl' = [goSignOffBl EXCEPT ![g] = GoEffectiveBl(g)]
  /\ goPowerOffBl' = [goPowerOffBl EXCEPT ![g] =
        IF LatchPowerOff THEN GoEffectiveBl(g) ELSE goClaimedBl[g]]
  /\ goOffOwed' = [goOffOwed EXCEPT ![g] = goPinned[g]]
  /\ goPanelOn' = [goPanelOn EXCEPT ![g] = ~sleepNow]
  /\ UNCHANGED <<goBl, goClaimedBl, goPinned, goLink, goBusy, goResendOwed, toB,
                 bravoVars, goDuty, bDuty, bNightAtOff, changes, drops, busies>>

\* Panel finishes parking later during SignOff
GoPanelSleep(g) ==
  /\ goPhase[g] = "SignOff" /\ goPanelOn[g]
  /\ goPanelOn' = [goPanelOn EXCEPT ![g] = FALSE]
  /\ UNCHANGED <<goBl, goClaimedBl, goPowerOffBl, goSignOffBl, goPhase,
                 goPinned, goOffOwed, goLink, goBusy, goResendOwed, toB,
                 bravoVars, ghostVars>>

\* AlarmService::advance_sign emits a SignOff red pulse on Go
GoEmitSignOff(g) ==
  /\ goPhase[g] = "SignOff"
  /\ LET bl == IF LatchSignOff THEN goSignOffBl[g] ELSE GoEffectiveBl(g) IN
     goDuty' = [goDuty EXCEPT ![g] = CautionDuty(bl)]
  /\ UNCHANGED <<goVars, bravoVars, bDuty, goNightAtOff, bNightAtOff,
                 changes, drops, busies>>

\* BravoService::drive_power_off retries claim(now_ms, true)
GoSendPowerOff(g) ==
  /\ goPhase[g] = "SignOff" /\ goOffOwed[g] /\ goLink[g] /\ Len(toB[g]) < 1
  /\ IF ~goBusy[g]
     THEN LET sentBl == IF LatchPowerOff THEN goPowerOffBl[g] ELSE goClaimedBl[g] IN
          /\ toB' = [toB EXCEPT ![g] = Append(@,
                      [paired |-> goPinned[g], powerOff |-> TRUE, bl |-> sentBl])]
          /\ goClaimedBl' = [goClaimedBl EXCEPT ![g] = sentBl]
          /\ goOffOwed' = [goOffOwed EXCEPT ![g] = FALSE]
     ELSE UNCHANGED <<toB, goClaimedBl, goOffOwed>>
  /\ UNCHANGED <<goBl, goPanelOn, goPowerOffBl, goSignOffBl, goPhase,
                 goPinned, goLink, goBusy, goResendOwed, bravoVars, ghostVars>>

\* Go unpairs and sends farewell claim (paired = FALSE)
GoUnpair(g) ==
  /\ goPhase[g] = "Run" /\ goPinned[g] /\ goLink[g] /\ Len(toB[g]) < 1 /\ ~goBusy[g]
  /\ goPinned' = [goPinned EXCEPT ![g] = FALSE]
  /\ toB' = [toB EXCEPT ![g] = Append(@,
              [paired |-> FALSE, powerOff |-> FALSE, bl |-> GoEffectiveBl(g)])]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goOffOwed, goLink, goBusy, goResendOwed,
                 bravoVars, ghostVars>>

\* BLE link connect (came_up owes a fresh claim), drop, and backpressure
LinkConnect(g) ==
  /\ ~goLink[g] /\ goPhase[g] = "Run" /\ bPhase = "Run"
  /\ goLink' = [goLink EXCEPT ![g] = TRUE]
  /\ goBusy' = [goBusy EXCEPT ![g] = FALSE]
  /\ goResendOwed' = [goResendOwed EXCEPT ![g] = TRUE]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goPinned, goOffOwed, toB, bravoVars, ghostVars>>

LinkDrop(g) ==
  /\ goLink[g] /\ drops < MaxDrops
  /\ drops' = drops + 1
  /\ goLink' = [goLink EXCEPT ![g] = FALSE]
  /\ goBusy' = [goBusy EXCEPT ![g] = FALSE]
  /\ toB' = [toB EXCEPT ![g] = <<>>]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goPinned, goOffOwed, goResendOwed, bravoVars,
                 goDuty, bDuty, goNightAtOff, bNightAtOff, changes, busies>>

LinkBusy(g) ==
  /\ goLink[g] /\ ~goBusy[g] /\ busies < MaxBusy
  /\ busies' = busies + 1
  /\ goBusy' = [goBusy EXCEPT ![g] = TRUE]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goPinned, goOffOwed, goLink, goResendOwed, toB,
                 bravoVars, goDuty, bDuty, goNightAtOff, bNightAtOff,
                 changes, drops>>

LinkUnbusy(g) ==
  /\ goBusy[g]
  /\ goBusy' = [goBusy EXCEPT ![g] = FALSE]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goPinned, goOffOwed, goLink, goResendOwed, toB,
                 bravoVars, ghostVars>>

\* ------------------------------------------------------------------ Bravo actions
\* PeerService::take processes one PeerClaim frame inside PeerService::tick
BravoTake(g) ==
  /\ bPhase = "Run" /\ toB[g] # <<>>
  /\ LET f == Head(toB[g])
         isPinned == bPin = g /\ f.paired
         isUnpin == bPin = g /\ ~f.paired
         isCommit == bOffer = g /\ f.paired
     IN
     /\ toB' = [toB EXCEPT ![g] = Tail(@)]
     /\ bPin' = IF isUnpin THEN "none" ELSE IF isCommit THEN g ELSE bPin
     /\ bOffer' = IF isCommit THEN "none" ELSE bOffer
     /\ bBl' = IF isPinned \/ isCommit THEN f.bl ELSE bBl
     /\ bTicked' = FALSE
     /\ IF isPinned /\ f.powerOff
        THEN /\ bPhase' = "SignOff"
             /\ bSignOffBl' = f.bl
             /\ bNightAtOff' = goNightAtOff[g]
        ELSE UNCHANGED <<bPhase, bSignOffBl, bNightAtOff>>
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goPinned, goOffOwed, goLink, goBusy, goResendOwed,
                 goDuty, bDuty, goNightAtOff, changes, drops, busies>>

\* Rest of PeerService::tick after draining peer_rx: !settings_.peer.pinned => backlight_permille = 0
BravoTick ==
  /\ bPhase = "Run" /\ ~bTicked /\ \A g \in Gos : toB[g] = <<>>
  /\ bTicked' = TRUE
  /\ bBl' = IF ResetInTick /\ bPin = "none" THEN 0 ELSE bBl
  /\ UNCHANGED <<goVars, bPin, bOffer, bSignOffBl, bPhase, ghostVars>>

\* Pilot accepts a new Go's pairing request on Bravo (Pairing::answer)
BravoOffer(g) ==
  /\ bPhase = "Run" /\ goLink[g] /\ bPin # g /\ bOffer = "none" /\ changes < MaxChanges
  /\ changes' = changes + 1
  /\ bOffer' = g
  /\ goPinned' = [goPinned EXCEPT ![g] = TRUE]
  /\ goResendOwed' = [goResendOwed EXCEPT ![g] = TRUE]
  /\ UNCHANGED <<goBl, goPanelOn, goClaimedBl, goPowerOffBl, goSignOffBl,
                 goPhase, goOffOwed, goLink, goBusy, toB,
                 bPin, bBl, bSignOffBl, bPhase, bTicked,
                 goDuty, bDuty, goNightAtOff, bNightAtOff, drops, busies>>

\* AlarmService::advance_sign emits a SignOff red pulse on Bravo
BravoEmitSignOff ==
  /\ bPhase = "SignOff"
  /\ bDuty' = CautionDuty(bSignOffBl)
  /\ UNCHANGED <<goVars, bravoVars, goDuty, goNightAtOff, bNightAtOff,
                 changes, drops, busies>>

Next ==
  \/ \E g \in Gos :
       \/ \E lv \in Levels : GoSetBacklight(g, lv)
       \/ GoSendClaim(g)
       \/ GoStartShutdown(g, TRUE) \/ GoStartShutdown(g, FALSE)
       \/ GoPanelSleep(g)
       \/ GoEmitSignOff(g)
       \/ GoSendPowerOff(g)
       \/ GoUnpair(g)
       \/ LinkConnect(g) \/ LinkDrop(g) \/ LinkBusy(g) \/ LinkUnbusy(g)
       \/ BravoTake(g)
       \/ BravoOffer(g)
  \/ BravoTick
  \/ BravoEmitSignOff

Spec == Init /\ [][Next]_vars
        /\ WF_vars(BravoTick)
        /\ \A g \in Gos :
             /\ WF_vars(LinkUnbusy(g))
             /\ WF_vars(GoSendClaim(g))
             /\ WF_vars(BravoTake(g))

\* ------------------------------------------------------------------ Properties
TypeOK ==
  /\ \A g \in Gos : goBl[g] \in Levels /\ goPhase[g] \in {"Run", "SignOff", "Off"}
  /\ bBl \in Levels /\ bPhase \in {"Run", "SignOff", "Off"}

GoSignOffMatchesNight ==
  \A g \in Gos : goDuty[g] # 0 => goDuty[g] = CautionDuty(goNightAtOff[g])

BravoSignOffMatchesNight ==
  bDuty # 0 => bDuty = CautionDuty(bNightAtOff)

UnpairedBravoIsBright ==
  (bPhase = "Run" /\ bTicked /\ bPin = "none") => bBl = 0

SyncedWhenSettled ==
  \A g \in Gos :
    (bPin = g /\ goPinned[g] /\ goPhase[g] = "Run" /\ bPhase = "Run" /\
     goLink[g] /\ ~goResendOwed[g] /\ goClaimedBl[g] = GoEffectiveBl(g) /\
     toB[g] = <<>> /\ bTicked)
    => bBl = GoEffectiveBl(g)

BravoSyncsWhileLinked ==
  \A g \in Gos :
    (bPin = g /\ goPinned[g] /\ goPhase[g] = "Run" /\ bPhase = "Run" /\ goLink[g])
    ~> (bPin # g \/ ~goPinned[g] \/ goPhase[g] # "Run" \/ bPhase # "Run" \/
        ~goLink[g] \/ bBl = GoEffectiveBl(g))

=============================================================================
