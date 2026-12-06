# skyPost: the plan for a first station

A skyPost is a ground station on a LilyGO T-Beam Supreme. The first one reads the aircraft the Open Glider Network (OGN) knows within about 30 km of an airfield, over Wi-Fi. It then sends them to the skyBlip Go units in range, in the ADS-L Traffic Uplink. The owner installs it from Briefing in a browser, reads its state on its own screen, and never climbs the mast to update it, because it updates itself over Wi-Fi.

This page is the plan for that minimum viable product (MVP): what it does, what it leaves for later, how it is built, and how we will know it works. It also lists the decisions still open.

## The story

A pilot flies with a Go near an airfield that has a skyPost on the clubhouse roof. Their Go shows the gliders, tow planes, paragliders and transponder aircraft that OGN sees around the field, including those the Go cannot hear for itself: ADS-B, FANET, SafeSky, PilotAware, and FLARM beyond direct range.

The club member who sets the station up does it in four steps:

1. Plug the board into a computer and install skyPost from Briefing in Chrome or Edge.
2. Give it the club's Wi-Fi and a station name in the same page.
3. Mount it with its two antennas.
4. Leave it. Its screen says whether it is relaying, and why not when it is not.

## What the MVP does

- Reads OGN's public APRS stream for a circle around the station, read-only.
- Turns each aircraft into an ADS-L Traffic Uplink record. It moves the position on to the second the record is sent, converts the altitude to the WGS-84 ellipsoid, and drops anything older than 10 s.
- Sends up to 10 aircraft per packet, a few packets each second, in the uplink window from 210 to 435 ms after each UTC second, on 869.525 MHz.
- Takes its timing from the L76K's pulse per second (PPS). Without a PPS lock it does not transmit.
- Installs from Briefing over USB, and is activated there with its own serial in skyBlip's ADS-L address range.
- Updates itself over Wi-Fi to a signed image, and rolls back if the new image fails its checks.
- Shows its state on the OLED: GNSS, Wi-Fi, OGN, what it relays, its airtime and its update.

The Go needs no change. It has listened in the uplink window since `86ab5ff8`, and `firmware/scenarios/ground_relay.json` already shows uplinked aircraft beside the ones a Go hears for itself.

## What the MVP leaves for later

- **Receiving on M-band:** hearing ADS-L and FLARM on 868.2 and 868.4 MHz at the station.
- **Uploading to OGN.** That needs a TOCALL and a password from OGN. It also needs OGN to say how a skyBlip address in table 58 should appear on its network. Ask now, because the answer takes time.
- **Bluetooth updates from Briefing.**
- **Solar power and the battery charge rules** of issue #32. The MVP runs from a 5 V supply with no cell in the holder.
- **Weather in the FIS-B uplink, ADS-B on a second radio, and the Heltec WiFi LoRa 32 V4.**

## Hardware

| Part | Choice |
|---|---|
| Board | LilyGO T-Beam Supreme, 868 MHz, with the L76K GNSS |
| 868 MHz antenna | An outdoor vertical antenna on a short, low-loss cable. No LNA, since the same antenna transmits |
| GNSS antenna | The board's antenna, or an active one with a view of the sky |
| Power | 5 V on USB-C, or from a PoE splitter on the mast. No 18650 cell |
| Box | IP65, with a bulkhead for the 868 MHz antenna |

The pins, as SoftRF's `LilyGO_TBeam_Supreme.h` maps them:

| Function | GPIO |
|---|---|
| SX1262 SPI: NSS, MOSI, SCK, MISO | 10, 11, 12, 13 |
| SX1262 RST, BUSY, DIO1 | 5, 4, 1 |
| L76K UART RX, TX, PPS, wake | 9, 8, 6, 7 |
| AXP2101 I2C SDA, SCL, IRQ | 42, 41, 40 |
| OLED (SH1106) and BME280 I2C SDA, SCL | 17, 18 |
| Button (BOOT) | 0 |

The AXP2101 powers the radio and the GNSS, so even the MVP needs a small driver for it. In SoftRF, ALDO3 powers the LoRa radio, ALDO4 the GNSS and ALDO1 the sensors and the OLED. The MVP driver turns those rails on, reads VBUS and keeps the charger off. Issue #32 sets the rules for charging and applies when a cell goes in.

## How a second runs

| Time after the UTC second | Channel | What happens |
|---|---|---|
| 207 to 442 ms | 869.525 MHz, O-band HDR, GMSK at 200 kbit/s | Send the uplink packets. Each starts after a clear channel check, with a 10 to 50 ms backoff between packets (ADS-L C.4) |
| the rest | none | The radio sleeps. The MVP does not receive |

A full packet of 10 aircraft lasts 9.4 ms on air (`adsl::kUplinkBurstUs`). Four packets a second is 38 ms, or 3.8% of the time. The band from 869.4 to 869.65 MHz allows 10% and 500 mW ERP. `protocols/common/en300220.h` gains the constants for this band, and `timing::AirTime` counts the station's airtime against them. The transmit power is set from the antenna's gain and the cable's loss, so the ERP stays at or below 27 dBm. The SX1262 gives at most +22 dBm at its pin.

## How an aircraft gets from OGN to a Go

1. The station opens one connection to `aprs.glidernet.org:14580` with a read-only login (`pass -1`) and the filter `r/<lat>/<lon>/30`. It uses port 15580, the test network, until the first site trial. On a reconnect it resolves the name again, and it sends a keepalive every 10 minutes.
2. It parses each aircraft line: address and address type, aircraft type, the flags for stealth and no tracking, the time, position, altitude, track, speed and climb.
3. It drops what the rules below exclude.
4. It keeps the freshest record for each address. An aircraft seen as both a FLARM ID and an ICAO address is merged through the registration that the OGN Device Database (DDB) gives for both.
5. Each second, it picks up to 10 aircraft per packet, nearest first, in turn, so each aircraft is sent every 2 to 3 s.
6. It moves each position on to the time the packet is sent. The `HHMMSS` in an OGN line has a resolution of one second, and ADS-L G.3 allows a record no older than 10 s and never one from the future.
7. It converts the altitude. The `A=` in an OGN line is height above the geoid, in feet. ADS-L G.1.7 wants height above the WGS-84 ellipsoid, so the station adds the geoid separation from its own GGA.
8. It encodes the packet with `protocol::AdslUplink::encode`, and its own table-58 address as the sender.

The DDB lists 36,912 devices, in 5.6 MB of JSON (downloaded 6 December 2026). skyblip.eu fetches it every day and builds a compact table for the stations: the address, its type, the tracked and identified flags, and an index that joins the devices of one registration. The table is sorted, signed with the server key and about 300 KB. The station downloads it over HTTPS and searches it in flash.

### Rules the relay keeps

- Drop an aircraft whose line carries the no-tracking flag.
- Drop an aircraft the DDB marks as not tracked. This is the MVP default, and decision 3 below may change it.
- Drop an aircraft over the uplink ceiling or outside the radius.
- Never re-stamp a record with the time it was received or sent.
- Count every packet against the 10% airtime budget, and stop sending before the budget runs out.

## Install from Briefing

The ESP32-S3 has its own USB, which Chrome and Edge reach over WebSerial with Espressif's vendor ID, 0x303A. Briefing installs the station the way it installs a Go, through a different loader:

1. **Detect the board.** Briefing adds a skyPost product. `installer.js` learns the vendor ID, and `serial.js` opens the port.
2. **Write the images.** Briefing resets the chip into its ROM loader and writes the MCUboot bootloader and the signed application. Espressif's `esptool-js` speaks the ROM loader's protocol. Check its upkeep before adding it as an importmap pin, as for any new dependency.
3. **Trust the browser.** Briefing writes the browser's trust record, as `uf2.js` does today for a Go, so this browser may configure the station later.
4. **Activate the station.** On first boot, Briefing activates it over the same port. skyblip.eu assigns its serial in table 58 against the ESP32's eFuse ID and signs it, as it does for a Go against the nRF FICR ID. The station is a unit with product `skypost`. Its slug needs its own prefix, such as `post-00xxxx`, because `Unit` parses `go-00xxxx` today.
5. **Set it up.** Briefing sets the Wi-Fi network and password, the station name and the uplink radius. The settings travel as the config messages a Go takes over Bluetooth, through a USB serial link behind `ports/link.h`.
6. **Confirm.** Briefing reads the station's state back, the same lines its OLED shows, and reports the install to skyblip.eu as it does for a Go.

## Updates over the air

The station updates itself over Wi-Fi. Each step reuses the rules that already keep a Go's updates safe.

- **Image slots.** MCUboot, in Espressif's port that Zephyr builds with sysbuild, holds two image slots in the 8 MB of flash. CI signs the skyPost image with the same development and production keys as the Go, and `core/dfu/product_check` refuses an image built for another product.
- **When to check.** The station asks skyblip.eu which image it should run, after each boot and every 6 hours. The answer names the release, the URL of its asset and the SHA-256 from the release's `SHA256SUMS`. The server picks the release from the key the station runs: production units get production releases, and development units get `dev-` builds.
- **When to install.** The station waits until it has relayed nothing for 15 minutes, so it does not go quiet while aircraft are around. It streams the image into the second slot, checks the hash and reboots into it as a test.
- **Confirming.** The new image confirms itself only after it has reached Wi-Fi, read OGN, locked on PPS and sent a packet within 10 minutes of boot. If it does not, the watchdog resets it and MCUboot boots the old image again.
- **Version rules.** A unit on the production key refuses an image older than the one it runs, as a Go does. The station reports each install, or each rollback, to skyblip.eu.
- **Recovery.** If an image cannot reach Wi-Fi at all, the owner plugs the station into Briefing and installs again.

## The OLED

The SH1106 screen is 128 by 64 pixels, which gives five lines of 21 characters. The first page always opens on the state that matters most: whether the station is relaying, and if not, why.

```
skyPost post-000012
RELAYING  23 in view
GPS 3D 11 sat PPS ok
WiFi -61 dBm  OGN ok
Sent 18/min  air 2.1%
```

When it is not relaying, the second line names the one reason, by priority: `TX OFF no PPS`, `TX OFF not activated`, `TX OFF airtime`, `NO OGN no Wi-Fi`, `NO OGN no data`, `IDLE no aircraft`.

A press on the button moves to the next page:

| Page | Lines |
|---|---|
| Network | Wi-Fi network and signal, IP address, OGN server, aircraft lines per minute, last error |
| Radio | ERP, packets per second, deferrals after the clear channel check, median record age when sent, sender address |
| Station | Firmware version and key, uptime, last reset reason, VBUS voltage, DDB date |
| Update | Last check, the version on offer, download progress, confirmed or rolled back |

The screen dims after 2 minutes and goes dark after 10 minutes, so a station that runs for years does not burn its OLED. A press wakes it. The pages are built in `ui/` from the station's state and tested on the host, as the Go's glass pages are.

## Where the code goes

| Path | What it gets |
|---|---|
| `firmware/boards/lilygo/t_beam_supreme/` | The Zephyr board, shared with skyBlip Panel. Start from Zephyr's `heltec_wifi_lora32_v3`, an ESP32-S3 with an SX1262 |
| `firmware/west.yml` | `hal_espressif` in the allowlist, and its Wi-Fi blobs, with an entry in `NOTICE.md` |
| `firmware/hardware/platform/zephyr/` | The ESP32 parts: device ID from the eFuse, reset causes, random numbers, watchdog, flash, Wi-Fi and sockets with TLS |
| `firmware/hardware/parts/axp2101/` | Driver and model: rails on, VBUS read, charger off |
| `firmware/hardware/parts/sh1106/` | Driver and model for the OLED |
| `firmware/protocols/ogn_aprs/` | The OGN APRS aircraft line, parsed into fields, with a version and tests on captured lines |
| `firmware/protocols/common/en300220.h` | The constants of the band from 869.4 to 869.65 MHz |
| `firmware/core/timing/` | The ground role in the scheduler: transmit in the uplink window, nothing else |
| `firmware/core/uplink/` | Choosing, pacing, extrapolating and converting altitude, plus the airtime budget |
| `firmware/core/ogn/` | The DDB table: its format, lookup and the rules for relaying |
| `firmware/products/skypost/` | The product: main loop, settings, services for OGN, the uplink, the update and the screen |
| `server/` | `skypost` units and their slug, activation against an eFuse ID, the image endpoint, the daily DDB table, and the ESP32 install in Briefing |
| `.github/workflows/firmware.yml` | Build, sign and publish the skyPost image with the others |

The parts the station reuses unchanged are the ADS-L uplink codec and its Reed-Solomon code (`protocols/adsl/uplink`), `core/protocol/adsl_uplink`, the PPS clock and slots in `core/timing`, `adsl::media_access`, the `sx1262` and `l76k` drivers, `core/identity` and `core/dfu`.

## Milestones

Each milestone ends on a check that a person can run.

| # | Milestone | Done when |
|---|---|---|
| 0 | Spike: Zephyr on the T-Beam Supreme | One image keys the SX1262 in the uplink window, locks on PPS and streams over TLS on Wi-Fi at the same time. A Go on the bench decodes 99% of a test pattern of uplink packets while Wi-Fi is busy. MCUboot boots a signed image and swaps to a second one |
| 1 | Board and screen | The board's rails, GNSS and radio come up from `products/skypost`, and the OLED shows the first page with live GNSS and PPS state |
| 2 | Uplink from a test feed | The station uplinks aircraft from a recorded OGN capture, and a Go beside it shows them at the right place and height |
| 3 | Uplink from OGN | Over a flying afternoon, the Go shows the aircraft OGN lists within 10 km of the station, with a median age under 3 s at reception and the station's airtime under 5% |
| 4 | Install from Briefing | A blank board goes from the box to relaying through Briefing alone: install, activation, Wi-Fi and name |
| 5 | Updates over the air | A station on the mast takes a new release and confirms it. It also rolls back from an image built to fail its checks |
| 6 | First site | One station runs two weeks at one airfield. It relays for over 99% of the daylight hours, and the pilots there see the traffic on their Gos |

If milestone 0 fails on Wi-Fi or radio timing under Zephyr, the fallback is ESP-IDF with `core/` and `protocols/` built as a component. That keeps the host tests and splits the platform layer, so decide only on what the spike measures.

## Decisions still open

1. **FLARM traffic in the uplink.** OGN lines carry FLARM positions. FLARM's published protocol licence covers receiving only, for non-commercial use. OGN and OGNbase already put FLARM positions on the internet, but sending them back on air is a further step. Either ask FLARM before milestone 3, or leave FLARM-only aircraft out of the uplink at first.
2. **The product name.** The roadmap's Bridge relays what existing stations receive, and Helio receives for itself and adds ADS-B. This station relays OGN as a whole. It may be Bridge with OGN as its source.
3. **Aircraft the DDB marks as not tracked.** Relay them on air, because the uplink serves collision avoidance, or drop them as the MVP does by default.
4. **The default radius and ceiling.** 30 km and 3,000 m above the station, until the site trial measures better.

## After the MVP

- Receive on M-band with the Go's shared dwell for ADS-L and FLARM, and relay what the mast hears even when the internet is down.
- Upload what the station hears to OGN, once OGN has given the TOCALL, the password and its answer on table 58. Guard against our own uploads coming back on the APRS stream.
- Add Bluetooth updates through Briefing's existing updater.
- Add the Heltec WiFi LoRa 32 V4, with its front-end chip (GC1109 or KCT8103L) and its optional L76K. Its PA gives about 5 dB more uplink, and its LNA helps M-band receive.
- Add solar power with the charge rules of issue #32, which makes the station a Helio.
- Add the weather in the FIS-B uplink: QNH, METAR and TAF.
