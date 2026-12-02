# Releases

CI builds every device image, and which key signs it decides which units it can update over Bluetooth ([`firmware/keys/`](../firmware/keys)):

- a pull request: a key made for the run, so the build is proven and the image updates nothing;
- `main`, or a branch run by hand: the development key, published by [`firmware.yml`](../.github/workflows/firmware.yml) as one pre-release on the Releases page, `dev-<build number>` for `main` (the last three kept) and `dev-<build number>-<branch>` for a branch (its newest kept until its pull request closes);
- a `v*` tag on `main`: the production key, after an approval, into a draft release ([`release.yml`](../.github/workflows/release.yml)). The tag must equal [`firmware/VERSION`](../firmware/VERSION), the one firmware version every product carries. The draft lists every pull request since the last release that touched the firmware under What's new and Nouveautés, for the owner to prune, rewrite for pilots and translate before publishing.
- a `vX.Y.Z-beta.N` tag on `main`, `X.Y.Z` being `firmware/VERSION`: a beta, built and signed like a release but drafted as a pre-release. Briefing offers it only to the units an admin put in the beta on the unit's admin page, and only while it is newer than the latest release. Briefing shows the beta settings to the same units.

## What a release holds

Each release holds every product's images, named `skyblip-<product>-<version or dev tag>`, with the simulator, a `NOTICE.md` that holds the third-party notices and every license text, and a `SHA256SUMS` over all of them. A production release adds `PROTOCOLS.md`, the radio protocol versions each product carries and the specification each implements, and a pre-release puts them in its notes. A product with no sensor hub has no `.full.signed.bin`.

Firmware releases include the browser simulator runtime. Rails discovers releases through separate Turbo Frame requests, so publishing firmware does not redeploy [skyblip.eu](https://skyblip.eu).

## Which unit takes which image

The build number after the `+` is the commit count. A unit on the production key refuses an image older than the one it runs, so it only goes up or installs the same version again. A unit on the development key takes any development image, older ones included. Drag-and-drop of a `.uf2` takes either anywhere.

A `.uf2` built before November 15, 2026 can hang a unit that has installed an update over Bluetooth, in its bootloader with the LED steady. Dropping a current `.uf2` recovers it, because each one now blanks the sector where MCUboot keeps its swap status (`scripts/mkuf2.py`).

Pilots install and update from the browser with Briefing, at [skyblip.eu/install](https://skyblip.eu/install), which reads the same releases.
