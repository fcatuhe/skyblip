----------------------------- MODULE BravoGlass -----------------------------
EXTENDS Naturals

CONSTANTS Rules, MaxAge

None == "none"
Pages == {"sixpack", "status", "nearby", "bravo"}
CornerPages == {"sixpack", "status"}
Links == {"up", "down", "narrow", "unsupported"}
Refused == {"narrow", "unsupported"}
Clocks == {"blindSilent", "blind", "utcSilent", "utcSourceSilent", "utc"}
Healths == [listening : BOOLEAN, clock : Clocks, placed : BOOLEAN, cellLow : BOOLEAN]

UtcValid(r) == r.clock \in {"utcSilent", "utcSourceSilent", "utc"}

VARIABLES paired, ble, link, heard, age, h, utcHeard, rolled, goUtc, page, glass, fresh

vars == <<paired, ble, link, heard, age, h, utcHeard, rolled, goUtc, page, glass, fresh>>

CountedOn == utcHeard \/ rolled
Silent == h.clock \in {"blindSilent", "utcSilent", "utcSourceSilent"}
Dated == h.clock \in {"utcSourceSilent", "utc"}
State ==
    IF ~paired THEN "unpaired"
    ELSE IF ~heard THEN IF CountedOn THEN "linkDown" ELSE "waiting"
    ELSE IF ~h.listening THEN "receiverDown"
    ELSE IF Silent /\ ~(Dated /\ h.placed) THEN IF CountedOn THEN "gpsOff" ELSE "waitingGpsOff"
    ELSE IF ~Dated THEN IF CountedOn THEN "noUtc" ELSE "waitingUtc"
    ELSE IF ~h.placed THEN "findsFix"
    ELSE IF ~goUtc THEN "untimed"
    ELSE IF h.cellLow THEN "cellLow" ELSE "live"

Lost == State \in {"linkDown", "receiverDown", "noUtc", "gpsOff"}
Relaying == State \in {"live", "cellLow"}

Word ==
    CASE State = "unpaired" -> None
      [] "refusal" \in Rules /\ link \in Refused -> "UPDATE"
      [] State \in {"waiting", "linkDown"} -> "NO LINK"
      [] State = "receiverDown" -> "RX DOWN"
      [] State \in {"noUtc", "waitingUtc"} -> "MOVE OUT"
      [] State \in {"gpsOff", "waitingGpsOff"} -> "GPS OFF"
      [] State = "findsFix" -> "FINDS FIX"
      [] OTHER -> None

CellLine == IF paired /\ heard /\ h.cellLow THEN {"BAT"} ELSE {}
WordLine == IF Word = None THEN {} ELSE {Word}
Reasons == CellLine \cup WordLine
Urgent == IF Word # None THEN Word ELSE "BAT"

LinkWord ==
    CASE link = "up" -> "CONNECTED"
      [] link = "narrow" -> "LINK TOO SMALL"
      [] link = "unsupported" -> "UPDATE NECESSARY"
      [] OTHER -> "NOT CONNECTED"

Mark(lines) ==
    [lines |-> lines, rev |-> Lost /\ lines # {},
     framed |-> "frame" \in Rules /\ ~Lost /\ lines # {}]
Plain(lines) == [lines |-> lines, rev |-> FALSE, framed |-> FALSE]
Blank == Plain({})

BravoPageLine ==
    IF "heard" \notin Rules THEN LinkWord
    ELSE IF link \in Refused THEN LinkWord
    ELSE IF Reasons # {} THEN Urgent
    ELSE LinkWord

Draw(p) ==
    CASE ~paired -> Blank
      [] p = "status" -> Mark(IF Reasons = {} THEN {} ELSE {"BRAVO"} \cup Reasons)
      [] p = "sixpack" ->
             Mark(IF Reasons = {} THEN {}
                  ELSE IF "oneline" \in Rules THEN {"BRAVO", Urgent} ELSE {"BRAVO"})
      [] p = "nearby" -> Plain({"B"} \cup Reasons)
      [] p = "bravo" -> Plain({BravoPageLine})

Init ==
    /\ paired = TRUE /\ ble = FALSE /\ link = "down" /\ heard = FALSE /\ age = 0
    /\ h \in Healths /\ utcHeard = FALSE /\ rolled = FALSE /\ goUtc \in BOOLEAN
    /\ page \in Pages /\ glass = Blank /\ fresh = FALSE

-----------------------------------------------------------------------------

Health ==
    /\ paired /\ ble /\ link \in {"up", "down"}
    /\ \E r \in Healths :
           /\ h' = r /\ heard' = TRUE /\ age' = 0
           /\ utcHeard' = (utcHeard \/ UtcValid(r))
    /\ link' = "up"
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, ble, rolled, goUtc, page, glass>>

Second ==
    /\ age' = IF age > MaxAge THEN age ELSE age + 1
    /\ heard' = (heard /\ age + 1 <= MaxAge)
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, ble, link, h, utcHeard, rolled, goUtc, page, glass>>

Connect ==
    /\ paired /\ ~ble /\ link = "down"
    /\ \/ ble' = TRUE /\ link' = link
       \/ ble' = FALSE /\ link' = "narrow"
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, heard, age, h, utcHeard, rolled, goUtc, page, glass>>

Drop ==
    /\ ble
    /\ ble' = FALSE /\ link' = IF link = "up" THEN "down" ELSE link
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, heard, age, h, utcHeard, rolled, goUtc, page, glass>>

RefuseProtocol ==
    /\ paired /\ ble
    /\ ble' = FALSE /\ link' = "unsupported"
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, heard, age, h, utcHeard, rolled, goUtc, page, glass>>

Roll ==
    /\ paired /\ ~rolled
    /\ rolled' = TRUE
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, ble, link, heard, age, h, utcHeard, goUtc, page, glass>>

GoClock ==
    /\ goUtc' = ~goUtc
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, ble, link, heard, age, h, utcHeard, rolled, page, glass>>

Unpair ==
    /\ paired
    /\ paired' = FALSE /\ ble' = FALSE /\ link' = "down" /\ heard' = FALSE
    /\ utcHeard' = FALSE /\ rolled' = FALSE
    /\ fresh' = FALSE
    /\ UNCHANGED <<age, h, goUtc, page, glass>>

Pair ==
    /\ ~paired
    /\ paired' = TRUE
    /\ fresh' = FALSE
    /\ UNCHANGED <<ble, link, heard, age, h, utcHeard, rolled, goUtc, page, glass>>

Show ==
    /\ \E p \in Pages : page' = p
    /\ fresh' = FALSE
    /\ UNCHANGED <<paired, ble, link, heard, age, h, utcHeard, rolled, goUtc, glass>>

Render ==
    /\ glass' = Draw(page) /\ fresh' = TRUE
    /\ UNCHANGED <<paired, ble, link, heard, age, h, utcHeard, rolled, goUtc, page>>

Next == Health \/ Second \/ Connect \/ Drop \/ RefuseProtocol \/ Roll \/ GoClock
        \/ Unpair \/ Pair \/ Show \/ Render

Spec == Init /\ [][Next]_vars /\ WF_vars(Second) /\ WF_vars(Render)

-----------------------------------------------------------------------------

TypeOK ==
    /\ paired \in BOOLEAN /\ ble \in BOOLEAN /\ link \in Links /\ heard \in BOOLEAN
    /\ age \in 0..(MaxAge + 1) /\ h \in Healths /\ page \in Pages

Says(w) ==
    \/ w \in glass.lines
    \/ w = "UPDATE" /\ page = "bravo" /\ LinkWord \in glass.lines /\ link \in Refused

UrgentOnGlass == fresh /\ paired /\ Reasons # {} => Says(Urgent)

EveryReasonOnGlass == fresh /\ page \in {"status", "nearby"} => Reasons \subseteq glass.lines

LostReadsLost == fresh /\ page \in CornerPages => (glass.rev <=> Lost /\ Reasons # {})

NeverReadsAsALabel == fresh /\ page \in CornerPages /\ glass.lines # {} => glass.rev \/ glass.framed

ConnectedMeansHeard == fresh /\ "CONNECTED" \in glass.lines => heard

NoStaleCell == fresh /\ "BAT" \in glass.lines => heard /\ h.cellLow

RefusalNamed == fresh /\ paired /\ link \in Refused /\ page \in CornerPages => "UPDATE" \in glass.lines

SilenceIsMarked ==
    fresh /\ paired /\ ~Relaying /\ page \in CornerPages => glass.lines # {} \/ ~goUtc

DownIsShown ==
    (paired /\ ~ble /\ link = "down" /\ page = "status")
        ~> (~(paired /\ ~ble /\ link = "down" /\ page = "status")
            \/ (fresh /\ "NO LINK" \in glass.lines))

=============================================================================
