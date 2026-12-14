------------------------------ MODULE PeerCall ------------------------------
\* The alarm call a pinned Go lends its Bravo, and the dismissal Bravo's press
\* sends back. Go side: AlarmGrader call_ (announcement counter, per boot),
\* AlarmTracker dismiss through dismiss_announcement, the peer_claim it writes.
\* Bravo side: PeerService (gos_ slots, forget_gone, Pairing pin/offer, follow,
\* expire_call, send_health with dismissed_told_) and AlarmGrader's Follower
\* (heard_, dismissed_). Bravo's loop runs alarm before peer in each pass.
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS Gos, MaxAnn, MaxReboot, MaxConnect, Keyed

None == "none"
NoAnn == 99

VARIABLES
  \* Go g
  ep, ann, gdis, gpin, link, lid, nextLid,
  \* frames per Go connection
  toB, toG,
  \* Bravo
  pin, offer, slot, fol, fheard, fdis, fsrc, bphase,
  \* bounds and ghosts
  reboots, connects, heardCall, pressed, bad

goVars == <<ep, ann, gdis, gpin, link, lid, nextLid>>
bravoVars == <<pin, offer, slot, fol, fheard, fdis, fsrc, bphase>>
ghosts == <<reboots, connects, heardCall, pressed, bad>>
vars == <<goVars, toB, toG, bravoVars, ghosts>>

NoFol == [go |-> None, ann |-> NoAnn, ep |-> 0]

First == CHOOSE g \in Gos : TRUE

Init ==
  /\ ep = [g \in Gos |-> 1]
  /\ ann = [g \in Gos |-> 0]
  /\ gdis = [g \in Gos |-> FALSE]
  /\ gpin = [g \in Gos |-> g = First]
  /\ link = [g \in Gos |-> FALSE]
  /\ lid = [g \in Gos |-> 0]
  /\ nextLid = 1
  /\ toB = [g \in Gos |-> <<>>]
  /\ toG = [g \in Gos |-> <<>>]
  /\ pin = First /\ offer = None
  /\ slot = [g \in Gos |-> 0]
  /\ fol = NoFol
  /\ fheard = NoAnn /\ fdis = NoAnn /\ fsrc = <<None, 0>>
  /\ bphase = "alarm"
  /\ reboots = 0 /\ connects = 0
  /\ heardCall = <<None, 0, NoAnn>>
  /\ pressed = {}
  /\ bad = FALSE

\* ------------------------------------------------------------------ Go
\* AlarmGrader::grade: a new aircraft in the window is a new announcement
GoAnnounce(g) ==
  /\ ann[g] < MaxAnn
  /\ ann' = [ann EXCEPT ![g] = @ + 1]
  /\ gdis' = [gdis EXCEPT ![g] = FALSE]
  /\ UNCHANGED <<ep, gpin, link, lid, nextLid, toB, toG, bravoVars, ghosts>>

\* BravoService::claim, once a second or when the call changes
GoClaim(g) ==
  /\ link[g] /\ Len(toB[g]) < 1
  /\ toB' = [toB EXCEPT ![g] = Append(@, [ann |-> ann[g], ep |-> ep[g], paired |-> gpin[g], lid |-> lid[g]])]
  /\ UNCHANGED <<goVars, toG, bravoVars, ghosts>>

\* BravoService::take_health: pins on an offer, drops on a refusal,
\* and dismisses its call when Bravo names its number
GoHealth(g) ==
  /\ toG[g] /= <<>>
  /\ LET h == Head(toG[g]) IN
     /\ toG' = [toG EXCEPT ![g] = Tail(@)]
     /\ gpin' = [gpin EXCEPT ![g] = h.paired]
     /\ IF h.dis = ann[g] /\ h.dis /= NoAnn
        THEN /\ gdis' = [gdis EXCEPT ![g] = TRUE]
             /\ bad' = (bad \/ <<g, ep[g], ann[g]>> \notin pressed)
        ELSE UNCHANGED <<gdis, bad>>
  /\ UNCHANGED <<ep, ann, link, lid, nextLid, toB, bravoVars, reboots, connects, heardCall, pressed>>

GoConnect(g) ==
  /\ ~link[g] /\ connects < MaxConnect
  /\ link' = [link EXCEPT ![g] = TRUE]
  /\ lid' = [lid EXCEPT ![g] = nextLid]
  /\ nextLid' = nextLid + 1
  /\ connects' = connects + 1
  /\ UNCHANGED <<ep, ann, gdis, gpin, toB, toG, bravoVars, reboots, heardCall, pressed, bad>>

GoDrop(g) ==
  /\ link[g]
  /\ link' = [link EXCEPT ![g] = FALSE]
  /\ toB' = [toB EXCEPT ![g] = <<>>]
  /\ toG' = [toG EXCEPT ![g] = <<>>]
  /\ UNCHANGED <<ep, ann, gdis, gpin, lid, nextLid, bravoVars, ghosts>>

\* a reset: a new boot epoch, the counter from zero, the pin kept in flash
GoReboot(g) ==
  /\ reboots < MaxReboot
  /\ reboots' = reboots + 1
  /\ ep' = [ep EXCEPT ![g] = @ + 1]
  /\ ann' = [ann EXCEPT ![g] = 0]
  /\ gdis' = [gdis EXCEPT ![g] = FALSE]
  /\ link' = [link EXCEPT ![g] = FALSE]
  /\ toB' = [toB EXCEPT ![g] = <<>>]
  /\ toG' = [toG EXCEPT ![g] = <<>>]
  /\ UNCHANGED <<gpin, lid, nextLid, bravoVars, connects, heardCall, pressed, bad>>

\* ------------------------------------------------------------------ Bravo
\* AlarmService::tick -> AlarmGrader::grade -> Follower::follow or lose
BravoAlarm ==
  /\ bphase = "alarm"
  /\ bphase' = "forget"
  /\ IF fol.go /= None
     THEN LET fresh == Keyed /\ fsrc /= <<fol.go, fol.ep>>
              dis == IF fresh THEN NoAnn ELSE fdis
          IN /\ fheard' = fol.ann
             /\ fdis' = dis
             /\ fsrc' = <<fol.go, fol.ep>>
             /\ heardCall' = <<fol.go, fol.ep, fol.ann>>
             /\ bad' = (bad \/ (dis = fol.ann /\ <<fol.go, fol.ep, fol.ann>> \notin pressed))
     ELSE /\ fheard' = NoAnn /\ fdis' = NoAnn /\ fsrc' = <<None, 0>>
          /\ heardCall' = <<None, 0, NoAnn>>
          /\ UNCHANGED bad
  /\ UNCHANGED <<goVars, toB, toG, pin, offer, slot, fol, reboots, connects, pressed>>

\* ButtonService: a press dismisses the call Bravo follows (Follower::dismiss)
BravoPress ==
  /\ bphase = "forget"
  /\ fheard /= NoAnn
  /\ fdis' = fheard
  /\ pressed' = pressed \cup {heardCall}
  /\ UNCHANGED <<goVars, toB, toG, pin, offer, slot, fol, fheard, fsrc, bphase, reboots, connects, heardCall, bad>>

\* PeerService::forget_gone
BravoForget ==
  /\ bphase = "forget"
  /\ bphase' = "take"
  /\ LET gone == {g \in Gos : slot[g] /= 0 /\ (~link[g] \/ lid[g] /= slot[g])}
     IN /\ slot' = [g \in Gos |-> IF g \in gone THEN 0 ELSE slot[g]]
        /\ fol' = IF fol.go \in gone THEN NoFol ELSE fol
  /\ UNCHANGED <<goVars, toB, toG, pin, offer, fheard, fdis, fsrc, reboots, connects, heardCall, pressed, bad>>

\* PeerService::take, one peer_rx frame: Pairing::hear, then follow
BravoTake(g) ==
  /\ bphase = "take"
  /\ toB[g] /= <<>>
  /\ LET c == Head(toB[g]) IN
     /\ toB' = [toB EXCEPT ![g] = Tail(@)]
     /\ slot' = [slot EXCEPT ![g] = c.lid]
     /\ CASE pin = g /\ c.paired ->
               /\ fol' = [go |-> g, ann |-> c.ann, ep |-> c.ep] /\ UNCHANGED <<pin, offer>>
          [] pin = g ->
               /\ pin' = None /\ UNCHANGED <<offer, fol>>
          [] offer = g /\ c.paired ->
               /\ pin' = g /\ offer' = None
               /\ fol' = [go |-> g, ann |-> c.ann, ep |-> c.ep]
          [] OTHER -> UNCHANGED <<pin, offer, fol>>
  /\ UNCHANGED <<goVars, toG, fheard, fdis, fsrc, bphase, ghosts>>

\* the pilot accepts a Go's request on Bravo (Pairing::answer)
BravoOffer(g) ==
  /\ bphase = "take"
  /\ slot[g] /= 0 /\ pin /= g /\ offer = None
  /\ offer' = g
  /\ UNCHANGED <<goVars, toB, toG, pin, slot, fol, fheard, fdis, fsrc, bphase, ghosts>>

\* the rest of PeerService::tick: expire_call, then send_health to every Go
BravoSend ==
  /\ bphase = "take"
  /\ \A g \in Gos : toB[g] = <<>>
  /\ bphase' = "alarm"
  /\ LET kept == IF fol.go /= None /\ fol.go /= pin THEN NoFol ELSE fol
         \* Keyed: PeerService::dismissal, the follower's dismissal for the boot it follows
         told(g) == IF ~Keyed THEN (IF pin = g THEN fdis ELSE NoAnn)
                    ELSE IF pin = g /\ kept.go = g /\ fsrc = <<g, kept.ep>> THEN fdis ELSE NoAnn
     IN /\ fol' = kept
        /\ toG' = [g \in Gos |->
               IF slot[g] /= 0 /\ link[g] /\ slot[g] = lid[g] /\ Len(toG[g]) < 1
               THEN Append(toG[g], [paired |-> (pin = g \/ offer = g), dis |-> told(g)])
               ELSE toG[g]]
  /\ UNCHANGED <<goVars, toB, pin, offer, slot, fheard, fdis, fsrc, ghosts>>

\* kCallMaxAgeMs: claims that stop for 3 s end the follow
BravoExpire ==
  /\ bphase = "take" /\ fol.go /= None
  /\ fol' = NoFol
  /\ UNCHANGED <<goVars, toB, toG, pin, offer, slot, fheard, fdis, fsrc, bphase, ghosts>>

Next ==
  \/ \E g \in Gos : GoAnnounce(g) \/ GoClaim(g) \/ GoHealth(g) \/ GoConnect(g) \/ GoDrop(g) \/ GoReboot(g)
  \/ BravoAlarm \/ BravoPress \/ BravoForget \/ BravoSend \/ BravoExpire
  \/ \E g \in Gos : BravoTake(g) \/ BravoOffer(g)

Spec == Init /\ [][Next]_vars

\* a dismissal silences only the call of the Go and the boot it was pressed on
DismissOnlyPressed == ~bad

=============================================================================
