--------------------------- MODULE UnifiedSetupFlash ---------------------------
EXTENDS Naturals
CONSTANT Fixes
Fix(x) == x \in Fixes
Profiles == {"full", "usb", "serial", "ble", "desktop", "ios"}
Products == {"go", "bravo", "skypost"}
Serial(p) == p \in {"full", "usb", "serial"}
Picker(p) == p \in {"full", "usb"}
Bluetooth(p) == p \in {"full", "ble"}

VARIABLES browser, product, fault, s
vars == <<browser, product, fault, s>>
Esp == product = "skypost"
Faults ==
    {"ok","busy","running","drop","checksum","foreign","no_key","no_room","old"}
    \cup IF Esp THEN {"no_sync","chip","mac","small","anonymous","devkit","other_model",
                      "trailer","header","shared_board","changed_mac","occupied","short","oversize"}
          ELSE {"drive_changed","missing","wrong_sd","unlisted","by_hand"}

Board(p) == CASE p = "go" -> "T-Echo" [] p = "bravo" -> "X1" [] OTHER -> "T-Beam"
Other == IF product = "go" THEN "bravo" ELSE "go"
Physical == CASE fault \in {"devkit","other_model"} -> "other_s3"
                 [] fault = "drive_changed" -> Board(Other)
                 [] fault = "unlisted" -> "other_nrf"
                 [] OTHER -> Board(product)
Silent == fault \in {"anonymous","devkit","no_sync"}
Shared == fault = "shared_board"
Meshtastic == IF Silent \/ fault = "by_hand" THEN "unknown"
              ELSE IF fault = "drive_changed" THEN Board(product) ELSE Physical
ChipId == IF fault = "chip" THEN 0 ELSE 9
FlashMiB == IF fault = "small" THEN 4 ELSE 8
Mac == IF fault = "mac" THEN "unreadable" ELSE "macA"
InfoBoard == Physical
SoftDevice(p) == IF p = "go" THEN "6.1.1" ELSE "7.3.0"
ObservedSD == CASE fault = "missing" -> "unknown"
                   [] fault = "wrong_sd" -> SoftDevice(Other)
                   [] OTHER -> SoftDevice(product)
RomOK == ChipId = 9 /\ FlashMiB = 8 /\ Mac # "unreadable"
DriveOK == InfoBoard = Board(product) /\ ObservedSD = SoftDevice(product)
ProbeOK == Meshtastic \in {"unknown", Board(product)}
ImageClass == IF fault = "foreign" THEN Other ELSE product
TrailerOK == fault # "trailer"
HeaderOK == fault # "header"
DigestOK == fault # "checksum"
SlotPages == IF Esp THEN 768 ELSE IF product = "go" THEN 182 ELSE 181
TrailerPage == SlotPages - 1
ImageEnd == IF fault = "no_room" THEN TrailerPage * 4096 ELSE 4097
TrustPage == (ImageEnd + 4095) \div 4096
Room == TrustPage < TrailerPage /\ fault \notin {"no_key","old"}
TrustPossible == Room /\ fault # "occupied"
Bytes == CASE fault = "short" -> \h31f000 [] fault = "oversize" -> \h321000 [] OTHER -> \h320000
PatchPage == IF Fix("offset") THEN TrustPage ELSE TrailerPage
Guided == IF Esp /\ Fix("serial") THEN Serial(browser) ELSE Picker(browser)
ByHand == ~Esp /\ browser \in {"desktop","serial"}

Init ==
    /\ browser \in Profiles /\ product \in Products /\ fault \in Faults
    /\ s = [phase |-> "start", claim |-> "none", chosen |-> "none",
            retried |-> FALSE, manual |-> FALSE, seeded |-> FALSE, interrupted |-> FALSE,
            wrote |-> FALSE, verified |-> FALSE, bound |-> "none"]

Offers ==
    CASE s.phase = "start" ->
             IF Guided THEN {"probe"}
             ELSE IF Fix("fallback") THEN IF ByHand THEN {"manual","transfer"} ELSE {"transfer"}
             ELSE {}
      [] s.phase = "gesture" -> IF Fix("gesture") THEN {"boot_reset"} ELSE {}
      [] s.phase = "picture" -> {"confirm","decline"}
      [] s.phase = "product" -> {"skypost","panel"}
      [] s.phase = "review" -> {"install","cancel"}
      [] s.phase = "recover" -> IF s.retried THEN {"transfer"} ELSE {"reprobe","transfer"}
      [] s.phase = "blocked" -> IF s.retried THEN {"transfer"} ELSE {"identify","transfer"}
      [] OTHER -> {}

Start ==
    /\ s.phase = "start" /\ \E a \in Offers :
         s' = [s EXCEPT !.phase = IF a = "probe" THEN "probe" ELSE a]
Probe ==
    /\ s.phase = "probe"
    /\ s' = [s EXCEPT !.phase =
          CASE fault = "running" /\ Fix("adopt") -> "adopt"
            [] fault = "busy" /\ ~s.retried -> "recover"
            [] ~ProbeOK -> "blocked"
            [] ~Esp -> "drive"
            [] fault = "no_sync" -> "gesture"
            [] OTHER -> "rom"]
ReadDrive ==
    /\ s.phase = "drive"
    /\ LET ok == (InfoBoard = Board(product) \/ ~Fix("drive")) /\
                 (ObservedSD = SoftDevice(product) \/ ~Fix("softdevice"))
       IN s' = [s EXCEPT !.phase = IF ok THEN "validate" ELSE "blocked",
                !.chosen = product, !.bound = InfoBoard]
BootReset ==
    /\ s.phase = "gesture" /\ "boot_reset" \in Offers
    /\ s' = [s EXCEPT !.manual = TRUE, !.phase = "rom"]
ReadRom ==
    /\ s.phase = "rom"
    /\ s' = [s EXCEPT !.bound = Mac, !.chosen = product,
             !.phase = CASE ~RomOK /\ Fix("silicon") -> "blocked"
                         [] Silent /\ Fix("claim") -> "picture"
                         [] Shared /\ Fix("intent") -> "product"
                         [] OTHER -> "validate"]
Picture ==
    /\ s.phase = "picture"
    /\ \E c \in {"T-Beam","other_s3"} :
         s' = [s EXCEPT !.claim = c, !.phase = IF c = Board(product) THEN "validate" ELSE "blocked"]
SelectProduct ==
    /\ s.phase = "product"
    /\ \E p \in Offers :
          s' = [s EXCEPT !.chosen = p, !.claim = p,
                !.phase = IF p = product THEN "validate" ELSE "blocked"]
Validate ==
    /\ s.phase = "validate"
    /\ LET allowed == (DigestOK \/ ~Fix("digest")) /\ (ImageClass = product \/ ~Fix("class"))
                      /\ (~Esp \/ (HeaderOK /\ TrailerOK) \/ ~Fix("trailer"))
                      /\ (~Esp \/ Bytes = \h320000 \/ ~Fix("length"))
       IN s' = [s EXCEPT !.phase = IF allowed THEN "review" ELSE "blocked",
                !.seeded = Room /\ (fault # "occupied" \/ ~Fix("empty")) /\ Fix("trust")]
Approve ==
    /\ s.phase = "review"
    /\ \E a \in Offers : s' = [s EXCEPT !.phase = IF a = "install" THEN "writing" ELSE "cancel"]
Interrupt ==
    /\ s.phase \in {"writing","written"}
    /\ \E event \in {"reload","back","language","deploy"} :
         LET veto == IF s.phase = "writing" THEN Fix("veto") ELSE Fix("return_veto")
         IN s' = IF veto THEN s ELSE [s EXCEPT !.phase = "abandoned", !.interrupted = TRUE]
Write ==
    /\ s.phase = "writing"
    /\ s' = [s EXCEPT !.phase = IF fault = "drop" THEN "recover" ELSE "written",
             !.wrote = TRUE, !.verified = ~Fix("readback")]
Reappear ==
    /\ s.phase = "written"
    /\ \E runtime \in {"target","other","wrong_build","unconfirmed"} :
         LET mac == IF fault = "changed_mac" THEN "macB" ELSE Mac
             match == runtime = "target" /\ (~Esp \/ mac = s.bound)
         IN s' = [s EXCEPT !.verified = match, !.phase = IF match THEN "connected" ELSE "recover"]
Recover ==
    /\ s.phase \in {"recover","blocked"} /\ Fix("recover")
    /\ \E a \in Offers :
         s' = [s EXCEPT !.retried = TRUE, !.phase =
             CASE a = "transfer" -> "transfer"
               [] a = "reprobe" /\ s.wrote -> "written"
               [] OTHER -> "probe"]
Step == /\ UNCHANGED <<browser,product,fault>>
        /\ (Start \/ Probe \/ ReadDrive \/ BootReset \/ ReadRom \/ Picture \/
            SelectProduct \/ Validate \/ Approve \/ Write \/ Reappear \/ Recover)
End == s.phase \in {"connected","adopt","cancel","transfer","manual","abandoned"}
Next == Step \/ (Interrupt /\ UNCHANGED <<browser,product,fault>>) \/ (End /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars
FairSpec == Spec /\ WF_vars(Step /\ (s.phase # "written" \/ Fix("reconnect")))

Writing == s.phase = "writing" \/ s.wrote
TypeOK == browser \in Profiles /\ product \in Products /\ s.claim \in {"none","T-Beam","other_s3","panel","skypost"}
Works ==
    CASE s.phase = "start" ->
        (IF (Esp /\ Serial(browser)) \/ (~Esp /\ Picker(browser)) THEN {"probe"} ELSE {}) \cup
        (IF ByHand THEN {"manual"} ELSE {}) \cup {"transfer"}
      [] s.phase = "gesture" -> IF Esp THEN {"boot_reset"} ELSE {}
      [] s.phase = "recover" -> {"reprobe","transfer"}
      [] s.phase = "review" -> {"install","cancel"}
      [] s.phase = "picture" -> {"confirm","decline"}
      [] s.phase = "product" -> {"skypost","panel"}
      [] OTHER -> {"identify","transfer"}
NoDeadEnd == /\ ~End => ENABLED Step
             /\ s.phase \in {"start","gesture","review","recover","blocked","picture","product"} =>
                 Offers # {} /\ Offers \subseteq Works
NoWriteContradictsEvidence == Writing =>
    Guided /\ ProbeOK /\ (IF Esp THEN RomOK /\ s.bound = Mac ELSE DriveOK)
SilentBoardNeedsClaim == Writing /\ Silent => s.claim = "T-Beam"
BoardDoesNotChooseProduct == Writing /\ Shared => s.claim = product
PhysicalMatch == Writing => Board(ImageClass) = Physical
NoCrossFlash == Writing => ImageClass = s.chosen /\ s.chosen = product /\
                ((~Silent \/ s.claim = Physical) => PhysicalMatch)
FactoryIntact == Writing => HeaderOK /\ TrailerOK /\ DigestOK /\ (~Esp \/ Bytes = \h320000)
TrustSeeded == Writing => s.seeded = TrustPossible
TrailerSurvives == Writing /\ s.seeded =>
    PatchPage * 4096 >= ImageEnd /\ PatchPage < TrailerPage
NoSelfInterrupt == ~s.interrupted
WrittenIsNotVerified == s.verified => s.phase = "connected" /\ s.wrote /\ fault # "changed_mac"
AdoptBeforeInstall == fault = "running" => ~Writing
SerialCanFlashEsp == Esp /\ browser = "serial" /\ s.phase = "start" => "probe" \in Offers
Finishes == <>End /\ (s.phase = "writing" ~> (s.phase \in {"connected","recover"}))
=============================================================================
