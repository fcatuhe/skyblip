------------------------------ MODULE GoGlass -------------------------------
(* Every page on skyBlip Go combines Go's GNSS stage, Go's transmit gate
   (NO TX), Go's radar ring banner, and Bravo's state. This model checks all
   physically reachable combinations across all 10 pages so that:
   - a GNSS-absence fault never appears twice on the same screen (for example
     NO TX FIX alongside NO FIX / BRAVO GPS, or NO TX GNSS alongside GPS OFF),
   - a held NO TX fault is never hidden on a page that does not already show
     Go's GNSS status (Six-Pack, G-Meter, Bravo Log),
   - Go and Bravo share one GNSS vocabulary across Nearby and NO TX badges,
   - Bravo never appears in two places at once on the same page,
   - top-left NO TX, top-center N, and top-right Bravo badges never collide. *)
EXTENDS Naturals

CONSTANTS Rules

None == "none"

Pages == {"radar", "nearby", "sixpack", "gmeter", "status", "satellites",
          "radiolog", "selftest", "bravolog", "bravo"}
OperationalPages == Pages \ {"bravo"}
NativeGoGnssPages == {"radar", "nearby", "status", "satellites", "radiolog", "selftest"}
NoNativeGoGnssPages == {"sixpack", "gmeter", "bravolog"}
BravoCornerPages == {"radar", "sixpack", "gmeter", "status", "satellites", "radiolog", "selftest"}

GoStages == {"silent", "blind", "solving", "fixed"}
GoNoTxs == {"none", "address", "radio", "gnss", "fix", "utc", "pps", "held"}
GoOverlays == {"none", "ground", "taxi", "lowCell", "offIn"}
BravoStates == {"unpaired", "waiting", "linkDown", "narrow", "unsupported",
                "rxDown", "gpsOff", "waitingGpsOff", "noUtc", "waitingUtc",
                "findsFix", "untimed", "live", "cellLow"}

VARIABLES page, goStage, goNoTx, goOverlay, bravoState, bravoFix

vars == <<page, goStage, goNoTx, goOverlay, bravoState, bravoFix>>

Reachable(gs, nt, ov, bs, bf) ==
    /\ CASE gs = "silent" -> nt \in {"none", "address", "radio", "gnss"}
         [] gs \in {"blind", "solving"} -> nt \in {"none", "address", "radio", "gnss", "fix"}
         [] gs = "fixed" -> nt \in {"none", "address", "radio", "gnss", "utc", "pps", "held"}
    /\ (ov \in {"ground", "taxi"} => gs = "fixed")
    /\ (gs = "fixed" => bs \notin {"findsFix", "untimed"})
    /\ (bf => gs # "fixed" /\ bs \in {"live", "cellLow", "untimed"})

StageWord(s) ==
    CASE s = "silent" -> "GPS OFF"
      [] s = "blind" -> "NO SIGNAL"
      [] s = "solving" -> "NO FIX"
      [] OTHER -> None

BravoWord(b) ==
    CASE b = "unsupported" -> "UPDATE"
      [] b \in {"waiting", "linkDown", "narrow"} -> "NO LINK"
      [] b = "rxDown" -> "RX DOWN"
      [] b \in {"gpsOff", "waitingGpsOff"} -> StageWord("silent")
      [] b \in {"noUtc", "waitingUtc"} -> StageWord("blind")
      [] b = "findsFix" -> StageWord("solving")
      [] OTHER -> None

BravoRelaying(b) == b \in {"live", "cellLow"}
OwnFix == goStage = "fixed"
GnssAbsenceNoTx == ~OwnFix /\ goNoTx \in {"gnss", "fix", "utc"}

RingState ==
    IF OwnFix THEN
        CASE goOverlay = "ground" -> "GROUND"
          [] goOverlay = "taxi" -> "TAXI"
          [] OTHER -> None
    ELSE "NO FIX"

RingLostNote ==
    IF bravoFix THEN "BRAVO GPS"
    ELSE IF StageWord(goStage) \in {None, "NO FIX"} THEN None
    ELSE StageWord(goStage)

RingBanner ==
    CASE goOverlay = "offIn" -> "OFF IN"
      [] goOverlay = "lowCell" -> "BAT"
      [] OTHER -> RingState

RingNote ==
    CASE goOverlay = "offIn" -> "MIN"
      [] goOverlay = "lowCell" -> RingState
      [] OwnFix -> None
      [] OTHER -> RingLostNote

NoTxShown ==
    IF page = "bravo" \/ goNoTx = None THEN None
    ELSE IF "noDuplicateGnssOnNative" \in Rules THEN
        IF page \in NativeGoGnssPages /\ GnssAbsenceNoTx THEN None ELSE goNoTx
    ELSE
        IF goNoTx = "fix" THEN
            IF page \in NoNativeGoGnssPages THEN "fix"
            ELSE IF page = "radar" /\ (bravoFix \/ goOverlay \in {"offIn", "lowCell"}) THEN "fix"
            ELSE None
        ELSE goNoTx

NoTxReasonWord(nt, gs) ==
    IF "stageWordOnNoTx" \in Rules THEN
        CASE nt = "gnss" /\ gs = "silent" -> "GPS OFF"
          [] nt = "fix" /\ gs = "blind" -> "SIGNAL"
          [] nt = "fix" -> "FIX"
          [] nt = "gnss" -> "GNSS"
          [] nt = "address" -> "ADDRESS"
          [] nt = "radio" -> "RADIO"
          [] nt = "utc" -> "UTC"
          [] nt = "pps" -> "PPS"
          [] nt = "held" -> "HELD"
          [] OTHER -> None
    ELSE
        CASE nt = "fix" -> "FIX"
          [] nt = "gnss" -> "GNSS"
          [] nt = "address" -> "ADDRESS"
          [] nt = "radio" -> "RADIO"
          [] nt = "utc" -> "UTC"
          [] nt = "pps" -> "PPS"
          [] nt = "held" -> "HELD"
          [] OTHER -> None

NoTxWord == NoTxReasonWord(NoTxShown, goStage)

NearbyGoWord ==
    IF NoTxShown # None THEN NoTxWord
    ELSE IF ~OwnFix THEN StageWord(goStage)
    ELSE None

BravoFooterOnRadar == page = "radar" /\ BravoRelaying(bravoState)

BravoCornerWord ==
    IF page \notin BravoCornerPages \/ bravoState = "unpaired" THEN None
    ELSE IF page = "radar" /\ BravoRelaying(bravoState) THEN None
    ELSE IF BravoWord(bravoState) # None THEN BravoWord(bravoState)
    ELSE IF bravoState = "cellLow" THEN "BAT"
    ELSE None

RadarShowsNorth ==
    page = "radar" /\ (OwnFix \/ bravoFix) /\ goOverlay \notin {"taxi"}

(* Horizontal pixel bounds on the 200 px glass for top-row badges *)
TextWidth(w) ==
    CASE w = "NO SIGNAL" -> 53
      [] w \in {"GPS OFF", "NO LINK", "RX DOWN", "ADDRESS"} -> 41
      [] w \in {"NO FIX", "UPDATE", "SIGNAL"} -> 35
      [] w = "RADIO" -> 29
      [] w \in {"GNSS", "HELD"} -> 23
      [] w \in {"FIX", "UTC", "PPS", "BAT"} -> 17
      [] OTHER -> 0

NoTxRightPx ==
    IF NoTxShown = None THEN 0
    ELSE IF page = "radar" THEN 58
    ELSE IF page \in {"sixpack", "satellites", "radiolog", "bravolog"} THEN
        2 + 4 + 36 + TextWidth(NoTxWord)
    ELSE
        2 + 4 + (IF TextWidth(NoTxWord) > 29 THEN TextWidth(NoTxWord) ELSE 29)

BravoLeftPx ==
    IF BravoCornerWord = None THEN 200
    ELSE 198 - (16 + TextWidth(BravoCornerWord))

Init ==
    /\ page \in Pages
    /\ goStage \in GoStages
    /\ goNoTx \in GoNoTxs
    /\ goOverlay \in GoOverlays
    /\ bravoState \in BravoStates
    /\ bravoFix \in BOOLEAN
    /\ Reachable(goStage, goNoTx, goOverlay, bravoState, bravoFix)

Step == UNCHANGED vars

Spec == Init /\ [][Step]_vars

-----------------------------------------------------------------------------

(* 1. On Radar, NO FIX in the ring never repeats its own banner as its note. *)
NoDuplicateRingLine ==
    page = "radar" => (RingBanner = None \/ RingBanner # RingNote)

(* 2. On any page that natively shows Go's GNSS stage (Radar, Nearby, Status,
      Satellites, RadioLog, SelfTest), a GNSS-absence NO TX fault never
      duplicates or overrides the native GNSS stage display. *)
NoDuplicateGnssOnGlass ==
    (page \in NativeGoGnssPages /\ GnssAbsenceNoTx) => NoTxShown = None

(* 3. Every held NO TX fault is always surfaced: either as the NO TX badge,
      or by the page's own GNSS display when the fault is GNSS absence. *)
NoTxNeverSilent ==
    (page \in OperationalPages /\ goNoTx # None) =>
        (NoTxShown # None \/ (page \in NativeGoGnssPages /\ GnssAbsenceNoTx))

(* 4. On pages without a native GNSS stage (Six-Pack, G-Meter, Bravo Log),
      NO TX uses Go's GNSS words: GPS OFF when silent, SIGNAL when blind,
      FIX when solving. *)
NoTxUsesGnssWords ==
    /\ (NoTxShown = "gnss" /\ goStage = "silent" => NoTxWord = "GPS OFF")
    /\ (NoTxShown = "fix" /\ goStage = "blind" => NoTxWord = "SIGNAL")
    /\ (NoTxShown = "fix" /\ goStage = "solving" => NoTxWord = "FIX")

(* 5. On Nearby, when Go and Bravo share the same GNSS fault (silent, blind,
      or solving) and Go has no independent radio/address fault, both rows
      print the exact same word. *)
NearbyGoBravoAligned ==
    (page = "nearby" /\ goNoTx \notin {"address", "radio"}) =>
        /\ (goStage = "silent" /\ bravoState \in {"gpsOff", "waitingGpsOff"}
            => NearbyGoWord = BravoWord(bravoState))
        /\ (goStage = "blind" /\ bravoState \in {"noUtc", "waitingUtc"}
            => NearbyGoWord = BravoWord(bravoState))
        /\ (goStage = "solving" /\ bravoState = "findsFix"
            => NearbyGoWord = BravoWord(bravoState))

(* 6. Bravo never occupies both the footer and the corner on Radar, and never
      shows a corner badge on pages with their own Bravo header/row. *)
OneBravoSlot ==
    /\ ~(BravoFooterOnRadar /\ BravoCornerWord # None)
    /\ (page \in {"nearby", "bravolog", "bravo"} => BravoCornerWord = None)

(* 7. Without own fix, the Radar ring never claims GROUND or TAXI. *)
RadarRingNeverMisleading ==
    (page = "radar" /\ ~OwnFix) => RingBanner \notin {"GROUND", "TAXI"}

(* 8. Top-left NO TX, top-center N on Radar, and top-right Bravo corner never
      collide horizontally on the 200 px glass. *)
NoCornerCollision ==
    /\ NoTxRightPx < BravoLeftPx
    /\ (RadarShowsNorth => NoTxRightPx < 91 /\ 108 < BravoLeftPx)

=============================================================================
