# skyBlip

Open-source electronic conspicuity for general aviation: [ADS-L 4 SRD-860](https://www.easa.europa.eu/en/document-library/agency-decisions/ed-decision-2022024r) for aircraft (skyBlip) and ground stations (skyPost).

## What it does

[`docs/behavior.md`](docs/behavior.md) lists the main claims the firmware makes about itself, straight from the host test suite that checks them. It links one page per area of the tree, under [`docs/behavior/`](docs/behavior), with every claim under the test file that checks it. It is generated, so it cannot describe a behavior that stopped being true.

[`docs/adsl-conformance.md`](docs/adsl-conformance.md) lists each clause of ADS-L 4 SRD-860 Issue 2 in the specification's order, with the cases that pass and the reasons for skips. It is the test report the ADS-L declaration of conformity attaches. [`docs/adsb-conformance.md`](docs/adsb-conformance.md) reports the same evidence for the receive-side clauses of RTCA DO-260B draft 4.2 that the Bravo suite reads.

[`docs/tuning.md`](docs/tuning.md) is the other half: every number that behavior is tuned by, with the line of source that justifies it. Also generated, from the constants themselves.

## The hardware

skyBlip runs on the LilyGO T-Echo: a T-Echo Plus, the reference board for the tracker, is a skyBlip Go+, and a plain T-Echo, without the inertial unit, the buzzer and the vibration motor, is a skyBlip Go. skyBlip Bravo is a Seeed SenseCAP MeshTracker X1 that will run skyBlip firmware as a receive-only ADS-B 1090 MHz receiver. The X1 is on sale with Meshtastic, and the Bravo firmware is in development: [skyblip.eu/bravo](https://skyblip.eu/bravo). A Go paired with a Bravo is a skyBlip Tango, and a Go+ paired with a Bravo a Tango+: [skyblip.eu/tango](https://skyblip.eu/tango). The devices after them are on [skyblip.eu/roadmap](https://skyblip.eu/roadmap).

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

## The tree

| Directory | What lives there |
|---|---|
| [`firmware/`](firmware) | the C++ tree: `core/`, `disciplines/`, `ui/`, `ports/`, the Zephyr platform, the host test suite, and the simulator's world |
| [`server/`](server) | [skyblip.eu](https://skyblip.eu), public content and the device tools under `/briefing`, served by Rails on crooz |
| `docs/`, `schemas/`, `scripts/`, `lib/` | the generated behavior and tuning indexes, the conformance reports, the wire schemas, and the build and release tooling and its Ruby logic |

The firmware and the server share a tree so that a change in behavior and the page documenting it can land in one commit. They do not share a build: each has its own workflow, gated on the paths it owns. Firmware releases include the browser simulator runtime. Rails discovers releases through separate Turbo Frame requests, so publishing firmware does not redeploy the server.

A doc's file name is lowercase kebab-case, as `docs/adsl-conformance.md`. Only a file that a tool looks up by name keeps its capitals: `README.md`, `NOTICE.md`, `LICENSE` and `SKILL.md`.

## Building

The host test suite needs nothing but a C++ compiler: `make -C firmware test`. The browser simulator builds with `make -C firmware browser`, which installs the pinned Emscripten on first use (`scripts/emsdk.rb`).

The device image is built off a committed ref, `main` by default, into `builds/`:

```
scripts/build_local.sh                          # skyblip_go
scripts/build_local.sh skyblip_go skyblip_bravo
SKYBLIP_REF=HEAD scripts/build_local.sh skyblip_bravo
```

The first run needs `cmake ninja dtc gperf ruby`, then bootstraps a Zephyr workspace under `~/.cache/skyblip/west` and installs the SDK under `~/.local/opt`.

CI builds it too, and which key signs it decides which units it can update over Bluetooth ([`firmware/keys/`](firmware/keys)):

- a pull request: a key made for the run, so the build is proven and the image updates nothing;
- `main`, or a branch run by hand: the development key, published by [`firmware.yml`](.github/workflows/firmware.yml) as one pre-release on the Releases page, `dev-<build number>` for `main` (the last three kept) and `dev-<build number>-<branch>` for a branch (its newest kept until its pull request closes);
- a `v*` tag on `main`: the production key, after an approval, into a draft release ([`release.yml`](.github/workflows/release.yml)). The tag must equal [`firmware/VERSION`](firmware/VERSION), the one firmware version every product carries. The draft lists every pull request since the last release that touched the firmware under What's new and Nouveautés, for the owner to prune, rewrite for pilots and translate before publishing.

Each release holds every product's images, named `skyblip-<product>-<version or dev tag>`, with the simulator, a `NOTICE.md` that holds the third-party notices and every license text, and a `SHA256SUMS` over all of them. A production release adds `PROTOCOLS.md`, the radio protocol versions each product carries and the specification each implements, and a pre-release puts them in its notes. A product with no sensor hub has no `.full.signed.bin`.

The build number after the `+` is the commit count. A unit on the production key refuses an image older than the one it runs, so it only goes up or installs the same version again. A unit on the development key takes any development image, older ones included. Drag-and-drop of a `.uf2` takes either anywhere. A `.uf2` built before November 15, 2026 can hang a unit that has installed an update over Bluetooth, in its bootloader with the LED steady. Dropping a current `.uf2` recovers it, because each one now blanks the sector where MCUboot keeps its swap status (`scripts/mkuf2.py`).

## Identifiers

Three identifiers name skyBlip to the outside world, and two of them are ours so far.

- **ADS-L address table**: manufacturer page 49, which is AMT entry 58, with manufacturer prefix 0, assigned by the ADS-L registry on 5 October 2026 (ticket #228794). The assignment carries a prefix, so it is the structured scheme of F.2.2 rather than the flat 24-bit space we applied for: the 16 bits below the prefix are ours to fill densely, one per unit. Both are constants in [`firmware/core/settings/address.h`](firmware/core/settings/address.h), and each unit gets its 16 bits at [skyblip.eu/activate](https://skyblip.eu/activate): the server assigns the serial against the unit's FICR id and signs it, and until a unit holds one it neither transmits nor receives ([`firmware/core/identity/`](firmware/core/identity)). The exchange with the registry is logged on [skyblip.eu/ads-l/registry](https://skyblip.eu/ads-l/registry).
- **USB**: Vendor ID 0x1209, Product ID 0x5AFE, granted by [pid.codes](https://pid.codes/1209/5AFE/) on 2 October 2026 ([pull request #1282](https://github.com/pidcodes/pidcodes.github.com/pull/1282)) and set in the X1 bench smoke image, [`firmware/test/twister/meshtracker_x1/prj.conf`](firmware/test/twister/meshtracker_x1/prj.conf). The products run no USB device. The factory bootloader presents its own descriptors, Adafruit's on the T-Echo and Seeed's 2886:0057 on the X1.
- **NMEA manufacturer code**: open. The ADS-L NMEA sentences of [`docs/adsl-nmea-proposal.md`](docs/adsl-nmea-proposal.md), presented on [skyblip.eu/ads-l/nmea](https://skyblip.eu/ads-l/nmea), are written under `DSL`, a code we propose ADS-L's governing body holds, so the sentences belong to the specification rather than to one implementer. `ADS` is taken by a standard NMEA sentence.

## Before you ship a copy

Some of what this tree compiles in names skyBlip and nobody else. A product built from `firmware/` replaces each of these with its own before a unit leaves the bench:

| Identity | Where | What a copy does |
|---|---|---|
| ADS-L address table 58 and manufacturer prefix 0 | `firmware/core/settings/address.h` (`kSkyblipAddressMappingTable`, `kSkyblipManufacturerPrefix`) | applies to the ADS-L registry (`registry@ads-l.aero`) for its own: the registry assigned these to skyBlip, ticket #228794 ([`firmware/protocols/adsl/`](firmware/protocols/adsl)) |
| USB Product ID 0x5AFE under pid.codes' Vendor ID 0x1209 | `firmware/test/twister/meshtracker_x1/prj.conf`, the X1 smoke image. The products run no USB device | requests its own PID from pid.codes. No host tool, udev rule or WebSerial filter in this repository matches on it |
| USB manufacturer and product strings `skyBlip`, `skyBlip Bravo` | the same `prj.conf` | names its own product |
| Bluetooth names `skyBlip Go`, `skyBlip Go+`, `skyBlip Bravo`, with the serial behind them | `CONFIG_BT_DEVICE_NAME` in each `prj.conf`, `firmware/products/skyblip_go/product.h`, `firmware/products/skyblip_bravo/name.h`, `firmware/core/identity/` | names its own product, so a companion app does not take it for a skyBlip |
| Bluetooth service and characteristic UUIDs, base `69c21300-0187-4204-a91d-02eb8858b440` | `firmware/hardware/platform/zephyr/skyblip_uuid.h` | draws its own 128-bit base |
| MCUboot signing keys | `firmware/keys/development.pub.pem`, `firmware/keys/production.pub.pem` | signs with keys of its own ([`server/deployment.md`](server/deployment.md#firmware-signing-keys)) |
| MCUboot image vendor name `skyblip.eu` | `CONFIG_MCUBOOT_IMGTOOL_UUID_VID_NAME` in `firmware/products/common/prj.conf` | sets its own domain, from which imgtool derives the image's vendor UUID |
| The skyblip.eu server key, id `8c06724d` | `firmware/keys/server.pub`, compiled in by `firmware/cmake/skyblip.cmake` | runs its own activation server with its own key, or leaves `CONFIG_SKYBLIP_ACTIVATION` off |

## Acknowledgements

skyBlip stands on a decade of open work by the free-flight community. Thanks to the authors of the projects we learned from while building it:

- **Paweł Jałocha**: the ADS-L reference implementation and [nrf52-ogn-tracker](https://github.com/pjalocha/nrf52-ogn-tracker)
- **Linar Yusupov**: [SoftRF](https://github.com/lyusupov/SoftRF)
- **Moshe Braner**: the [SoftRF fork](https://github.com/moshe-braner/SoftRF)
- **John McNelly**, Pants for Birds: [ADSBee](https://github.com/PantsForBirds/adsbee), the open-source ADS-B receiver

## License

The repository is **MIT**: see [`LICENSE`](LICENSE). That covers the firmware, the server, the schemas and the build and release tooling. Any of it may go into another product, open or closed.

A few files in the tree are other people's work under their own terms: Bosch Sensortec's image for the inertial unit, the web fonts and EASA's ADS-L specification. A firmware image is also built from Zephyr, its modules and the toolchain's libraries, and the simulator's WASM from Emscripten's runtime. [`NOTICE.md`](NOTICE.md) lists each one with its license, and every release ships it beside the image.

## Trademark

"skyBlip" and "skyPost", the wordmark and the airship mark are trademarks of François Catuhe. The licenses above grant copyright permissions, not trademark ones: a fork may say it is compatible with skyBlip or derived from it, and may not use the names or the marks to name its own product or to suggest endorsement.

Copyright (C) 2026 François Catuhe
