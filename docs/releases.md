# Releases

CI builds every device image, and which key signs it decides which units it can update over Bluetooth ([`firmware/keys/`](../firmware/keys)):

- a pull request: a key made for the run, so the build is proven and the image updates nothing;
- `main`, or a branch run by hand: the development key, published by [`firmware.yml`](../.github/workflows/firmware.yml) as one pre-release on the Releases page, `dev-<build number>` for `main` (the last three kept) and `dev-<build number>-<branch>` for a branch (its newest kept until its pull request closes);
- a `v*` tag on `main`: the production key, after an approval, into a draft release ([`release.yml`](../.github/workflows/release.yml)). The tag must equal [`firmware/VERSION`](../firmware/VERSION), the one firmware version every product carries. The draft lists every pull request since the last release that touched the firmware under What's new, Nouveautés, Neuigkeiten, Novità, Novedades, Nyheter, Nieuws and Nowości, split into `### skyBlip` and `### skyPost` subsections, for the owner to prune, rewrite for pilots and translate before publishing. Briefing shows each device only its group's subsection (`skyBlip` for Go and Bravo, `skyPost` for skyPost) in the pilot's language, falling back to What's new when a subsection is empty.
- a `vX.Y.Z-beta.N` tag on `main`, `X.Y.Z` being `firmware/VERSION`: a beta, built and signed like a release but drafted as a pre-release. Briefing offers it to the units whose pilot chose the Beta channel, while it is newer than the latest release.

Every release is titled `skyBlip <track> <version>+<build>`, with no track word for a release: `skyBlip 0.8.2+3014`, `skyBlip beta 0.8.3+3246`, `skyBlip dev 0.8.3+3315`. The build is what a unit reports over Bluetooth, so Briefing tells a running beta from a release by it. Briefing shows a release without its build, `v0.8.2`, and a beta or a development build with it.

## What a release holds

Each release holds every product's images, named `skyblip-<product>-<version or dev tag>`, with the simulator, a `NOTICE.md` that holds the third-party notices and every license text, and a `SHA256SUMS` over all of them. A production release adds `PROTOCOLS.md`, the radio protocol versions each product carries and the specification each implements, and a pre-release puts them in its notes. A product with no sensor hub has no `.full.signed.bin`.

Firmware releases include the browser simulator runtime. Rails discovers releases through separate Turbo Frame requests, so publishing firmware does not redeploy [skyblip.eu](https://skyblip.eu).

## Channels

A pilot chooses a channel on the device's Channel page in Briefing, one link down from its Firmware page: Release, Beta or Development. The unit keeps the choice and its time in its own storage record, so every browser sees it, and a Back to defaults leaves it. On firmware that cannot hold it, the browser keeps the choice and writes it to the unit once its firmware can, unless a newer choice is there already. A unit nobody chose for follows the track it runs. The Release channel offers releases, the Beta channel the newest of betas and releases, the Development channel the builds of `main`. Branch builds stay under Other image.

Development builds need the development bootloader, which only a development `.uf2` writes, over USB. Briefing says so and links to the setup page with the newest development `.uf2` chosen. The development bootloader then takes every channel over Bluetooth. A beta or a release refuses older images whatever the bootloader, so on the development bootloader Briefing reaches an older release through the newest development build, which takes anything. On the production bootloader it says the unit waits for the next release, or offers the release `.uf2` over USB. The rules are modelled in [`server/test/tla/FirmwareChannel.tla`](../server/test/tla/FirmwareChannel.tla).

The server records the track and the bootloader on each firmware row of a unit, from the newest read of the row by the browser's clock, whatever order the reads arrive in. A read that comes just before the unit signs its version still names the row the signature opened, and a read older than the row's newest read opens no row. The rules are modelled in [`server/test/tla/FirmwareStretch.tla`](../server/test/tla/FirmwareStretch.tla).

## Which unit takes which image

The build number after the `+` is the commit count. A unit on the production key refuses an image older than the one it runs, so it only goes up or installs the same version again. A unit on the development key takes any development image, older ones included. Drag-and-drop of a `.uf2` takes either anywhere.

A `.uf2` built before November 15, 2026 can hang a unit that has installed an update over Bluetooth, in its bootloader with the LED steady. Dropping a current `.uf2` recovers it, because each one now blanks the sector where MCUboot keeps its swap status (`scripts/mkuf2.py`).

Pilots install and update from the browser with Briefing, at [skyblip.eu/install](https://skyblip.eu/install), which reads the same releases.
