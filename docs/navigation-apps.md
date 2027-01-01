# Navigation apps

This file records what we know about each navigation app that could show skyBlip traffic: what the app's maker says, what other device makers say, and what we or pilots saw. It is the evidence behind [skyblip.eu/navigation-apps](https://skyblip.eu/navigation-apps) (`server/content/pages/navigation-apps*.html.erb`). [skyblip.eu/navigation-apps/developers](https://skyblip.eu/navigation-apps/developers) describes the stream itself for app makers, and its examples are the lines `firmware/test/core/test_nmea_examples.cpp` checks. Change the page only after you add the fact here, with its source and the date you read it.

## What skyBlip sends

- Go and Bravo have Bluetooth LE and no Wi-Fi.
- Both expose two serial GATT services: HM-10, service `FFE0` with characteristic `FFE1`, the one FLARM devices use, and Nordic UART `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` (`firmware/hardware/platform/zephyr/link_gatt.cpp`). They advertise `FFE0` (`link_advertising.cpp`).
- The stream is FLARM's data port format: `$GPRMC`, `$GPGGA`, `$GPGSA`, `$PFLAU`, `$PFLAA`, `$PGRMZ` with a barometer, and `$LK8EX1` (`docs/adsl-nmea-proposal.md`, "The current stack loses ADS-L fields"). `$GPGSA` and the `,2` that ends `$PGRMZ` came in 0.8.4: 0.8.3 and earlier send no `$GPGSA` and end `$PGRMZ` with `,3` with a fix and `,1` without.
- An ADS-B target's `$PFLAA` ends with `,0,1,`: NoTrack 0 and Source 1, with RSSI empty or set. ADS-L, FLARM and uplink targets keep the 11 fields (#175, `firmware/core/protocol/nmea_out.cpp`).
- `$PFLAA` positions are relative to our own fix, so with no fix no target is sent.
- A Mode S transponder with no ADS-B position goes out as a FLARM non-directional `$PFLAA`: the nearest in height within 610 m, at a fixed 7408 m in RelativeNorth, RelativeEast empty, Source 6, AlarmLevel 0 (#719).
- A Go accepts three connections at once.

An app can show skyBlip traffic only if it reads FLARM NMEA over Bluetooth LE. An app that reads GDL 90, or FLARM NMEA over Wi-Fi only, cannot.

## Status by app

Read on 7 December 2026 unless a line says otherwise. "Tested by us" means François tested it. "Reported" means a pilot told us and we have not confirmed it, so the site says "Reported to work". The EFB test matrix for Bravo alone is #182, the paired one #198.

| App | Bluetooth LE FLARM NMEA | ADS-L, Go | FLARM, Go | ADS-B, Bravo or Tango | Mode S, Bravo or Tango | Evidence |
|---|---|---|---|---|---|---|
| SDVFR Next | planned for January 2027 | available in January 2027 | available in January 2027 | available in January 2027 | available in January 2027 | earlier pilot reports proved wrong; support scheduled for January 2027 (31 December 2026) |
| SkyDemon | yes | reported by a pilot, December 2026 | reported by a pilot, December 2026 | reported by a pilot, December 2026 | should work | pilot report to François (9 December 2026), FLARM FTD-115, SkyDemon Connectivity, SkyDemon forum topic 33170 |
| EasyVFR 4 | yes, per one pilot | should work | should work | reported by one pilot | compatibility unknown | pilot email (7 December 2026); reads `$PFLAA` over BLE from Bravo |
| VFRnav | yes | reported by one pilot, on the ground | same | should work | compatibility unknown | zx900ee on ULforum.de, SoftRF wiki; reads `$PFLAA` over BLE from Go |
| Aviation GPS | yes | works, tested by us, January 2027 | works, tested by us, January 2027 | works, tested by the developer, December 2026 | compatibility unknown | developer email (31 December 2026), François tested with a Go (January 2027), Aviation GPS Pilot's Guide; reads `$PFLAA` over BLE |
| XCSoar | yes | works, tested by us | works, tested by us | should work | should work | FLARM FTD-115, XCSoar source (`StaticParser.cpp` reads NoTrack, Source 6 and empty RelativeEast; `MapWindowTraffic.cpp` draws non-directional targets as a circle on the radar) |
| LK8000 | yes, on HM-10 | works, tested by us | works, tested by us | should work | compatibility unknown | SoftRF wiki, `docs/adsl-nmea-proposal.md`, LK8000 source (`LKFlarm.cpp` reads `$PFLAA` over HM-10 but converts empty RelativeEast to 0 via `strtod` and ignores Source) |
| SeeYou Navigator | yes | should work | should work | should work | compatibility unknown | FLARM FTD-115 (no documented non-directional Mode S `$PFLAA` support) |
| Enroute Flight Navigation | yes | should work | should work | should work | should work | FLARM FTD-115, SoftRF wiki, Enroute source (`TrafficDataSource_Abstract_FLARM.cpp` handles empty RelativeEast via `factorWithoutPosition`) |
| XCTrack | yes | should work | should work | should work | compatibility unknown | SoftRF wiki, XCTrack manual (no documented non-directional Mode S `$PFLAA` support) |
| ForeFlight | no | not compatible (no Bluetooth) | not compatible (no Bluetooth) | not compatible (no Bluetooth) | not compatible (no Bluetooth) | ForeFlight support, FLARM FTD-115 |
| Air Navigation Pro | Wi-Fi TCP only in FTD-115 | not checked | not checked | not checked | not checked | FLARM FTD-115 |
| Airmate | Wi-Fi GDL 90 only in FTD-115 | not checked | not checked | not checked | not checked | FLARM FTD-115 |
| Helios Horizon | Wi-Fi GDL 90 only in FTD-115 | not checked | not checked | not checked | not checked | FLARM FTD-115 |

A Go sends ADS-L and FLARM targets with the same 11-field `$PFLAA`, so an app that draws one draws the other. Mode S targets with no position go out as FLARM non-directional `$PFLAA`, with RelativeEast empty, Source 6 and no alarm, from a Go in a Tango or a Bravo alone (#719, merged 7 December 2026, not in 0.8.2).

To do: test SkyDemon with a Go ourselves, and record the pilot report with its link. Confirm the device François used for the XCSoar and LK8000 tests. Test SDVFR Next once its January 2027 release ships.

## Sources

### Aviation GPS

Developer email (Marian, 31 December 2026): Aviation GPS (iPhone, iPad and Android) reads traffic from a Bravo over Bluetooth LE since version 2.7.3. Tested by the developer on iPhone and Android with a MeshTracker X1 running Bravo and flown in the UK. François tested it with a Go in January 2027 (ADS-L and FLARM; Mode S not tested).

[Pilot's Guide](https://aviationgps.pages.dev/) (version 2.7.4, read 31 December 2026): documents Bluetooth receiver support for a Seeed SenseCAP MeshTracker X1 running skyBlip Bravo (tested with 0.8.5), enabled under SET > TRAFFIC > BLUETOOTH RECEIVER, auto-connecting when it is the only skyBlip receiver nearby, with App Store and Google Play links.

### FLARM, EFB guide FTD-115 version 1.02

[FTD-115 v1.02](https://www.flarm.com/wp-content/uploads/2026/03/FTD-115-FLARM-Hub-EFB-Guide-v1.02.pdf), revised 19 March 2026, covers the PowerFLARM Flex and Fusion. It sends the FLARM ICD over BLE on `FFE0`/`FFE1` for iOS and Android, the FLARM ICD over Wi-Fi on TCP port 2000 or a WebSocket, and GDL 90 over Wi-Fi on UDP port 4000. "FLARM-specific messages are not included" in GDL 90. Hub 1.80 and later support BLE only, not Bluetooth Classic. Only one BLE connection is possible at a time.

Per app:

- Air Navigation Pro: Wi-Fi, traffic source "FLARM [...]", 10.10.10.10 port 2000.
- Airmate: Wi-Fi, "ADS-B Device", GDL 90.
- Enroute: BLE, traffic source Bluetooth LE, protocol NMEA. Also Wi-Fi GDL 90 on UDP 4000.
- EasyVFR: Wi-Fi, "GDL90 Stratux [...]". No BLE line.
- ForeFlight: Wi-Fi, GDL 90 with auto-discovery. Bluetooth Classic listed as legacy only. No BLE line.
- Helios Horizon: Wi-Fi, "Stratux or Compatible GDL90 Device".
- SeeYou Navigator: BLE, add a FLARM device under Devices, enable the FLARM layer.
- SkyDemon: BLE, "Add Bluetooth Device under Connectivity: Select FLARM device", then "NMEA (FLARM or GPS)". Also Wi-Fi as "GDL90 Compatible Device".
- XCSoar: BLE, port is the device name as "BLE sensor", driver FLARM. Also Wi-Fi TCP client on port 2000.

### ForeFlight

[Does ForeFlight support FLARM?](https://support.foreflight.com/hc/en-us/articles/360049494814-Does-ForeFlight-support-FLARM), updated 4 November 2024. It names four FLARM paths:

- Sentry Plus, from ForeFlight 14.5, with a FLARM decoding licence.
- uAvionix SkyEcho 2, in Europe, from 11.5, with a FLARM decoding licence.
- "FLARM via NMEA or GDL90". From 11.7, FLARM traffic "can be received via the GDL90 protocol (Europe only) or FLARM NMEA messages. Supported FLARM messages include PFLAU and PFLAA for traffic and GPRMC, GPGGA, and GPGSA for GPS. An adapter may be needed to convert NMEA data for compatibility with the iPad."
- PowerFLARM "through the air-avionics air-connect WiFi module when hosted at IP address 192.168.1.1 on TCP Port 2000".

It names no Bluetooth path for FLARM traffic. [FLARM NMEA Support](https://foreflight.com/enhancements/flarm-nmea-support), August 2019, release 11.7, says "Third-party devices that deliver FLARM traffic information via the NMEA protocol can now display that traffic" and names no transport. ForeFlight's GDL 90 extension specifies UDP port 4000 ([foreflight.com/connect/spec](https://www.foreflight.com/connect/spec/)). Cloudflare blocks the support site to `curl`, so read it in a browser.

Conclusion: ForeFlight cannot take traffic from a Go or a Bravo. We removed it from the site on 7 December 2026.

### SkyDemon

- [Connectivity](https://www.skydemon.aero/start/connectivity): "In 2024 we built Bluetooth LE capabilities into SkyDemon, enabling stable wireless connectivity to a wide range of cockpit avionics that support RS232 communication." For traffic, "SkyDemon connects to most of these devices via WiFi". It names FLARM devices as receiving "FLARM data and many devices receive ADS-B data too". It says nothing about ADS-B in `$PFLAA` over Bluetooth.
- SkyDemon forum [topic 32592](http://forums.skydemon.aero/PrintTopic32592.aspx), December 2020: SkyDemon rejects a `$PFLAA` IDType of 3 with "Unexpected GPS data". It accepts 0, 1 and 2. Tim D. of SkyDemon, 16 December 2020: "If we encountered a 3 we would indeed abort the connection" (quoted in #175). Our `address_mapping_table_to_id_type` never sends 0 or 3 (`firmware/test/core/test_nmea_out.cpp`).
- SkyDemon forum [topic 33170](http://forums.skydemon.aero/PrintTopic33170.aspx), 2021: with a PowerFLARM Fusion as a GDL 90 device, SkyDemon shows FLARM and ADS-B targets but no bearingless Mode S ones. Those need the FLARM protocol.
- The GA/TAS tracker sends `,<NoTrack>,<Source>,` on every `$PFLAA`, and its README says SkyDemon was tested in flight over Bluetooth and Wi-Fi NMEA (rvt/openace, cited in #175).

SkyDemon support, replying to a pilot on 8 December 2026: "it doesn't look like you're receiving any altitude data from the connected device. Can you clarify if it has an in-built barometric sensor or if it's just a GPS chip? [...] without a barometer, we can't show other traffic from the device." Every Go and Bravo has a barometer, and a recording of Go 000001 in a Tango on 8 December 2026 shows `$PGRMZ` in every pass. What we found and changed in 0.8.4:

- Garmin defines the third field of `$PGRMZ` as "2 = user altitude, 3 = GPS altitude" ([NMEA sentence information](http://www.microchem.fr/ayet/gps_maison/nmea_info.htm), read 8 December 2026). We sent `,3` with a fix, so we labelled our barometric altitude as GPS altitude, and `,1` without, which Garmin does not define. FLARM's data port document FTD-012 v1.1, section 8.10, says to treat `,3`, no field and `,2` alike and that FLARM sends only `,2`. We now always send `,2`.
- GA/TAS (rvt/openace) left a note on a fixed `$GPGSA,A,3,...`: "We seem to need this to get altitude in SkyDemon" (`src/lib/dataport/ace/src/dataport.cpp`, read 8 December 2026). It now passes its receiver's sentences through, `$GPGSA` included. FTD-012 section 8.8 lists `$GPGSA` as sent by FLARM. We now send it after `$GPGGA`.
- Tim D. of SkyDemon, forum [topic 32128](http://forums.skydemon.aero/Topic32128.aspx), 10 September 2020: a device posing as FLARM should not issue `$PFLAU` alarms, which override SkyDemon's own collision logic. We send alarm level 1 at most and have not changed it.

Reported on 9 December 2026: one pilot reported that SkyDemon shows ADS-L, FLARM and ADS-B traffic (Mode S still not tested). We have not sent anything to SkyDemon ourselves yet.

Earlier, a pilot saw no ADS-B traffic from their Bravo in SkyDemon on 7 December 2026, while EasyVFR showed it. That earlier report predated the 0.8.4 `$PGRMZ`/`$GPGSA` changes and the 9 December 2026 report.

### EasyVFR 4

- Pilot email, 7 December 2026: Bravo's ADS-B shows in EasyVFR, and "in their manual they confirm that they support ADSB over BLE". We have not found that manual page.
- [Why does EasyVFR not use Bluetooth/PowerFLARM?](https://support.easyvfr4.aero/help/why-does-easyvfr-not-use-bluetooth-powerflarm), updated 10 August 2023: "At this moment we don't have the resources to get the extremely expensive licenses from Apple to use Bluetooth in our app." The pilot's report contradicts it, so the article is likely out of date.
- [Remote tuning of your VHF Radio via bluetooth or wifi](https://support.easyvfr4.aero/help/remote-tuning-of-your-vhf-radio), and the 4.6.15 RC3 release of 23 December 2025, "Bluetooth Radio Tuning": EasyVFR has used Bluetooth since late 2025.
- [Connectivity](https://easyvfr4.aero/features/connectivity/) compares Wi-Fi receivers only: SkyEcho 2, Stratux, PilotAware Rosetta, PowerMouse+, Neurone, Dynon DRX, Stratus 3 and iLevil.

Cloudflare blocks the EasyVFR sites to `curl`, so read them in a browser.

### VFRnav

zx900ee on [ULforum.de](https://www.ulforum.de/ultraleicht/forum/2_technik-und-flugzeuge/11270_ads-l-auf-hardware-ab-68-eur-open-source-feedback-willkommen#post_176072), 29 November 2026, after testing a Go on the ground: "Die Verkehrsdaten können via BT an ein Tablet etc. übertragen werden und dort entsprechend in der moving map dargestellt werden (mit VFRnav hat es funktioniert, andere Apps habe ich nicht getestet)".

### SoftRF

The [Badge Edition](https://github.com/lyusupov/SoftRF/wiki/Badge-Edition) page lists the apps known to work with a T-Echo over Bluetooth LE, which sends NMEA on HM-10 and Nordic UART: XCSoar, LK8000, FlySkyHy, XCTrack, Enroute Flight Navigation, VFRnav and SkyTraffic Radar. It does not say which service each app uses.

### XCSoar

`src/Device/Driver/FLARM/StaticParser.cpp` reads NoTrack, Source (including `6` = `SourceType::MODES`) and RSSI whenever they are present, with no version check, reads a missing Source as FLARM (#175), and accepts an empty RelativeEast as a non-directional target (`relative_east = 0`). `src/MapWindow/MapWindowTraffic.cpp` skips plotting no-position targets on the map and displays them as a circle on the FLARM radar (read 1 January 2027). The generic parser reads all seven of our sentence types whatever driver the pilot selects (`docs/adsl-nmea-proposal.md`).

### LK8000

`Common/Source/Comm/LKFlarm.cpp` (`NMEAParser::PFLAA`, read 1 January 2027) reads the first 11 fields of `$PFLAA` and does not check for an empty RelativeEast (`strtod` turns it into `0`) or read field 12 (`Source`). Bearingless Mode S targets are therefore not marked "should work" pending testing.

### Enroute Flight Navigation

`src/traffic/TrafficDataSource_Abstract_FLARM.cpp` (`processFLARMMessagePFLAA`, read 1 January 2027) reads the first 11 fields and ignores the rest (#175). When `arguments[2]` (RelativeEast) is empty, it takes horizontal distance from `arguments[1]` (RelativeNorth) and emits `factorWithoutPosition` for non-directional targets.

### ADSBee

PantsForBirds/adsbee pull requests [#410](https://github.com/PantsForBirds/adsbee/pull/410) and [#411](https://github.com/PantsForBirds/adsbee/pull/411) add FLARM NMEA over BLE to an ADS-B receiver. They list SkyDemon, SeeYou Navigator, LK8000 and XCTrack as supporting it per FTD-115, all "not tested", and ForeFlight and Garmin Pilot as GDL 90 over Wi-Fi only.
