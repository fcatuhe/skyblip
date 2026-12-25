----------------------------- MODULE SetupDrive -----------------------------
CONSTANT Fixes

Fix(x) == x \in Fixes

None == "none"

VARIABLES hw, fw, sd, answers, portBusy, channel, usbLinks, otherPort,
          phase, drive, product, notice, restarted, probed

world == <<hw, fw, sd, answers, portBusy, channel, usbLinks, otherPort>>
vars == <<world, phase, drive, product, notice, restarted, probed>>

Init ==
    /\ hw \in {"go", "bravo", "other"}
    /\ fw \in {"bootloader", "meshtastic", "softrf", "meshcore", "other_fw", "skyblip_usb", "skyblip_old"}
    /\ sd \in {"factory", "downgraded_611", "other_sd"}
    /\ answers \in BOOLEAN
    /\ portBusy \in BOOLEAN
    /\ channel \in BOOLEAN
    /\ usbLinks \in BOOLEAN
    /\ otherPort \in {"adafruit", "seeed"}
    /\ hw = "other" => fw \in {"bootloader", "meshtastic", "other_fw"} /\ sd = "factory"
    /\ hw = "go" => sd \in {"factory", "other_sd"}
    /\ hw = "bravo" /\ fw = "softrf" => sd = "downgraded_611"
    /\ fw # "meshtastic" => ~answers
    /\ fw \in {"bootloader", "skyblip_usb", "skyblip_old"} => ~portBusy
    /\ fw # "skyblip_usb" => ~channel /\ ~usbLinks
    /\ ~channel => ~usbLinks
    /\ ~(hw = "bravo" /\ fw = "other_fw") => otherPort = "adafruit"
    /\ phase = "idle" /\ drive = None /\ product = None /\ notice = None
    /\ restarted = FALSE /\ probed = FALSE

Port ==
    CASE fw = "skyblip_old" -> None
      [] fw = "skyblip_usb" -> "skyblip"
      [] fw = "bootloader" /\ hw = "go" -> "go_boot"
      [] fw = "bootloader" /\ hw = "bravo" -> "bravo_boot"
      [] fw = "bootloader" /\ hw = "other" -> "go_boot"
      [] fw = "meshtastic" /\ hw = "go" -> "go_mesh"
      [] fw = "meshtastic" /\ hw \in {"bravo", "other"} -> "shared_adafruit"
      [] fw \in {"softrf", "meshcore"} -> "shared_adafruit"
      [] fw = "other_fw" /\ hw = "bravo" /\ otherPort = "seeed" -> "unknown_seeed"
      [] OTHER -> "unknown_adafruit"

PortProduct ==
    CASE Port \in {"go_boot", "go_mesh"} -> "go"
      [] Port \in {"bravo_boot", "unknown_seeed"} -> "bravo"
      [] Port = "unknown_adafruit" -> IF Fix("shared_product") THEN None ELSE "go"
      [] OTHER -> None

ByHandOffered ==
    phase = "idle" /\ (notice = "port_closed" \/ (Fix("busy_by_hand") /\ notice = "port_busy"))

DriveText ==
    IF phase # "drive" THEN None
    ELSE IF drive = "restarted" THEN "restarted"
    ELSE IF drive = "ready" THEN "ready"
    ELSE IF Fix("drive_reason") THEN
      CASE drive = "unidentified" /\ product # None -> "other_firmware_known"
        [] drive = "unidentified" /\ product = None -> "other_firmware"
        [] drive = "by_hand" /\ product # None -> "gesture_known"
        [] OTHER -> "by_hand"
    ELSE IF product # None THEN "gesture_known"
    ELSE "softrf"

GesturesShown ==
    IF phase # "drive" \/ drive \notin {"unidentified", "by_hand"} THEN {}
    ELSE IF product = None THEN {"go", "bravo"}
    ELSE {product}

ClosePortChooser ==
    /\ phase = "idle"
    /\ notice' = "port_closed"
    /\ UNCHANGED <<world, phase, drive, product, restarted, probed>>

PickPort ==
    /\ phase = "idle" /\ Port # None
    /\ IF Port = "skyblip" THEN
         IF channel THEN
           /\ phase' = "drive" /\ drive' = "by_hand"
           /\ product' = IF usbLinks THEN hw ELSE None
           /\ notice' = None /\ restarted' = FALSE /\ probed' = FALSE
         ELSE
           /\ phase' = "running_skyblip" /\ drive' = None /\ product' = None
           /\ notice' = None /\ restarted' = FALSE /\ probed' = FALSE
       ELSE IF Port \in {"go_boot", "bravo_boot"} THEN
         /\ phase' = "drive" /\ drive' = "ready" /\ product' = PortProduct
         /\ notice' = None /\ restarted' = FALSE /\ probed' = FALSE
       ELSE IF Port = "shared_adafruit" /\ ~Fix("probe_shared") THEN
         /\ phase' = "drive" /\ drive' = "unidentified" /\ product' = None
         /\ notice' = None /\ restarted' = FALSE /\ probed' = FALSE
       ELSE IF portBusy THEN
         /\ phase' = "idle" /\ drive' = None /\ product' = None
         /\ notice' = "port_busy" /\ restarted' = FALSE /\ probed' = FALSE
       ELSE IF answers THEN
         IF hw \in {"go", "bravo"} THEN
           /\ phase' = "drive" /\ drive' = "restarted" /\ product' = hw
           /\ notice' = None /\ restarted' = TRUE /\ probed' = TRUE
         ELSE
           /\ phase' = "idle" /\ drive' = None /\ product' = None
           /\ notice' = "other_board" /\ restarted' = FALSE /\ probed' = TRUE
       ELSE
         /\ phase' = "drive" /\ drive' = "unidentified" /\ product' = PortProduct
         /\ notice' = None /\ restarted' = FALSE /\ probed' = TRUE
    /\ UNCHANGED world

EnterByHand ==
    /\ ByHandOffered
    /\ phase' = "drive" /\ drive' = "by_hand" /\ product' = None
    /\ notice' = None /\ restarted' = FALSE /\ probed' = FALSE
    /\ UNCHANGED world

ChooseDrive ==
    /\ phase = "drive" /\ notice = None
    /\ IF hw = "other" THEN
         /\ phase' = "drive" /\ notice' = "other_board"
         /\ UNCHANGED <<drive, product, restarted, probed>>
       ELSE IF sd = "factory" THEN
         /\ phase' = "written" /\ notice' = None
         /\ UNCHANGED <<drive, product, restarted, probed>>
       ELSE
         /\ phase' = "drive"
         /\ notice' = IF hw = "bravo" /\ (~Fix("softdevice_match") \/ sd = "downgraded_611")
                      THEN "downgraded_bootloader"
                      ELSE "other_softdevice"
         /\ UNCHANGED <<drive, product, restarted, probed>>
    /\ UNCHANGED world

Rest ==
    /\ (phase \in {"written", "running_skyblip"} \/ notice \in {"other_board", "downgraded_bootloader", "other_softdevice"})
    /\ UNCHANGED vars

Next == ClosePortChooser \/ PickPort \/ EnterByHand \/ ChooseDrive \/ Rest

Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ phase \in {"idle", "drive", "written", "running_skyblip"}
    /\ drive \in {None, "ready", "restarted", "unidentified", "by_hand"}
    /\ product \in {None, "go", "bravo"}
    /\ notice \in {None, "port_closed", "port_busy", "other_board", "downgraded_bootloader", "other_softdevice"}
    /\ restarted \in BOOLEAN /\ probed \in BOOLEAN

AccurateDriveText ==
    phase = "drive" =>
        /\ (DriveText = "restarted" => restarted /\ product = hw)
        /\ (DriveText = "ready" => fw = "bootloader")
        /\ (DriveText = "softrf" => fw = "softrf")
        /\ (DriveText \in {"other_firmware", "other_firmware_known"} =>
              fw \notin {"bootloader", "skyblip_usb", "skyblip_old"} /\ ~answers)
        /\ (DriveText \in {"by_hand", "gesture_known"} => ~probed)

GestureMatchesHardware ==
    phase = "drive" /\ drive \in {"unidentified", "by_hand"} /\ hw \in {"go", "bravo"} =>
        hw \in GesturesShown

FactoryAutoRestarts ==
    phase = "drive" /\ drive # "by_hand" /\ hw \in {"go", "bravo"} /\ fw = "meshtastic" /\ answers =>
        drive = "restarted" /\ product = hw

AccurateBootloaderNotice ==
    /\ (notice = "downgraded_bootloader" => hw = "bravo" /\ sd = "downgraded_611")
    /\ (notice = "other_softdevice" => hw \in {"go", "bravo"} /\ sd # "factory" /\ ~(hw = "bravo" /\ sd = "downgraded_611"))
    /\ (notice = "other_board" => hw = "other")

PortTroubleOffersByHand ==
    phase = "idle" /\ notice \in {"port_closed", "port_busy"} => ByHandOffered

SafeWrite ==
    phase = "written" => hw \in {"go", "bravo"} /\ sd = "factory"

=============================================================================
