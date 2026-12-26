# skyPost Deck: the plan for its first version

skyPost Deck is a ground station that stands indoors and runs on mains power, with its lithium cell as a backup. It runs on a LilyGO T-Beam Supreme or on a Heltec WiFi LoRa 32 V4.3 R2 with its Expansion Kit. skyPost Helio, the weatherproof solar station for a mast, comes later on the same base. The Deck takes the aircraft the Open Glider Network (OGN) knows within about 30 km of an airfield and sends them to the skyBlip Go units in range, in the ADS-L Traffic Uplink. The owner installs it from Briefing in a browser and reads its state on its own screen. It updates itself over Wi-Fi, so nobody has to fetch it to update it.

The code, the product name in the build and the station's own name keep `skypost` and `post-00xxxx`, which both stations share.

This page is the plan for the Deck's minimum viable product (MVP): what it does, what it leaves for later, how it is built and how we will know it works.

## The story

A pilot flies with a Go near an airfield that has a skyPost Deck in its clubhouse. Their Go shows the gliders, tow planes, paragliders and transponder aircraft that OGN sees around the field, including those the Go cannot hear for itself: ADS-B, FANET, SafeSky, PilotAware, and FLARM beyond direct range.

The club member who sets the station up does it in four steps:

1. Plug the board into a computer and open the skyPost section of Briefing in Chrome or Edge.
2. Give it the club's Wi-Fi and a station name in the same page.
3. Stand it upright where its GNSS antenna sees the sky, connect the 868 MHz antenna and plug in its power supply.
4. Leave it. Its screen says whether it is relaying, and why not when it is not.

## What the MVP does

- Reads the OGN aircraft in a circle around the station straight from OGN's APRS servers. No other server sits in the path.
- Reads adsb.fi's transponder aircraft in the same circle, instead of OGN or beside it, when the owner turns that feed on. It is off by default.
- Leaves out the aircraft whose owners chose not to be tracked, from a list skyblip.eu refreshes every day.
- Relays every aircraft its feeds send it, FLARM included.
- Turns each aircraft into an ADS-L Traffic Uplink record. It moves the position on to the moment the record is sent, converts the altitude to the WGS-84 ellipsoid and drops anything older than 10 s.
- Sends up to 10 aircraft per packet, a few packets each second, in the uplink window from 210 to 435 ms after each UTC second, on 869.525 MHz.
- Takes its timing from the L76K's pulse per second (PPS). Without a PPS lock it does not transmit.
- Charges and guards its unprotected cell, keeps relaying from the cell when the mains fail, and powers off cleanly before the cell is flat.
- Installs from Briefing over USB, and manages settings, activation and local firmware updates from Briefing over either USB or Bluetooth.
- Updates itself over Wi-Fi to a signed image, and rolls back if the new image fails its checks.
- Shows its state on its upright screen: power, GNSS, Wi-Fi, the feed, what it relays, its airtime and its update.

The Go needs no change. It has listened in the uplink window since `86ab5ff8`, and `firmware/scenarios/ground_relay.json` already shows uplinked aircraft beside the ones a Go hears for itself.

### Two relay modes

| Mode | Radius | Ceiling above the station | Use |
|---|---|---|---|
| Normal | 30 km | 3,000 m | Every day |
| Wide | 100 km | 10,000 m | Testing when no aircraft fly near the station |

The owner switches modes in Briefing. The OLED shows `WIDE` while that mode is on, so nobody leaves it on by mistake. The airtime budget bounds both modes the same way.

## What the MVP leaves for later

- **Receiving on M-band:** hearing ADS-L and FLARM on 868.2 and 868.4 MHz at the station.
- **Uploading to OGN.** That needs a TOCALL and a password from OGN. OGN also has to say how a skyBlip address in table 58 should appear on its network. Ask now, because the answer takes time.
- **skyPost Helio:** the weatherproof box for a mast, the solar panel, LilyGO's T-Solar kit, and the shunt that holds a cell on a panel at its charge target.
- **Weather in the FIS-B uplink, and ADS-B on a second radio.**

## Hardware

The firmware is one product, `skypost`, built against a board profile. A profile gives the pins, the radio's ceiling, the cell and the size of the upright screen. Two boards have one:

| | LilyGO T-Beam Supreme | Heltec WiFi LoRa 32 V4.3 R2 with the Expansion Kit |
|---|---|---|
| Profile | `boards/lilygo/t_beam_supreme/profile.h` | `boards/heltec/wifi_lora_32_v4/profile.h` |
| Radio | SX1262, at most 22 dBm at its pin | SX1262 with a front-end amplifier, at most 28 dBm, held to 27 dBm ERP |
| Screen | SH1106 OLED, 128 by 64, turned to 64 by 128 | TFT, 240 by 320 upright |
| Power manager | AXP2101 | None. The firmware cannot stop the charger, and the Power page says `No control` |
| Box temperature | The board's BME280 | A BME280 on the kit |
| Cell | 3,000 mAh 18650, flat-top and unprotected | 3,000 mAh |

Both stations also need:

| Part | Choice |
|---|---|
| 868 MHz antenna | A vertical antenna outdoors or at a window, on a short, low-loss cable. No LNA, since the same antenna transmits |
| GNSS antenna | The board's antenna by a window, or an active one with a view of the sky |
| Power | 5 V on USB-C |
| Place | Indoors, standing upright, out of direct sun |

The T-Beam Supreme comes first, and the milestones below are its own. The Heltec has its profile and its host tests. It still needs its pin map, its TFT driver, its amplifier control and its own bench run.

The T-Beam Supreme's pins, as SoftRF's `LilyGO_TBeam_Supreme.h` maps them:

| Function | GPIO |
|---|---|
| SX1262 SPI: NSS, MOSI, SCK, MISO | 10, 11, 12, 13 |
| SX1262 RST, BUSY, DIO1 | 5, 4, 1 |
| L76K UART RX, TX, PPS, wake | 9, 8, 6, 7 |
| AXP2101 I2C SDA, SCL, IRQ | 42, 41, 40 |
| OLED (SH1106) and BME280 I2C SDA, SCL | 17, 18 |
| Button (BOOT) | 0 |

The AXP2101 power manager feeds every part. In SoftRF, ALDO3 powers the LoRa radio, ALDO4 the GNSS and ALDO1 the sensors and the OLED.

## Power and the cell

This section describes the T-Beam Supreme.

The cell has no protection circuit of its own, so the firmware and the AXP2101 are its only protection. Issue #32 lists what a T-Beam Supreme owes its cell, and the MVP delivers all of it:

- **Charge target below 4.2 V.** The station lives on its charger, so it charges to 4.0 V, as OGNbase does on the same chip. It trades runtime for years of cell life. Record the figure and its reasoning when the driver lands.
- **Charge current.** Charge at a moderate current, set in `core/power`, below the AXP2101's 1,024 mA ceiling.
- **A temperature gate that acts.** The board has no thermistor on the cell, and every reference firmware turns off the AXP2101's TS pin. The station therefore reads the board's BME280, which sits in the same box as the cell. It charges only from 5 to 45 C, or within the cell's datasheet window if that is narrower. A stale or missing reading means no charge. `core/power/charging` already turns a temperature into `Ok`, `TooCold` or `TooHot`. The station's product acts on that answer and stops the charger.
- **Running on the cell.** When the mains fail, the station keeps relaying from the cell and shows `BAT` with the charge left. It skips any update while it runs on the cell below half charge.
- **Cutoff.** `core/power/cutoff` walks the cell down through low (3.60 V), critical (3.45 V) and flat (3.20 V). At flat, the station stops transmitting, writes its state and asks the AXP2101 to power off. The AXP2101's own power-off voltage sits below the firmware's, as a second line.
- **Coming back.** When the mains return, the AXP2101 powers the station on. It charges before it boots to full load if the cell is below its low level, and it refuses to start on a cell that is too low with no mains.
- **Measuring.** The station draws power for Wi-Fi, the GNSS and the radio. Measure that draw at milestone 2 and show the hours left on the Power page. Use the AXP2101's fuel gauge if it reads true on this cell, else the voltage curve in `core/power/battery`.

## How a second runs

| Time after the UTC second | Channel | What happens |
|---|---|---|
| 210 to 435 ms, the last full packet keyed by 425 ms | 869.525 MHz, O-band HDR, GMSK at 200 kbit/s | Send the uplink packets, up to 4 a second. Each starts after a clear channel check, with a 10 to 50 ms backoff between packets (ADS-L C.4) |
| the rest | none | The station sends nothing. The MVP does not receive |

The switch to the channel and back takes 3 ms before the window and 7 ms after it. No packet is on air in either.

A full packet of 10 aircraft lasts 9.4 ms on air (`adsl::kUplinkBurstUs`). Four packets a second is 38 ms, or 3.8% of the time. The band from 869.4 to 869.65 MHz allows 10% and 500 mW ERP. `protocols/common/en300220.h` gains the constants for this band, and `timing::AirTime` counts the station's airtime against them. The transmit power is set from the antenna's gain and the cable's loss, so the ERP stays at or below 27 dBm. The SX1262 gives at most +22 dBm at its pin. The Heltec's amplifier could go past the limit, so the same calculation holds it to 27 dBm ERP.

## How an aircraft gets from a feed to a Go

1. **The station reads OGN.** It keeps one read-only connection to `aprs.glidernet.org:14580` (`pass -1`), with the filter `r/<lat>/<lon>/<radius>` for its mode. It resolves the name again on each reconnect and sends a keepalive every 10 minutes.
2. **It parses each line:** address and address type, aircraft type, time, position, altitude, track, speed and climb.
3. **It drops what it must not relay.** That is any aircraft on the not-tracked list, any aircraft above the mode's ceiling and any record older than 10 s.
4. **It keeps the freshest record for each address.**
5. **It picks what to send.** Each second, it takes up to 10 aircraft per packet, nearest first, in turn, so each aircraft is sent every 2 to 3 s.
6. **It moves each position on to the time the packet is sent.** The `HHMMSS` in an OGN line has a resolution of one second. ADS-L G.3 allows a record no older than 10 s and never one from the future. A record is never re-stamped with the time it was received or sent.
7. **It converts the altitude.** The `A=` in an OGN line is height above the geoid, in feet. ADS-L G.1.7 wants height above the WGS-84 ellipsoid, so the station adds the geoid separation from its own GGA.
8. **It encodes the packet** with `protocol::AdslUplink::encode`, with its own table-58 address as the sender.

If no feed that is turned on can be reached, the station stops relaying and says so on its screen.

### The adsb.fi feed

adsb.fi gives the transponder aircraft its volunteers receive, as JSON over HTTPS. The owner chooses OGN, adsb.fi or both. OGN is the default.

- **Asking.** The station asks `opendata.adsb.fi` for `/api/v2/lat/<lat>/lon/<lon>/dist/<nautical miles>` every 5 s, one request at a time. adsb.fi allows one request a second.
- **Age.** The answer gives its own time and how many seconds ago each position was heard. The station works out the age of each fix from both and drops what is older than 10 s.
- **Altitude.** `alt_geom` is already height above the WGS-84 ellipsoid.
- **The same rules.** These aircraft go through the same table as OGN's: the not-tracked list, the ceiling, the freshest record for each address and the airtime budget.
- **Before turning it on at a site.** adsb.fi's documentation calls version 2 of this address deprecated, and version 3 names its fields differently. Move the parser to version 3 first, and check adsb.fi's terms for redistribution.

### The not-tracked list

OGN's data usage rules (glidernet.org/ogn-data-usage) put the data under the ODbL licence. They ask anyone who redistributes it to follow each device's tracking choice in the OGN Device Database (DDB), and a Go that shows an uplinked aircraft is such a redistribution. OGN's servers do not apply that database to the stream. Of its 36,912 devices, 361 are marked not tracked (downloaded 6 December 2026). The station needs only those 361.

1. **skyblip.eu builds the list once a day.** A daily job downloads the DDB from `ddb.glidernet.org` over HTTPS and keeps each device marked not tracked as its address type (FLARM, ICAO or OGN) and its 24-bit address. It signs the list with the server key, dates it and serves it as one small file of about 1.5 KB.
2. **The station fetches it once a day.** It downloads the list after boot and every 24 hours. It checks the server's signature and the date, keeps the list in flash and looks each aircraft up by address type and address before it relays it.
3. **The station never relays without a list.** A new station fetches it before its first packet. When a fetch fails, the station keeps its last list for up to 7 days. After that it stops relaying rather than send aircraft whose owners may have opted out since.
4. **A failed build is never served.** If the DDB download fails or looks wrong, skyblip.eu keeps serving the previous day's list rather than an empty one. That covers an error page, an empty file or a count far from the day before.

The ODbL also asks for credit: name OGN as the source of the relayed traffic on the skyPost pages of skyblip.eu.

## skyPost in Briefing

> Briefing now serves Go, Bravo and skyPost in one shell, superseding the separate navigation, fleet exclusion and installer UI described in this section. See [the unified Briefing plan](unified-briefing-plan.md). Legacy `/briefing/skypost` HTML URLs redirect permanently into Briefing, while the machine endpoints stay in place. The ground-only scope, hardware, power, radio, feeds, activation, signed opt-out list, OGN attribution, OTA updates and rollback sections of this plan remain authoritative.

A station gets its own section of Briefing, apart from everything a pilot uses. Few people will ever set up a station: a club member, an airfield operator, us. The section is easy to reach for them and stays out of every pilot's way.

### Where it lives

- **Path.** The section lives under `/briefing/skypost`, with its own routes in a `skypost` namespace inside `briefing`:
  - `/briefing/skypost` lists the stations this browser has set up.
  - `/briefing/skypost/install` installs a board.
  - `/briefing/skypost/stations/post-00xxxx` shows one station.
- **Entry points.** It has two, both quiet:
  - The last row of the Tools page, under Console, Comparison, Simulator and Ownship, reads "skyPost ground stations: install and look after a station at an airfield".
  - A link sits under skyPost on the roadmap page.
- **Hidden everywhere else.** The section has no entry in the Briefing menu, no button on the home page and no place in the sitemap or `llms.txt`. Briefing's layout already tells search engines not to index it.
- **Apart from the pilot's fleet.** A station never appears in the fleet strip of the Briefing home page, and the home page never offers to set one up. The fleet controller's slugs stay `go-` and `bravo-`.

### Saying it is not a skyBlip

- **The header.** It names skyPost with its own wordmark, not skyBlip, on every page of the section.
- **The first lines.** Every page opens on two lines: "skyPost is a ground station for an airfield. It is not a skyBlip and does not go in an aircraft."
- **The words.** The section talks of a station and its site, never of a device, a flight or a pilot. It uses the existing Briefing styles and palette.
- **A Go plugged in here.** If someone plugs a Go into this section, it names the board and links to the pilot's install. It never offers to put skyPost on it. The pilot's install does the same in reverse when it meets an ESP32-S3.

### The station page

- **State.** It connects over Bluetooth or USB (`ports/link.h`) to read live identity, battery and firmware state. When the station is offline, it shows the last attested firmware version on skyblip.eu.
- **Settings.** The Wi-Fi network and password (write-only), the station name, relay mode (with wide marked as a test) and feed source. Over USB changes apply immediately. Over Bluetooth the station asks for a button press (`CONFIRM` on its screen) within 30 seconds before saving to flash.
- **Activation.** Runs the Ed25519 challenge-response over USB (no button press) or Bluetooth (`activate XXXX skyPost`, button press required) to assign its `post-00xxxx` serial and update its BLE name to `skyPost Deck 00xxxx`.
- **Updates.** Uploads a signed `.bin` image over Bluetooth SMP or USB SMP alongside autonomous Wi-Fi OTA, pausing Wi-Fi downloads while a local upload window is open.
- **List and feed.** The date of its not-tracked list and the state of its OGN feed.

### Installing a board

The ESP32-S3 has its own USB, which Chrome and Edge reach over WebSerial with Espressif's vendor ID, 0x303A. The section installs the station the way Briefing installs a Go, through a different loader:

1. **Detect the board.** `serial.js` opens the port. The skyPost installer recognizes the vendor ID, so the pilot's `installer.js` does not have to.
2. **Write the images.** Briefing resets the chip into its ROM loader and writes the MCUboot bootloader and the signed application. Espressif's `esptool-js` speaks the ROM loader's protocol. Check its upkeep before adding it as an importmap pin, as for any new dependency.
3. **Trust the browser.** Briefing writes the browser's trust record, as `uf2.js` does today for a Go, so this browser may configure the station later.
4. **Activate the station.** On first boot, Briefing activates it over the same port. skyblip.eu assigns its serial in table 58 against the ESP32's eFuse ID and signs it, as it does for a Go against the nRF FICR ID. The station is a unit with product `skypost`. Its slug needs its own prefix, such as `post-00xxxx`, because `Unit` parses `go-00xxxx` today.
5. **Set it up.** Briefing sets the Wi-Fi network and password, the station name and the relay mode. The settings travel as the config messages a Go takes over Bluetooth, through a USB serial link behind `ports/link.h`.
6. **Confirm.** Briefing reads the station's state back, the same lines its OLED shows, reports the install to skyblip.eu as it does for a Go, and opens the station page.

## Updates over the air

The station updates itself over Wi-Fi. Each step reuses the rules that already keep a Go's updates safe.

- **Image slots.** MCUboot, in Espressif's port that Zephyr builds with sysbuild, holds two image slots in the 8 MB of flash. CI signs the skyPost image with the same development and production keys as the Go, and `core/dfu/product_check` refuses an image built for another product.
- **When to check.** The station asks skyblip.eu which image it should run, after each boot and every 6 hours. The answer names the release, the URL of its asset and the SHA-256 from the release's `SHA256SUMS`. The server picks the release from the key the station runs: production units get production releases, and development units get `dev-` builds.
- **When to install.** The station waits until it has relayed nothing for 15 minutes, so it does not go quiet while aircraft are around. It also waits for the mains, or for a cell above half charge. It streams the image into the second slot, checks the hash and reboots into it as a test.
- **Confirming.** The new image confirms itself only after it has reached Wi-Fi, connected to a feed, locked on PPS and brought up its radio, all within 10 minutes of boot. It does not wait for a packet to go out. Updates install when the sky is quiet, so a check that needed a packet would roll back a good image on a night without aircraft. If the checks fail, the watchdog resets the station and MCUboot boots the old image again.
- **Version rules.** A unit on the production key refuses an image older than the one it runs, as a Go does. The station reports each install, or each rollback, to skyblip.eu.
- **Recovery.** If an image cannot reach Wi-Fi at all, the owner plugs the station into Briefing and installs again.

## The upright screen

Both boards stand upright, so the pages are drawn upright. The T-Beam Supreme's SH1106 panel is 128 by 64 pixels, and the station turns it into a page 64 wide by 128 tall. The Heltec's TFT is 240 wide by 320 tall. Both show the same page: up to 13 rows of 10 characters in at most 4 blocks, with a line between blocks. The TFT draws it at three times the size.

The first page always opens on the state that matters most: whether the station is relaying, and if not, why.

```
skyPost
Deck 0012
----------
RELAYING      in a banner
23 in view
----------
USB 100%
3D 11 sat
PPS ok
WiFi -61
Feed ok
----------
18/min
Air 2.1%
```

The second row gives the last four digits of the station's `post-00xxxx` name. The state stands in a banner, light with dark letters. While the wide mode is on, a `WIDE` banner sits over it, whether the station is relaying or not. The third block opens with the power source: `USB` with the cell's charge, or `BAT` with the charge left when the mains have failed.

When the station is not relaying, the banner gives the state and the rows under it give the one reason, by priority:

| Priority | State and reason | Banner | Rows under it |
|---|---|---|---|
| 1 | `OFF battery flat` | `OFF` | `battery`, `flat` |
| 2 | `TX OFF no PPS` | `TX OFF` | `no PPS` |
| 3 | `TX OFF not activated` | `TX OFF` | `not`, `activated` |
| 4 | `TX OFF airtime` | `TX OFF` | `airtime` |
| 5 | `NO FEED no Wi-Fi` | `NO FEED` | `no Wi-Fi` |
| 6 | `NO FEED OGN`, or `NO FEED feed` when adsb.fi is on | `NO FEED` | `OGN` or `feed` |
| 7 | `TX OFF list old` | `TX OFF` | `list old` |
| 8 | `IDLE no aircraft` | `IDLE` | `no`, `aircraft` |

A press on the button moves to the next page:

| Page | What it shows |
|---|---|
| Power | Source and charge, cell voltage, charging or why not (`cold`, `hot`, `no temp`, `full`, `no control`), box temperature, hours left on the cell |
| Network | Wi-Fi network and signal, IP address, the state of each feed, aircraft records per minute, last error |
| Radio | Mode, ERP, power at the pin, packets per second, deferrals after the clear channel check, median record age when sent, sender address |
| Station | Name, firmware version and key, uptime, last reset reason, date of the not-tracked list |
| Update | The version it runs and whether it is confirmed, the version on offer, progress, time since the last check |

The screen dims after 2 minutes and goes dark after 10 minutes, so a station that runs for years does not burn its OLED. A press restores it on the same page. The pages are in `products/skypost/pages/`, built from the station's state. Host tests draw them at both sizes, with the longest values each row can hold, and check the turned OLED pixel by pixel against the panel's model.

## Where the code goes

| Path | What it gets |
|---|---|
| `firmware/boards/lilygo/t_beam_supreme/` | The board profile and the turned OLED. Later the Zephyr board, shared with skyBlip Panel. Start from Zephyr's `heltec_wifi_lora32_v3`, an ESP32-S3 with an SX1262 |
| `firmware/west.yml` | `hal_espressif` in the allowlist, and its Wi-Fi blobs, with an entry in `NOTICE.md` |
| `firmware/hardware/platform/zephyr/` | The ESP32 parts: device ID from the eFuse, reset causes, random numbers, watchdog, flash, Wi-Fi, TCP for OGN and TLS for updates |
| `firmware/boards/heltec/wifi_lora_32_v4/` | The Heltec's board profile |
| `firmware/protocols/adsbfi/` | adsb.fi's JSON answer, parsed into records, with a version and tests |
| `firmware/hardware/parts/axp2101/` | Driver and model: rails, charger target, current and enable, VBUS and cell readings, fuel gauge, power-off voltage, power off |
| `firmware/hardware/parts/sh1106/` | Driver and model for the OLED |
| `firmware/core/power/` | The station's charge rules: target, current, the temperature gate from the BME280, the cutoff ladder for an unprotected cell |
| `firmware/protocols/ogn_aprs/` | The OGN APRS aircraft line, parsed into fields, with a version and tests on captured lines |
| `firmware/protocols/common/en300220.h` | The constants of the band from 869.4 to 869.65 MHz |
| `firmware/core/timing/` | The ground role in the scheduler: transmit in the uplink window, nothing else |
| `firmware/core/uplink/` | The relay modes, the not-tracked list and its age, choosing, pacing, extrapolating and converting altitude, plus the airtime budget |
| `firmware/products/skypost/` | The product: main loop, settings, services for power, the feed, the uplink, the update and the screen |
| `server/` | The daily job and the signed not-tracked list. Also `skypost` units and their slug, activation against an eFuse ID, the image endpoint, and the skyPost section of Briefing under `/briefing/skypost` |
| `.github/workflows/firmware.yml` | Build, sign and publish the skyPost image with the others |

The station reuses these parts unchanged:

- the ADS-L uplink codec and its Reed-Solomon code (`protocols/adsl/uplink`) and `core/protocol/adsl_uplink`;
- the PPS clock and slots in `core/timing`, and `adsl::media_access`;
- `core/power/charging`, `cutoff` and `battery`;
- the `sx1262`, `l76k` and `bme280` drivers;
- `core/identity` and `core/dfu`.

## Milestones

Each milestone ends on a check that a person can run.

| # | Milestone | Done when |
|---|---|---|
| 0 | Spike: Zephyr on the T-Beam Supreme | One image keys the SX1262 in the uplink window, locks on PPS and streams over TLS on Wi-Fi at the same time. A Go on the bench decodes 99% of a test pattern of uplink packets while Wi-Fi is busy. MCUboot boots a signed image and swaps to a second one |
| 1 | Board and screen | The rails, GNSS and radio come up from `products/skypost`, and the OLED shows the first page with live GNSS and PPS state |
| 2 | Power | The cell charges to 4.0 V and stops outside the temperature window. The station relays from the cell when USB is pulled. It powers off at the cutoff and comes back when USB returns. The draw is measured, and the Power page shows the hours left |
| 3 | Uplink from a test feed | The station uplinks aircraft from a recorded OGN capture, and a Go beside it shows them at the right place and height |
| 4 | Uplink from OGN | An aircraft on the not-tracked list never goes on air, and a station whose list is 8 days old stops relaying. Over a flying afternoon, the Go shows the aircraft OGN lists within 10 km, with a median age under 3 s at reception and airtime under 5%. The wide mode shows traffic on a day with none nearby |
| 5 | skyPost in Briefing | Starting from the Tools page, a blank board goes from the box to relaying through the skyPost section alone: install, activation, Wi-Fi, name and mode. The Briefing home page and menu show nothing of it, and a Go plugged into the section is sent back to the pilot's install |
| 6 | Updates over the air | A station in its place takes a new release and confirms it. It also rolls back from an image built to fail its checks |
| 7 | First site | One station runs two weeks at one airfield. It relays for over 99% of the daylight hours and rides through a mains cut, and the pilots there see the traffic on their Gos |

If milestone 0 fails on Wi-Fi or radio timing under Zephyr, the fallback is ESP-IDF with `core/` and `protocols/` built as a component. That keeps the host tests and splits the platform layer, so decide only on what the spike measures.

## Decisions

- **What the station relays:** every aircraft OGN sends, FLARM included, straight from OGN's servers. The owner may add adsb.fi or use it alone.
- **The DDB:** skyblip.eu turns it into a list of the not-tracked addresses every day, and each station fetches that list once a day. The station holds no other database, and skyblip.eu stays out of the live path.
- **The product:** skyPost Deck stands indoors, on mains with the cell as backup. skyPost Helio adds the weatherproof box and the solar panel later, on the same base.
- **The boards:** one firmware, with a profile for each board. A new board adds a profile and its drivers, and the product's code does not change.
- **The relay modes:** normal at 30 km and 3,000 m, and wide at 100 km and 10,000 m for tests.
- **The address:** the station takes its serial from the Go's range, table 58 with prefix 0, as ADS-L F.2.2 asks a manufacturer to fill one range densely.

## After the MVP

- Build skyPost Helio: the weatherproof box, and the T-Solar kit with the shunt that holds the cell at its target on the panel, and sleep at night.
- Receive on M-band with the Go's shared dwell for ADS-L and FLARM, and relay what the station hears even when the internet is down.
- Upload what the station hears to OGN, once OGN has given the TOCALL, the password and its answer on table 58. Guard against our own uploads coming back on the APRS stream.
- Bring up the Heltec WiFi LoRa 32 V4.3 R2: its pin map, its TFT, its front-end chip (GC1109 or KCT8103L) and its optional L76K. Its PA gives about 3 dB more uplink than the T-Beam with the default antenna, and its LNA helps M-band receive.
- Add the weather in the FIS-B uplink: QNH, METAR and TAF.
