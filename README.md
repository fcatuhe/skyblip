<p align="center">
  <a href="https://skyblip.eu"><img src="server/content_images/share/tango.jpg" width="640" alt="skyBlip Tango: a LilyGO T-Echo running skyBlip Go beside a SenseCAP MeshTracker X1 running skyBlip Bravo, receiving ADS-B, ADS-L and FLARM"></a>
</p>

# skyBlip

**Nearby traffic, in your pocket.**

skyBlip is open-source firmware that shows nearby aircraft on a pocket screen or in your navigation app. With a skyBlip Go, you can also broadcast your position to pilots with compatible receivers. You pay only for the hardware (from EUR 68 for a Go), with free software and updates and no subscription.

[Website](https://skyblip.eu) · [Try the simulator](https://skyblip.eu/try) · [Buy](https://skyblip.eu/buy) · [Install](https://skyblip.eu/install) · [Guides](https://skyblip.eu/guides) · [Articles](https://skyblip.eu/articles)

[![Latest firmware](https://img.shields.io/github/v/release/fcatuhe/skyblip?label=firmware)](https://github.com/fcatuhe/skyblip/releases/latest) [![firmware CI](https://github.com/fcatuhe/skyblip/actions/workflows/firmware.yml/badge.svg?branch=main)](https://github.com/fcatuhe/skyblip/actions/workflows/firmware.yml) [![server CI](https://github.com/fcatuhe/skyblip/actions/workflows/server.yml/badge.svg?branch=main)](https://github.com/fcatuhe/skyblip/actions/workflows/server.yml) [![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

## Choose your device

What you see depends on what the other aircraft transmits. These are the three kinds of signals skyBlip can receive:

- [ADS-L](https://skyblip.eu/articles/why-ads-l) is a low-power radio standard for sharing aircraft positions, backed by the European Union Aviation Safety Agency.
- **FLARM** is a traffic warning system common in gliders and tow planes.
- **ADS-B** is the system many aircraft transponders use to broadcast their position.

| Device | What it does | Hardware | Guide price |
|---|---|---|---|
| [Go](https://skyblip.eu/go) | Broadcasts your position in ADS-L and shows ADS-L and FLARM traffic on its own e-paper screen. | LilyGO T-Echo | From EUR 68 |
| [Go+](https://skyblip.eu/buy) | Does what Go does and adds sound and vibration to its alerts, plus a sensor that measures g-forces. | LilyGO T-Echo Plus | From EUR 96 |
| [Bravo](https://skyblip.eu/bravo) | Sends ADS-B traffic to a navigation app over Bluetooth. It has no screen and sounds and vibrates on an alert. | Seeed SenseCAP MeshTracker X1 | EUR 52.15 or USD 55.95 from Seeed Studio, delivered to France |
| [Tango](https://skyblip.eu/tango) | Pairs a Go or Go+ with a Bravo to show ADS-L, FLARM and ADS-B on one screen. | T-Echo or T-Echo Plus and a MeshTracker X1 | Go or Go+ price plus EUR 52.15 |

For Go or Go+, choose the [868 MHz model with a BME280 barometer](https://skyblip.eu/buy). Go receives FLARM but does not transmit it or replace your FLARM.

Bravo receives ADS-B directly at 1090 MHz. It detects Mode S transponders too, but Mode S alone gives no position. Bravo does not receive ADS-L or FLARM or transmit your position.

[Check who can see your Go](https://skyblip.eu/articles/who-sees-ads-l) or [compare skyBlip with other traffic systems](https://skyblip.eu/compare).

## What a Go does in flight

<img align="right" width="160" src="server/content_images/pages/skyblip-go/radar.png" alt="Go radar with your aircraft in the centre and three nearby aircraft marked above, below and at your level">

- **Shows where to look.** Your track points up. Each symbol shows whether traffic is above, level with you or below. Its line shows where it will be in a minute if it holds its track.
- **Flashes on the side of the traffic.** When traffic is within 3 km horizontally and 300 m vertically, the quarter of the screen facing it flashes.
- **Broadcasts your position every second.** ADS-L works directly between aircraft, with no mobile network.
- **Shares the same traffic over Bluetooth.** See it in SDVFR Next, SkyDemon, EasyVFR and [other compatible apps](https://skyblip.eu/navigation-apps).

<br clear="right">

[See all Go features](https://skyblip.eu/go).

## Get started

1. [Try the radar in your browser](https://skyblip.eu/try). Switch between Go and Tango to see what Bravo adds.
2. [Get the hardware](https://skyblip.eu/buy). Check the model and sellers for your country.
3. [Install the firmware](https://skyblip.eu/install). Plug in a USB-C data cable and open Briefing, the browser installer, in Chrome or Edge on a computer. A new Go activates without an account.
4. [Fly with it](https://skyblip.eu/guides). Follow the first steps for your device before you take off.

skyBlip builds on community work. Start [inside the repository](#inside-the-repository) to find the code and build instructions.

**Keep looking outside.** skyBlip is an uncertified aid to visual lookout. Air traffic control radar does not show ADS-L. skyBlip does not replace a required transponder.

> Safety isn't a premium feature. Our safety features for recreational flying and air sports stay open source and free.

[Read the pledge](https://skyblip.eu/about#pledge).

## Inside the repository

| Directory | What lives there |
|---|---|
| [`firmware/`](firmware) | the C++ tree: `core/`, `disciplines/`, `ui/`, `ports/`, the Zephyr platform, the host test suite, and the simulator's world |
| [`server/`](server) | [skyblip.eu](https://skyblip.eu), public content and the device tools under `/briefing`, served by Rails ([`server/README.md`](server/README.md)) |
| [`docs/`](docs) | the generated behavior and tuning indexes, the conformance reports and the [release process](docs/releases.md) |
| `schemas/`, `scripts/`, `lib/` | the wire schemas, and the build and release tooling and its Ruby logic |

The firmware and the server share a tree so that a change in behavior and the page documenting it can land in one commit. They do not share a build: each has its own workflow, gated on the paths it owns.

A doc's file name is lowercase kebab-case, as `docs/adsl-conformance.md`. Only a file that a tool looks up by name keeps its capitals: `README.md`, `NOTICE.md`, `LICENSE` and `SKILL.md`.

### What the firmware claims, with the tests that prove it

- [`docs/behavior.md`](docs/behavior.md) lists the main claims the firmware makes about itself, straight from the host test suite that checks them. It links one page per area of the tree, under [`docs/behavior/`](docs/behavior), with every claim under the test file that checks it. It is generated, so it cannot describe a behavior that stopped being true.
- [`docs/adsl-conformance.md`](docs/adsl-conformance.md) lists each clause of ADS-L 4 SRD-860 Issue 2 in the specification's order, with the cases that pass and the reasons for skips. It is the test report the ADS-L declaration of conformity attaches ([skyblip.eu/ads-l/conformity](https://skyblip.eu/ads-l/conformity)). [`docs/adsb-conformance.md`](docs/adsb-conformance.md) reports the same evidence for the receive-side clauses of RTCA DO-260B draft 4.2 that the Bravo suite reads.
- [`docs/tuning.md`](docs/tuning.md) lists every number that behavior is tuned by, with the line of source that justifies it. It is generated too, from the constants themselves.
- [`docs/navigation-apps.md`](docs/navigation-apps.md) records what each navigation app's maker says about reading traffic over Bluetooth, and what we and pilots saw in each app. It is the evidence behind [skyblip.eu/navigation-apps](https://skyblip.eu/navigation-apps).

### Building

The host test suite needs nothing but a C++ compiler: `make -C firmware test`. The browser simulator builds with `make -C firmware browser`, which installs the pinned Emscripten on first use (`scripts/emsdk.rb`).

The device image is built off a committed ref, `main` by default, into `builds/`:

```sh
scripts/build_local.sh                          # skyblip_go
scripts/build_local.sh skyblip_go skyblip_bravo
SKYBLIP_REF=HEAD scripts/build_local.sh skyblip_bravo
```

The first run needs `cmake ninja dtc gperf ruby`, then bootstraps a Zephyr workspace under `~/.cache/skyblip/west` and installs the SDK under `~/.local/opt`.

CI builds every image too, signs it with a key that decides which units it can update, and publishes it on the Releases page. [`docs/releases.md`](docs/releases.md) explains the keys, what each release holds and which unit takes which image.

### The reference hardware

<img align="right" width="122" alt="skyBlip Go+: white T-Echo Plus with its antenna, skyBlip shown on the e-paper screen" src="https://github.com/fcatuhe/skyblip/raw/4f44ff307a161aadb9ce767cb732e3f13576e5b1/readme/01-skyblip-go-techo.jpg">

| | T-Echo Plus (skyBlip Go+) |
|---|---|
| **Processor** | Nordic nRF52840, Cortex-M4F, 64 MHz |
| **GNSS** | Quectel L76K, PPS |
| **868 MHz radio** | Semtech SX1262 |
| **Barometer** | Bosch BME280 |
| **Inertial unit** | Bosch BHI260AP |
| **Display** | 1.54" e-paper, 200x200 |
| **Audible alarms** | buzzer + vibration motor |
| **Bluetooth** | BLE 5.0, 3 connections, no pairing |
| **USB** | USB-C |
| **Battery** | 2400 mAh Li-ion |

<br clear="right">

A plain T-Echo, without the inertial unit, the buzzer and the vibration motor, is a skyBlip Go. Bravo runs on the Seeed SenseCAP MeshTracker X1 ([skyblip.eu/bravo](https://skyblip.eu/bravo)). The devices after them, a panel unit and the skyPost ground stations, are on [skyblip.eu/roadmap](https://skyblip.eu/roadmap).

## Identifiers

Three identifiers name skyBlip to the outside world, and two of them are ours so far.

- **ADS-L address table**: manufacturer page 49, which is AMT entry 58, with manufacturer prefix 0, assigned by the ADS-L registry on 5 October 2026 (ticket #228794). The assignment carries a prefix, so it is the structured scheme of F.2.2 rather than the flat 24-bit space we applied for: the 16 bits below the prefix are ours to fill densely, one per unit. Both are constants in [`firmware/core/settings/address.h`](firmware/core/settings/address.h), and each unit gets its 16 bits at [skyblip.eu/activate](https://skyblip.eu/activate): the server assigns the serial against the unit's FICR id and signs it, and until a unit holds one it neither transmits nor receives ([`firmware/core/identity/`](firmware/core/identity)). The exchange with the registry is logged on [skyblip.eu/ads-l/registry](https://skyblip.eu/ads-l/registry).
- **USB**: Vendor ID 0x1209, Product ID 0x5AFE, granted by [pid.codes](https://pid.codes/1209/5AFE/) on 2 October 2026 ([pull request #1282](https://github.com/pidcodes/pidcodes.github.com/pull/1282)). Both `skyblip_go` and `skyblip_bravo` expose USB CDC ACM with `0x1209:0x5AFE` in [`firmware/hardware/platform/zephyr/usb_link.cpp`](firmware/hardware/platform/zephyr/usb_link.cpp), and the X1 bench smoke image sets the same pair in [`firmware/test/twister/meshtracker_x1/prj.conf`](firmware/test/twister/meshtracker_x1/prj.conf). The factory bootloader presents its own descriptors, Adafruit's on the T-Echo and Seeed's 2886:0057 on the X1.
- **NMEA manufacturer code**: open. The ADS-L NMEA sentences of [`docs/adsl-nmea-proposal.md`](docs/adsl-nmea-proposal.md), presented on [skyblip.eu/ads-l/nmea](https://skyblip.eu/ads-l/nmea), are written under `DSL`, a code we propose ADS-L's governing body holds, so the sentences belong to the specification rather than to one implementer. `ADS` is taken by a standard NMEA sentence.

## Before you ship a copy

Some of what this tree compiles in names skyBlip and nobody else. A product built from `firmware/` replaces each of these with its own before a unit leaves the bench:

| Identity | Where | What a copy does |
|---|---|---|
| ADS-L address table 58 and manufacturer prefix 0 | `firmware/core/settings/address.h` (`kSkyblipAddressMappingTable`, `kSkyblipManufacturerPrefix`) | applies to the ADS-L registry (`registry@ads-l.aero`) for its own: the registry assigned these to skyBlip, ticket #228794 ([`firmware/protocols/adsl/`](firmware/protocols/adsl)) |
| USB Product ID 0x5AFE under pid.codes' Vendor ID 0x1209 | `firmware/hardware/platform/zephyr/usb_link.cpp` (both `skyblip_go` and `skyblip_bravo`) and `firmware/test/twister/meshtracker_x1/prj.conf` | requests its own PID from pid.codes |
| USB manufacturer and product strings `skyBlip`, `skyBlip Go`, `skyBlip Bravo` | `firmware/hardware/platform/zephyr/usb_link.cpp`, `CONFIG_BT_DEVICE_NAME` in each `prj.conf`, and `firmware/test/twister/meshtracker_x1/prj.conf` | names its own product |
| Bluetooth names `skyBlip Go`, `skyBlip Go+`, `skyBlip Bravo`, with the serial behind them | `CONFIG_BT_DEVICE_NAME` in each `prj.conf`, `firmware/products/skyblip_go/product.h`, `firmware/products/skyblip_bravo/name.h`, `firmware/core/identity/` | names its own product, so a companion app does not take it for a skyBlip |
| Bluetooth service and characteristic UUIDs, base `69c21300-0187-4204-a91d-02eb8858b440` | `firmware/hardware/platform/zephyr/skyblip_uuid.h` | draws its own 128-bit base |
| MCUboot signing keys | `firmware/keys/development.pub.pem`, `firmware/keys/production.pub.pem` | signs with keys of its own ([`server/deployment.md`](server/deployment.md#firmware-signing-keys)) |
| MCUboot image vendor name `skyblip.eu` | `CONFIG_MCUBOOT_IMGTOOL_UUID_VID_NAME` in `firmware/products/common/prj.conf` | sets its own domain, from which imgtool derives the image's vendor UUID |
| The skyblip.eu server key, id `8c06724d` | `firmware/keys/server.pub`, compiled in by `firmware/cmake/skyblip.cmake` | runs its own activation server with its own key, or leaves `CONFIG_SKYBLIP_ACTIVATION` off |

The [MIT license article](https://skyblip.eu/articles/mit-license) explains why the code is free to reuse and the names are not.

## Acknowledgements

skyBlip stands on a decade of open work by the free-flight community. Thanks to the authors of the projects we learned from while building it:

- **Paweł Jałocha**: the ADS-L reference implementation and [nrf52-ogn-tracker](https://github.com/pjalocha/nrf52-ogn-tracker)
- **Linar Yusupov**: [SoftRF](https://github.com/lyusupov/SoftRF)
- **Moshe Braner**: the [SoftRF fork](https://github.com/moshe-braner/SoftRF)
- **Perry Casson**: [cb-tfc](https://github.com/perryc/cb-tfc), and his work on the MeshTracker X1 to receive ADS-B positions
- **John McNelly**, Pants for Birds: [ADSBee](https://github.com/PantsForBirds/adsbee), the open-source ADS-B receiver

## License

The repository is **MIT**: see [`LICENSE`](LICENSE). That covers the firmware, the server, the schemas and the build and release tooling. Any of it may go into another product, open or closed.

A few files in the tree are other people's work under their own terms: Bosch Sensortec's image for the inertial unit, the web fonts and EASA's ADS-L specification. A firmware image is also built from Zephyr, its modules and the toolchain's libraries, and the simulator's WASM from Emscripten's runtime. [`NOTICE.md`](NOTICE.md) lists each one with its license, and every release ships it beside the image.

## Trademark

"skyBlip" and "skyPost", the wordmark and the airship mark are trademarks of François Catuhe. The licenses above grant copyright permissions, not trademark ones: a fork may say it is compatible with skyBlip or derived from it, and may not use the names or the marks to name its own product or to suggest endorsement.

Copyright (C) 2026 François Catuhe
