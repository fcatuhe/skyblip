-------------------------- MODULE PeerPowerOff --------------------------
(* Paired switch-off between a Go (T-Echo Plus) and a Bravo (MeshTracker X1)
   in Button and Cable power modes.
   Models each unit's power lifecycle (PowerLife.tla: mode, underway, cable,
   button, latch, ShutdownSequencer, CableWatch, ChargePath, system_off walk)
   coupled over the paired BLE link (Go as central sending PeerClaim, Bravo as
   peripheral sending PeerHealth).
   Verifies all four (GoSw, BravoSw) combinations, shared vs separate cables,
   BLE backpressure, airborne and firmware-upload guards, and why CableGone
   and LinkRequest must not propagate across the peer link. *)
EXTENDS Naturals, Sequences

CONSTANTS
  GoSw,                    \* "Button" or "Cable"
  BravoSw,                 \* "Button" or "Cable"
  SharedCable,             \* TRUE: one bus feeds both units; FALSE: separate cables
  PropagateCableGone,      \* TRUE: CableGone asks the peer to switch off too
  RefuseCableGoneOnCable,  \* TRUE: a Cable-mode peer with cable in ignores CableGone
  RetryDuringPark,         \* TRUE: keep retrying peer power-off during Parking
  AllowAloftAndUpdate,     \* TRUE: explore Airborne and OTA updating states
  GuardFlightAndUpdate,    \* TRUE: block peer power-off while Airborne or updating
  InitialCable,            \* TRUE: both start plugged in; FALSE: on battery
  MaxEnv,                  \* bound on cable/button environment edges
  MaxReq,                  \* bound on LinkRequest/LowBattery/Install requests
  MaxDrop,                 \* bound on spontaneous BLE link drops
  MaxBusy                  \* bound on BLE WouldBlock backpressure events

Units == {"Go", "Bravo"}
Other(u) == IF u = "Go" THEN "Bravo" ELSE "Go"
Sw(u) == IF u = "Go" THEN GoSw ELSE BravoSw
Charges(u) == u = "Bravo"
ButtonWakes(u) == u = "Bravo" \/ Sw(u) = "Button"

ButtonOffReasons == {"LongPress", "Stow"}
PilotReasons == {"LongPress", "Stow", "LinkRequest"}
EndsSwitchedOff(r) == r \in {"LongPress", "Stow", "LinkRequest", "LowBattery", "CableGone", "PeerPowerOff"}
Propagates(r) == r \in ButtonOffReasons \/ (PropagateCableGone /\ r = "CableGone")

VARIABLES
  mode,           \* "off", "run", "charge", "walk"
  underway,       \* "Running", "SwitchingOff", "Charging"
  cable, btn, latch,
  airborne, updating,
  phase, reason, parkT, relSeen, relT, released,
  parkedOffCable, seen, goneT,
  pressed, cRelSeen, cRelT, settleT,
  offOwed, offKind, offSent,
  link, busy, toB, toG,
  envN, reqN, dropN, busyN,
  pilotOff, cableInRun, peerOffFrom, cableReturnSplit

vars == <<mode, underway, cable, btn, latch, airborne, updating, phase, reason,
          parkT, relSeen, relT, released, parkedOffCable, seen, goneT, pressed,
          cRelSeen, cRelT, settleT, offOwed, offKind, offSent, link, busy, toB,
          toG, envN, reqN, dropN, busyN, pilotOff, cableInRun, peerOffFrom,
          cableReturnSplit>>

powerVars == <<mode, underway, cable, btn, latch, airborne, updating, phase,
               reason, parkT, relSeen, relT, released, parkedOffCable, seen,
               goneT, pressed, cRelSeen, cRelT, settleT>>
peerVars == <<offOwed, offKind, offSent>>
linkVars == <<link, busy, toB, toG>>

BootUnit(u, targetMode, c) ==
  /\ mode' = [mode EXCEPT ![u] = targetMode]
  /\ underway' = [underway EXCEPT ![u] = IF targetMode = "run" THEN "Running" ELSE "Charging"]
  /\ latch' = [latch EXCEPT ![u] = FALSE]
  /\ airborne' = [airborne EXCEPT ![u] = FALSE]
  /\ updating' = [updating EXCEPT ![u] = FALSE]
  /\ phase' = [phase EXCEPT ![u] = "Running"]
  /\ reason' = [reason EXCEPT ![u] = "None"]
  /\ parkT' = [parkT EXCEPT ![u] = "none"]
  /\ relSeen' = [relSeen EXCEPT ![u] = FALSE]
  /\ relT' = [relT EXCEPT ![u] = "none"]
  /\ released' = [released EXCEPT ![u] = FALSE]
  /\ parkedOffCable' = [parkedOffCable EXCEPT ![u] = FALSE]
  /\ seen' = [seen EXCEPT ![u] = c]
  /\ goneT' = [goneT EXCEPT ![u] = "none"]
  /\ pressed' = [pressed EXCEPT ![u] = FALSE]
  /\ cRelSeen' = [cRelSeen EXCEPT ![u] = FALSE]
  /\ cRelT' = [cRelT EXCEPT ![u] = "none"]
  /\ settleT' = [settleT EXCEPT ![u] = "none"]
  /\ offOwed' = [offOwed EXCEPT ![u] = FALSE]
  /\ offKind' = [offKind EXCEPT ![u] = "none"]
  /\ offSent' = [offSent EXCEPT ![u] = FALSE]
  /\ cableInRun' = [cableInRun EXCEPT ![u] = (targetMode = "run" /\ c)]
  /\ peerOffFrom' = [peerOffFrom EXCEPT ![u] = "None"]

DropLink ==
  /\ link' = "Down" /\ busy' = FALSE /\ toB' = <<>> /\ toG' = <<>>

Settle(seenV, t, b) ==
  IF b THEN <<FALSE, "none", FALSE>>
  ELSE IF ~seenV THEN <<TRUE, "fresh", FALSE>>
  ELSE <<TRUE, t, t = "old">>

Age(t) == IF t = "fresh" THEN "old" ELSE t

\* ------------------------------------------------------------------ Init
Init ==
  /\ mode = [u \in Units |-> "run"]
  /\ underway = [u \in Units |-> "Running"]
  /\ cable = [u \in Units |-> InitialCable]
  /\ btn = [u \in Units |-> FALSE]
  /\ latch = [u \in Units |-> FALSE]
  /\ airborne = [u \in Units |-> FALSE]
  /\ updating = [u \in Units |-> FALSE]
  /\ phase = [u \in Units |-> "Running"]
  /\ reason = [u \in Units |-> "None"]
  /\ parkT = [u \in Units |-> "none"]
  /\ relSeen = [u \in Units |-> FALSE]
  /\ relT = [u \in Units |-> "none"]
  /\ released = [u \in Units |-> FALSE]
  /\ parkedOffCable = [u \in Units |-> FALSE]
  /\ seen = [u \in Units |-> InitialCable]
  /\ goneT = [u \in Units |-> "none"]
  /\ pressed = [u \in Units |-> FALSE]
  /\ cRelSeen = [u \in Units |-> FALSE]
  /\ cRelT = [u \in Units |-> "none"]
  /\ settleT = [u \in Units |-> "none"]
  /\ offOwed = [u \in Units |-> FALSE]
  /\ offKind = [u \in Units |-> "none"]
  /\ offSent = [u \in Units |-> FALSE]
  /\ link = "Up" /\ busy = FALSE /\ toB = <<>> /\ toG = <<>>
  /\ envN = 0 /\ reqN = 0 /\ dropN = 0 /\ busyN = 0
  /\ pilotOff = [u \in Units |-> FALSE]
  /\ cableInRun = [u \in Units |-> InitialCable]
  /\ peerOffFrom = [u \in Units |-> "None"]
  /\ cableReturnSplit = FALSE

\* ------------------------------------------------------------------ BLE link
LinkConnect ==
  /\ link = "Down"
  /\ mode["Go"] = "run" /\ phase["Go"] = "Running"
  /\ mode["Bravo"] = "run" /\ phase["Bravo"] = "Running"
  /\ link' = "Up" /\ busy' = FALSE /\ toB' = <<>> /\ toG' = <<>>
  /\ UNCHANGED <<powerVars, peerVars, envN, reqN, dropN, busyN, pilotOff,
                 cableInRun, peerOffFrom, cableReturnSplit>>

LinkDrop ==
  /\ link = "Up" /\ dropN < MaxDrop
  /\ dropN' = dropN + 1
  /\ DropLink
  /\ UNCHANGED <<powerVars, peerVars, envN, reqN, busyN, pilotOff,
                 cableInRun, peerOffFrom, cableReturnSplit>>

LinkBusy ==
  /\ link = "Up" /\ ~busy /\ busyN < MaxBusy
  /\ busyN' = busyN + 1 /\ busy' = TRUE
  /\ UNCHANGED <<powerVars, peerVars, link, toB, toG, envN, reqN, dropN,
                 pilotOff, cableInRun, peerOffFrom, cableReturnSplit>>

LinkUnbusy ==
  /\ busy /\ busy' = FALSE
  /\ UNCHANGED <<powerVars, peerVars, link, toB, toG, envN, reqN, dropN, busyN,
                 pilotOff, cableInRun, peerOffFrom, cableReturnSplit>>

\* ------------------------------------------------------------------ Flight & update toggles
ToggleAirborne(u) ==
  /\ AllowAloftAndUpdate /\ envN < MaxEnv
  /\ mode[u] = "run" /\ phase[u] = "Running"
  /\ envN' = envN + 1
  /\ airborne' = [airborne EXCEPT ![u] = ~@]
  /\ UNCHANGED <<mode, underway, cable, btn, latch, updating, phase, reason, parkT,
                 relSeen, relT, released, parkedOffCable, seen, goneT, pressed,
                 cRelSeen, cRelT, settleT, peerVars, linkVars, reqN, dropN, busyN,
                 pilotOff, cableInRun, peerOffFrom, cableReturnSplit>>

ToggleUpdating(u) ==
  /\ AllowAloftAndUpdate /\ envN < MaxEnv
  /\ mode[u] = "run" /\ phase[u] = "Running" /\ ~airborne[u]
  /\ envN' = envN + 1
  /\ updating' = [updating EXCEPT ![u] = ~@]
  /\ UNCHANGED <<mode, underway, cable, btn, latch, airborne, phase, reason, parkT,
                 relSeen, relT, released, parkedOffCable, seen, goneT, pressed,
                 cRelSeen, cRelT, settleT, peerVars, linkVars, reqN, dropN, busyN,
                 pilotOff, cableInRun, peerOffFrom, cableReturnSplit>>

\* ------------------------------------------------------------------ Environment
CablePlugUnit(u) ==
  /\ ~SharedCable /\ envN < MaxEnv /\ ~cable[u]
  /\ envN' = envN + 1
  /\ cable' = [cable EXCEPT ![u] = TRUE]
  /\ pilotOff' = [pilotOff EXCEPT ![u] =
        IF (Sw(u) = "Cable" /\ mode[u] \in {"off", "walk"}) \/ (mode[u] = "off" /\ btn[u])
        THEN FALSE ELSE @]
  /\ IF mode[u] = "off"
     THEN LET p == IF btn[u] THEN "run"
                   ELSE IF Sw(u) = "Cable" THEN "run"
                   ELSE IF Charges(u) THEN "charge"
                   ELSE "off"
          IN IF p = "off"
             THEN /\ UNCHANGED <<mode, underway, btn, latch, airborne, updating, phase, reason,
                                 parkT, relSeen, relT, released, parkedOffCable, seen, goneT,
                                 pressed, cRelSeen, cRelT, settleT, peerVars, linkVars, reqN,
                                 dropN, busyN, cableInRun, peerOffFrom, cableReturnSplit>>
             ELSE /\ BootUnit(u, p, TRUE)
                  /\ UNCHANGED <<btn, linkVars, reqN, dropN, busyN, cableReturnSplit>>
     ELSE /\ latch' = [latch EXCEPT ![u] = TRUE]
          /\ UNCHANGED <<mode, underway, btn, airborne, updating, phase, reason, parkT, relSeen,
                         relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT,
                         settleT, peerVars, linkVars, reqN, dropN, busyN, cableInRun, peerOffFrom,
                         cableReturnSplit>>

CablePullUnit(u) ==
  /\ ~SharedCable /\ envN < MaxEnv /\ cable[u]
  /\ envN' = envN + 1
  /\ cable' = [cable EXCEPT ![u] = FALSE]
  /\ UNCHANGED <<mode, underway, btn, latch, airborne, updating, phase, reason, parkT, relSeen,
                 relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT, settleT,
                 peerVars, linkVars, reqN, dropN, busyN, pilotOff, cableInRun, peerOffFrom,
                 cableReturnSplit>>

CablePlugShared ==
  /\ SharedCable /\ envN < MaxEnv /\ ~cable["Go"] /\ ~cable["Bravo"]
  /\ envN' = envN + 1
  /\ cable' = [u \in Units |-> TRUE]
  /\ LET target(u) ==
           IF mode[u] # "off" THEN mode[u]
           ELSE IF btn[u] \/ Sw(u) = "Cable" THEN "run"
           ELSE IF Charges(u) THEN "charge"
           ELSE "off"
         woke(u) == mode[u] = "off" /\ target(u) # "off"
     IN
     /\ mode' = [u \in Units |-> target(u)]
     /\ underway' = [u \in Units |-> IF woke(u) THEN (IF target(u) = "run" THEN "Running" ELSE "Charging") ELSE underway[u]]
     /\ latch' = [u \in Units |-> IF mode[u] # "off" THEN TRUE ELSE FALSE]
     /\ airborne' = [u \in Units |-> IF woke(u) THEN FALSE ELSE airborne[u]]
     /\ updating' = [u \in Units |-> IF woke(u) THEN FALSE ELSE updating[u]]
     /\ phase' = [u \in Units |-> IF woke(u) THEN "Running" ELSE phase[u]]
     /\ reason' = [u \in Units |-> IF woke(u) THEN "None" ELSE reason[u]]
     /\ parkT' = [u \in Units |-> IF woke(u) THEN "none" ELSE parkT[u]]
     /\ relSeen' = [u \in Units |-> IF woke(u) THEN FALSE ELSE relSeen[u]]
     /\ relT' = [u \in Units |-> IF woke(u) THEN "none" ELSE relT[u]]
     /\ released' = [u \in Units |-> IF woke(u) THEN FALSE ELSE released[u]]
     /\ parkedOffCable' = [u \in Units |-> IF woke(u) THEN FALSE ELSE parkedOffCable[u]]
     /\ seen' = [u \in Units |-> IF woke(u) THEN TRUE ELSE seen[u]]
     /\ goneT' = [u \in Units |-> IF woke(u) THEN "none" ELSE goneT[u]]
     /\ pressed' = [u \in Units |-> IF woke(u) THEN FALSE ELSE pressed[u]]
     /\ cRelSeen' = [u \in Units |-> IF woke(u) THEN FALSE ELSE cRelSeen[u]]
     /\ cRelT' = [u \in Units |-> IF woke(u) THEN "none" ELSE cRelT[u]]
     /\ settleT' = [u \in Units |-> IF woke(u) THEN "none" ELSE settleT[u]]
     /\ offOwed' = [u \in Units |-> IF woke(u) THEN FALSE ELSE offOwed[u]]
     /\ offKind' = [u \in Units |-> IF woke(u) THEN "none" ELSE offKind[u]]
     /\ offSent' = [u \in Units |-> IF woke(u) THEN FALSE ELSE offSent[u]]
     /\ cableInRun' = [u \in Units |-> IF woke(u) THEN (target(u) = "run") ELSE cableInRun[u]]
     /\ peerOffFrom' = [u \in Units |-> IF woke(u) THEN "None" ELSE peerOffFrom[u]]
     /\ pilotOff' = [u \in Units |->
          IF (Sw(u) = "Cable" /\ mode[u] \in {"off", "walk"}) \/ (mode[u] = "off" /\ btn[u])
          THEN FALSE ELSE pilotOff[u]]
  /\ UNCHANGED <<btn, linkVars, reqN, dropN, busyN, cableReturnSplit>>

CablePullShared ==
  /\ SharedCable /\ envN < MaxEnv /\ cable["Go"] /\ cable["Bravo"]
  /\ envN' = envN + 1
  /\ cable' = [u \in Units |-> FALSE]
  /\ UNCHANGED <<mode, underway, btn, latch, airborne, updating, phase, reason, parkT, relSeen,
                 relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT, settleT,
                 peerVars, linkVars, reqN, dropN, busyN, pilotOff, cableInRun, peerOffFrom,
                 cableReturnSplit>>

PilotLongPress(u) ==
  /\ envN < MaxEnv /\ mode[u] = "run" /\ phase[u] = "Running" /\ ~btn[u]
  /\ envN' = envN + 1
  /\ btn' = [btn EXCEPT ![u] = TRUE]
  /\ phase' = [phase EXCEPT ![u] = "Parking"]
  /\ reason' = [reason EXCEPT ![u] = "LongPress"]
  /\ parkT' = [parkT EXCEPT ![u] = "fresh"]
  /\ relSeen' = [relSeen EXCEPT ![u] = FALSE]
  /\ relT' = [relT EXCEPT ![u] = "none"]
  /\ released' = [released EXCEPT ![u] = FALSE]
  /\ parkedOffCable' = [parkedOffCable EXCEPT ![u] = @ \/ ~cable[u]]
  /\ underway' = [underway EXCEPT ![u] = "SwitchingOff"]
  /\ LET send == ~GuardFlightAndUpdate \/ ~airborne[u] IN
     /\ offOwed' = [offOwed EXCEPT ![u] = send]
     /\ offKind' = [offKind EXCEPT ![u] = IF send THEN "pilot" ELSE "none"]
  /\ offSent' = [offSent EXCEPT ![u] = FALSE]
  /\ pilotOff' = [pilotOff EXCEPT ![u] = TRUE]
  /\ UNCHANGED <<mode, cable, latch, airborne, updating, seen, goneT, pressed, cRelSeen, cRelT,
                 settleT, linkVars, reqN, dropN, busyN, cableInRun, peerOffFrom, cableReturnSplit>>

PilotWakePress(u) ==
  /\ envN < MaxEnv /\ ~btn[u]
  /\ \/ (mode[u] = "off" /\ ButtonWakes(u))
     \/ mode[u] = "charge"
  /\ envN' = envN + 1
  /\ btn' = [btn EXCEPT ![u] = TRUE]
  /\ IF mode[u] = "off"
     THEN /\ BootUnit(u, "run", cable[u])
          /\ pilotOff' = [pilotOff EXCEPT ![u] = FALSE]
          /\ UNCHANGED <<cable, linkVars, reqN, dropN, busyN, cableReturnSplit>>
     ELSE UNCHANGED <<mode, underway, cable, latch, airborne, updating, phase, reason, parkT,
                      relSeen, relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen,
                      cRelT, settleT, peerVars, linkVars, reqN, dropN, busyN, pilotOff,
                      cableInRun, peerOffFrom, cableReturnSplit>>

Release(u) ==
  /\ btn[u]
  /\ btn' = [btn EXCEPT ![u] = FALSE]
  /\ UNCHANGED <<mode, underway, cable, latch, airborne, updating, phase, reason, parkT, relSeen,
                 relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT, settleT,
                 peerVars, linkVars, envN, reqN, dropN, busyN, pilotOff, cableInRun, peerOffFrom,
                 cableReturnSplit>>

LocalRequest(u, r) ==
  /\ reqN < MaxReq /\ mode[u] = "run" /\ phase[u] = "Running"
  /\ (r = "LowBattery" => ~cable[u])
  /\ (r = "LinkRequest" => ~airborne[u])
  /\ reqN' = reqN + 1
  /\ phase' = [phase EXCEPT ![u] = "Parking"]
  /\ reason' = [reason EXCEPT ![u] = r]
  /\ parkT' = [parkT EXCEPT ![u] = "fresh"]
  /\ relSeen' = [relSeen EXCEPT ![u] = FALSE]
  /\ relT' = [relT EXCEPT ![u] = "none"]
  /\ released' = [released EXCEPT ![u] = FALSE]
  /\ parkedOffCable' = [parkedOffCable EXCEPT ![u] = @ \/ ~cable[u]]
  /\ underway' = [underway EXCEPT ![u] = IF EndsSwitchedOff(r) THEN "SwitchingOff" ELSE @]
  /\ offOwed' = [offOwed EXCEPT ![u] = Propagates(r)]
  /\ offKind' = [offKind EXCEPT ![u] = IF Propagates(r) THEN "pilot" ELSE "none"]
  /\ offSent' = [offSent EXCEPT ![u] = FALSE]
  /\ pilotOff' = [pilotOff EXCEPT ![u] = IF r \in PilotReasons THEN TRUE ELSE @]
  /\ UNCHANGED <<mode, cable, btn, latch, airborne, updating, seen, goneT, pressed, cRelSeen,
                 cRelT, settleT, linkVars, envN, dropN, busyN, cableInRun, peerOffFrom,
                 cableReturnSplit>>

PendingDelivery ==
  link = "Up" /\ (busy \/ (\E u \in Units : mode[u] = "run" /\ offOwed[u]) \/ toB # <<>> \/ toG # <<>>)

Elapse ==
  /\ ~PendingDelivery
  /\ \E u \in Units : "fresh" \in {parkT[u], relT[u], goneT[u], cRelT[u], settleT[u]}
  /\ parkT' = [u \in Units |-> Age(parkT[u])]
  /\ relT' = [u \in Units |-> Age(relT[u])]
  /\ goneT' = [u \in Units |-> Age(goneT[u])]
  /\ cRelT' = [u \in Units |-> Age(cRelT[u])]
  /\ settleT' = [u \in Units |-> Age(settleT[u])]
  /\ UNCHANGED <<mode, underway, cable, btn, latch, airborne, updating, phase, reason, relSeen,
                 released, parkedOffCable, seen, pressed, cRelSeen, peerVars, linkVars,
                 envN, reqN, dropN, busyN, pilotOff, cableInRun, peerOffFrom,
                 cableReturnSplit>>

\* ------------------------------------------------------------------ Peer messaging
SendPeerOff(u) ==
  /\ mode[u] = "run" /\ phase[u] # "Running" /\ offOwed[u]
  /\ IF link = "Up" /\ ~busy
     THEN /\ IF u = "Go"
             THEN /\ toB' = IF Len(toB) < 1 THEN Append(toB, [kind |-> offKind[u], src |-> reason[u]]) ELSE toB
                  /\ UNCHANGED toG
             ELSE /\ toG' = IF Len(toG) < 1 THEN Append(toG, [kind |-> offKind[u], src |-> reason[u]]) ELSE toG
                  /\ UNCHANGED toB
          /\ offOwed' = [offOwed EXCEPT ![u] = FALSE]
          /\ offSent' = [offSent EXCEPT ![u] = TRUE]
     ELSE /\ IF ~RetryDuringPark
             THEN offOwed' = [offOwed EXCEPT ![u] = FALSE]
             ELSE UNCHANGED offOwed
          /\ UNCHANGED <<toB, toG, offSent>>
  /\ UNCHANGED <<powerVars, offKind, link, busy, envN, reqN, dropN, busyN,
                 pilotOff, cableInRun, peerOffFrom, cableReturnSplit>>

ReceivePeerOff(u) ==
  LET q == IF u = "Bravo" THEN toB ELSE toG IN
  /\ mode[u] = "run" /\ q # <<>>
  /\ LET f == Head(q)
         refusedCable == RefuseCableGoneOnCable /\ f.kind = "cable" /\ Sw(u) = "Cable" /\ cable[u]
         refusedFlight == GuardFlightAndUpdate /\ (airborne[u] \/ updating[u])
         accept == link = "Up" /\ phase[u] = "Running" /\ ~refusedCable /\ ~refusedFlight
     IN
     /\ IF u = "Bravo" THEN toB' = Tail(toB) /\ UNCHANGED toG
                       ELSE toG' = Tail(toG) /\ UNCHANGED toB
     /\ IF accept
        THEN /\ phase' = [phase EXCEPT ![u] = "Parking"]
             /\ reason' = [reason EXCEPT ![u] = "PeerPowerOff"]
             /\ parkT' = [parkT EXCEPT ![u] = "fresh"]
             /\ relSeen' = [relSeen EXCEPT ![u] = FALSE]
             /\ relT' = [relT EXCEPT ![u] = "none"]
             /\ released' = [released EXCEPT ![u] = FALSE]
             /\ parkedOffCable' = [parkedOffCable EXCEPT ![u] = @ \/ ~cable[u]]
             /\ underway' = [underway EXCEPT ![u] = "SwitchingOff"]
             /\ offOwed' = [offOwed EXCEPT ![u] = FALSE]
             /\ offKind' = [offKind EXCEPT ![u] = "none"]
             /\ offSent' = [offSent EXCEPT ![u] = FALSE]
             /\ pilotOff' = [pilotOff EXCEPT ![u] = IF f.kind = "pilot" THEN TRUE ELSE @]
             /\ peerOffFrom' = [peerOffFrom EXCEPT ![u] = f.src]
        ELSE UNCHANGED <<underway, phase, reason, parkT, relSeen, relT, released,
                         parkedOffCable, offOwed, offKind, offSent, pilotOff, peerOffFrom>>
  /\ UNCHANGED <<mode, cable, btn, latch, airborne, updating, seen, goneT, pressed, cRelSeen,
                 cRelT, settleT, link, busy, envN, reqN, dropN, busyN, cableInRun,
                 cableReturnSplit>>

\* ------------------------------------------------------------------ RunPass
RunPass(u) ==
  /\ mode[u] = "run"
  /\ LET
       seen1 == IF phase[u] = "Running" /\ cable[u] THEN TRUE ELSE seen[u]
       watching == phase[u] = "Running" /\ Sw(u) = "Cable"
       keptOn == airborne[u] \/ updating[u]
       goneReset == cable[u] \/ ~seen1 \/ keptOn
       goneFire == watching /\ ~goneReset /\ goneT[u] = "old"
       goneT1 == IF ~watching THEN goneT[u]
                 ELSE IF goneReset THEN "none"
                 ELSE IF goneT[u] = "none" THEN "fresh" ELSE goneT[u]
       phase1 == IF goneFire THEN "Parking" ELSE phase[u]
       reason1 == IF goneFire THEN "CableGone" ELSE reason[u]
       parkT1 == IF goneFire THEN "fresh" ELSE parkT[u]
       rel == Settle(relSeen[u], relT[u], btn[u])
       phase2 == CASE phase1 = "Parking" /\ parkT1 = "old" -> "AwaitRelease"
                   [] phase1 = "AwaitRelease" /\ rel[3] -> "Off"
                   [] OTHER -> phase1
       parkT2 == IF phase2 = "AwaitRelease" /\ phase1 = "Parking" THEN "none" ELSE parkT1
       relSeen2 == IF goneFire THEN FALSE
                   ELSE IF phase1 \in {"AwaitRelease", "Off"} THEN rel[1] ELSE relSeen[u]
       relT2 == IF goneFire THEN "none"
                ELSE IF phase1 \in {"AwaitRelease", "Off"} THEN rel[2] ELSE relT[u]
       released2 == IF phase1 \in {"AwaitRelease", "Off"} THEN rel[3] ELSE released[u]
       poc2 == parkedOffCable[u] \/ (phase2 # "Running" /\ ~cable[u])
       uw2 == IF goneFire THEN "SwitchingOff" ELSE underway[u]
       ready == phase2 = "Off" /\ released2
       installing == reason1 = "Install"
       cableReturned == Sw(u) = "Cable" /\ cable[u] /\ (poc2 \/ reason1 = "CableGone")
       chargesOnCable == Charges(u) /\ cable[u]
       owed2 == IF goneFire /\ Propagates("CableGone") THEN TRUE ELSE offOwed[u]
       kind2 == IF goneFire /\ Propagates("CableGone") THEN "cable" ELSE offKind[u]
       split == ready /\ ~installing /\ cableReturned /\ reason1 = "CableGone" /\ offSent[u] /\
                (mode[Other(u)] \in {"off", "walk", "charge"} \/ reason[Other(u)] = "PeerPowerOff") /\
                ~(Sw(Other(u)) = "Cable" /\ cable[Other(u)])
     IN
     IF ready /\ installing
     THEN /\ BootUnit(u, "run", cable[u])
          /\ DropLink
          /\ UNCHANGED <<cable, btn, envN, reqN, dropN, busyN, pilotOff, cableReturnSplit>>
     ELSE IF ready
     THEN /\ cableReturnSplit' = (cableReturnSplit \/ split)
          /\ IF cableReturned
             THEN /\ BootUnit(u, "run", cable[u])
                  /\ pilotOff' = [pilotOff EXCEPT ![u] = FALSE]
                  /\ DropLink
                  /\ UNCHANGED <<cable, btn, envN, reqN, dropN, busyN>>
             ELSE IF chargesOnCable
             THEN /\ BootUnit(u, "charge", cable[u])
                  /\ DropLink
                  /\ UNCHANGED <<cable, btn, envN, reqN, dropN, busyN, pilotOff>>
             ELSE /\ mode' = [mode EXCEPT ![u] = "walk"]
                  /\ latch' = [latch EXCEPT ![u] = FALSE]
                  /\ underway' = [underway EXCEPT ![u] = uw2]
                  /\ UNCHANGED <<cable, btn, airborne, updating, phase, reason, parkT, relSeen,
                                 relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen,
                                 cRelT, settleT, peerVars, linkVars, envN, reqN, dropN, busyN,
                                 pilotOff, cableInRun, peerOffFrom>>
     ELSE /\ mode' = mode
          /\ underway' = [underway EXCEPT ![u] = uw2]
          /\ phase' = [phase EXCEPT ![u] = phase2]
          /\ reason' = [reason EXCEPT ![u] = reason1]
          /\ parkT' = [parkT EXCEPT ![u] = parkT2]
          /\ relSeen' = [relSeen EXCEPT ![u] = relSeen2]
          /\ relT' = [relT EXCEPT ![u] = relT2]
          /\ released' = [released EXCEPT ![u] = released2]
          /\ parkedOffCable' = [parkedOffCable EXCEPT ![u] = poc2]
          /\ seen' = [seen EXCEPT ![u] = seen1]
          /\ goneT' = [goneT EXCEPT ![u] = goneT1]
          /\ offOwed' = [offOwed EXCEPT ![u] = owed2]
          /\ offKind' = [offKind EXCEPT ![u] = kind2]
          /\ cableInRun' = [cableInRun EXCEPT ![u] = @ \/ cable[u]]
          /\ UNCHANGED <<cable, btn, latch, airborne, updating, pressed, cRelSeen, cRelT, settleT,
                         offSent, linkVars, envN, reqN, dropN, busyN, pilotOff, peerOffFrom,
                         cableReturnSplit>>

\* ------------------------------------------------------------------ Bravo ChargePath
ChargePass(u) ==
  /\ mode[u] = "charge"
  /\ LET rose == latch[u]
         pressed1 == pressed[u] \/ btn[u]
         rel == Settle(cRelSeen[u], cRelT[u], btn[u])
         restartT == rose \/ settleT[u] = "none"
         settleT1 == IF restartT THEN "fresh" ELSE settleT[u]
     IN
     IF pressed1
     THEN IF rel[3]
          THEN /\ BootUnit(u, "run", cable[u])
               /\ pilotOff' = [pilotOff EXCEPT ![u] = FALSE]
               /\ UNCHANGED <<cable, btn, linkVars, envN, reqN, dropN, busyN, cableReturnSplit>>
          ELSE /\ pressed' = [pressed EXCEPT ![u] = TRUE]
               /\ cRelSeen' = [cRelSeen EXCEPT ![u] = rel[1]]
               /\ cRelT' = [cRelT EXCEPT ![u] = rel[2]]
               /\ latch' = [latch EXCEPT ![u] = FALSE]
               /\ UNCHANGED <<mode, underway, cable, btn, airborne, updating, phase, reason,
                              parkT, relSeen, relT, released, parkedOffCable, seen, goneT,
                              settleT, peerVars, linkVars, envN, reqN, dropN, busyN, pilotOff,
                              cableInRun, peerOffFrom, cableReturnSplit>>
     ELSE IF ~cable[u]
     THEN /\ mode' = [mode EXCEPT ![u] = "walk"]
          /\ latch' = [latch EXCEPT ![u] = FALSE]
          /\ UNCHANGED <<underway, cable, btn, airborne, updating, phase, reason, parkT, relSeen,
                         relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT,
                         settleT, peerVars, linkVars, envN, reqN, dropN, busyN, pilotOff,
                         cableInRun, peerOffFrom, cableReturnSplit>>
     ELSE /\ latch' = [latch EXCEPT ![u] = FALSE]
          /\ settleT' = [settleT EXCEPT ![u] = settleT1]
          /\ mode' = IF ~restartT /\ settleT1 = "old" THEN [mode EXCEPT ![u] = "walk"] ELSE mode
          /\ UNCHANGED <<underway, cable, btn, airborne, updating, phase, reason, parkT, relSeen,
                         relT, released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT,
                         peerVars, linkVars, envN, reqN, dropN, busyN, pilotOff, cableInRun,
                         peerOffFrom, cableReturnSplit>>

\* ------------------------------------------------------------------ WalkEnd
WalkEnd(u) ==
  /\ mode[u] = "walk"
  /\ LET restarting == latch[u] /\ cable[u] /\ (Sw(u) = "Cable" \/ Charges(u)) IN
     /\ IF restarting
        THEN /\ IF Sw(u) = "Cable"
                THEN /\ BootUnit(u, "run", TRUE)
                     /\ pilotOff' = [pilotOff EXCEPT ![u] = FALSE]
                ELSE /\ BootUnit(u, "charge", TRUE)
                     /\ pilotOff' = [pilotOff EXCEPT ![u] = IF btn[u] THEN FALSE ELSE @]
             /\ DropLink
        ELSE /\ mode' = [mode EXCEPT ![u] = "off"]
             /\ latch' = [latch EXCEPT ![u] = FALSE]
             /\ DropLink
             /\ UNCHANGED <<underway, airborne, updating, phase, reason, parkT, relSeen, relT,
                            released, parkedOffCable, seen, goneT, pressed, cRelSeen, cRelT,
                            settleT, peerVars, pilotOff, cableInRun, peerOffFrom>>
  /\ UNCHANGED <<cable, btn, envN, reqN, dropN, busyN, cableReturnSplit>>

\* ------------------------------------------------------------------ Next & Spec
Next ==
  \/ LinkConnect \/ LinkDrop \/ LinkBusy \/ LinkUnbusy
  \/ CablePlugShared \/ CablePullShared
  \/ \E u \in Units :
       \/ ToggleAirborne(u) \/ ToggleUpdating(u)
       \/ CablePlugUnit(u) \/ CablePullUnit(u)
       \/ PilotLongPress(u) \/ PilotWakePress(u) \/ Release(u)
       \/ LocalRequest(u, "LinkRequest") \/ LocalRequest(u, "LowBattery") \/ LocalRequest(u, "Install")
       \/ SendPeerOff(u) \/ ReceivePeerOff(u)
       \/ RunPass(u) \/ ChargePass(u) \/ WalkEnd(u)
  \/ Elapse

Spec == Init /\ [][Next]_vars
        /\ WF_vars(Elapse) /\ WF_vars(LinkUnbusy)
        /\ \A u \in Units :
             /\ WF_vars(Release(u))
             /\ WF_vars(SendPeerOff(u))
             /\ WF_vars(ReceivePeerOff(u))
             /\ WF_vars(RunPass(u))
             /\ WF_vars(ChargePass(u))
             /\ WF_vars(WalkEnd(u))

\* ------------------------------------------------------------------ Properties
TypeOK ==
  /\ \A u \in Units : mode[u] \in {"off", "run", "charge", "walk"}
  /\ link \in {"Down", "Up"}

NoWrongPeerOff ==
  \A u \in Units : peerOffFrom[u] \notin {"LowBattery", "Install", "LinkRequest", "PeerPowerOff"}

NoOffWhileAirborne ==
  \A u \in Units : (airborne[u] /\ mode[u] = "run") => reason[u] # "PeerPowerOff"

NoOffWhileUpdating ==
  \A u \in Units : (updating[u] /\ mode[u] = "run") => reason[u] # "PeerPowerOff"

CableKeepsOn ==
  \A u \in Units : (Sw(u) = "Cable" /\ cable[u] /\ mode[u] = "off") => pilotOff[u]

PilotOffHolds ==
  \A u \in Units : (mode[u] = "run" /\ phase[u] = "Running") => ~pilotOff[u]

NoCableReturnSplit == ~cableReturnSplit

PairedOffReachesPeer ==
  \A u \in Units :
    (mode[u] = "run" /\ reason[u] \in ButtonOffReasons /\ phase[u] = "Parking"
     /\ ~airborne[u] /\ ~airborne[Other(u)] /\ ~updating[Other(u)]
     /\ link = "Up" /\ mode[Other(u)] = "run" /\ phase[Other(u)] = "Running")
    ~> (dropN > 0 \/ airborne[Other(u)] \/ updating[Other(u)]
        \/ mode[Other(u)] # "run" \/ phase[Other(u)] # "Running")

ParkingEnds ==
  \A u \in Units : (mode[u] = "run" /\ phase[u] # "Running") ~> (mode[u] # "run" \/ phase[u] = "Running")

=============================================================================
