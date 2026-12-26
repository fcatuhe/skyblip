# Give every device one Briefing

Briefing should recognize what someone connects and guide them through Install, Connect, Set up and Done. Ship that experience against deployed firmware. In parallel, move the station's companion commands into the shared firmware service. Keep the two factory writers and each product's radio and health requirements.

This plan supersedes the separate navigation, hidden entry points, fleet exclusion and installer instructions in [the skyPost plan](skypost-plan.md#L148). It retains the ground-only use of skyPost, hardware profiles, activation, power and transmission gates, signed opt-out data, OGN attribution and update rollback. Change the tests that require separation. Preserve the tests that protect devices from an incorrect operation.

Keep these machine-endpoint invariants, updating paths together in firmware and server if they move while skyPost is still in development.

- Keep the station OTA manifest endpoint (currently `/briefing/skypost/manifest` and its `.json` form) direct and **less than 1 KB** serialized UTF-8. Enforce fewer than 1,000 bytes in a request test. Send only `product` and `latest` with `production` and `development`. Each available entry carries version including build when known, positive size, SHA-256 and absolute same-origin release URL. Send null for a missing track. Preserve 503 on upstream failure and the five-minute public cache on success. Never truncate an entry or redirect the board to HTML.
- Keep the station opt-out endpoint (currently `/briefing/skypost/not_tracked`) serving the signed SKPN binary with its content type, failure behavior and download semantics. Preserve release asset URLs and range reads. Keep `/briefing/manifest` as the installed web app manifest. Keep machine requests out of visit tracking. See `server/app/controllers/briefing/{manifests_controller.rb:3-19,skypost/manifests_controller.rb:1-14,skypost/not_trackeds_controller.rb:1-14}` and `server/app/models/skypost/not_tracked_list.rb:25-86`.
- Test both track selections through the station parser. The compiled paths and reader live in `firmware/hardware/platform/zephyr/station_network.cpp:29-30,679-737` and `station_network.h:221,253-255`. The reader buffers 2,048 bytes. It returns after parsing the requested entry, so trailing release history alone need not cause failure. A chosen entry outside the prefix will fail. Keep the whole response small by construction. See `firmware/core/dfu/release_manifest.cpp:151-189`.

## The split starts above the shared protocol

The audit applies to commit `9ad8ca01a`. References below identify the implementation to replace or preserve. Paths beginning with `javascript/`, `models/`, `controllers/`, `helpers/` or `views/` are relative to `server/app/`. Firmware paths beginning with `products/`, `hardware/` or `core/` are relative to `firmware/`.

| Boundary | Current behavior and consequence | Evidence |
| --- | --- | --- |
| Navigation | Two layouts choose different brand links, menus, rail, journal, locale vocabulary and PWA controls. The station index lists technical resources instead of remembered stations. Setup sends owners to another page even among the drive instructions. | `server/config/routes.rb:103-139`, `views/layouts/{briefing,skypost}.html.erb:1-34`, `views/briefing/skypost/stations/index.html.erb:9-50`, `views/briefing/setups/show.html.erb:21-75` |
| Connection ownership | Fleet diverts names before probing, disconnects identified stations, drops automatic arrivals and purges storage. The station controller creates a second client per visit and passes a handle through module memory. Home can open an offline row before restore finishes. | `javascript/skyblip/fleet.js:15-95,459-496,752-840,914-935`, `javascript/skyblip/skypost.js:41-103`, `javascript/controllers/{skypost_station_controller.js:38-94,fleet_controller.js:18-25,105-110}` |
| Device identity | Rails knows all three products. Pending Go and Post can both produce `activate-3f2a` while lookup only finds Go. Browser names, activation, handoff and facts assume Go or Bravo. | `models/unit.rb:15-43,99-106`, `models/briefing/handoff.rb:1-23`, `helpers/briefing_helper.rb:2-24`, `javascript/controllers/{activation_controller.js:40-99,briefing/facts.js:10-78}` |
| Completion | Unlock is announced before address readback. A lost station config reply can leave learning pending. Station updates discard the attempt on disconnect and ignore install reports. A failed manifest fetch can be silent. Tango tolerates readback timeout and Setup can display the first opposite product. | `javascript/skyblip/{skypost.js:291-297,316-367,462-474,tango.js:125-153}`, `javascript/controllers/{skypost_station_controller.js:313-321,setup_controller.js:668-680}` |
| Firmware | Go and Bravo share the companion service. The station duplicates dispatch, authorization and upload state. Its screen knows why it cannot relay. Its link sends Ground, power and upload facts. | `products/{skyblip_go/product.h:300-305,skyblip_bravo/product.h:196-201,skypost/services/link.cpp:108-208,281-307,skypost/state.cpp:5-15}` |

## Track 0 closes the immediate defects

Land these narrowly scoped changes with reproducing tests before replacing either client. A source-level race below is a test target until reproduced on the relevant transport.

| Priority | Fix and acceptance condition | Evidence |
| --- | --- | --- |
| P0 | Reject a named-page write unless the live product, address and known hardware identity match. An unassigned station B on station A's page must offer its own Setup. Recheck identity and session after every await, including a file read, hash and download. | `javascript/skyblip/skypost.js:476-491`, `javascript/controllers/skypost_station_controller.js:137-175`, `javascript/skyblip/usb_link.js:87-108` |
| P0 | Stop ESP erases on a generic chip header alone. Validate the board evidence and complete factory artifact below. A selected file opens review. Block cross-product UF2 drive substitutions. Refuse missing SoftDevice metadata as a deliberate compatibility change. | `javascript/controllers/skypost_install_controller.js:15-61`, `javascript/skyblip/{esp_flasher.js:3-4,215-258,installer.js:113-145,uf2.js:30-45}`, `server/test/javascript/test_uf2.mjs:114-131` |
| P0 | Hold exclusive ownership and veto app reloads and navigation from the first destructive action through write verification and re-enumeration. Test a new assets digest, Turbo Back, a language change and another tab. | `javascript/freshness.js:4-32`, `javascript/skyblip/fleet.js:568-598,942-952`, `javascript/skyblip/tab_lease.js:54-107` |
| P0 | Derive the station's production policy and screen label from DFU. Startup applies defaults with `production_key = false`. Restoring settings preserves that false value. The Wi-Fi candidate judge can admit an older build on production before bootloader checks. Local DFU already consults the real downgrade rule. Test both outcomes and the OLED label. | `products/skypost/{main.cpp:55-57,settings.h:35,product.cpp:50-55,97,185,services/update.cpp:89-96,services/link.cpp:364-366,pages/pages.cpp:385}`, `hardware/platform/zephyr/dfu.h:93-96` |
| P0 | Reserve staging before showing the 30-second DFU prompt. Prevent autonomous work from crossing that reservation. Latch cancellation against the requesting peer and close any open window. Resume held replies before draining more requests and reject old connection generations. | `products/skypost/{services/link.h:33-36,services/link.cpp:65-86,186-190,229-244,380,product.cpp:92-98,122-139}`, `core/comms/config.cpp:58-72` |
| P0 | Handle a running Post in `/briefing/setup?channel=development` before calling `disconnect()` or entering the drive flow. The redirect object lacks that method. Explain the fixed channel. Include native ESP ports in Add so a blank T-Beam has a path. | `javascript/controllers/setup_controller.js:120-136`, `javascript/skyblip/{fleet.js:42-55,installer.js:7-35}` |
| Immediate UX | Replace missing `briefing.setup.linux.dialout_note` with shared distribution-specific help. Reset the file input between attempts. Distinguish download, checksum, invalid image, busy port and cancellation. | `views/briefing/skypost/installs/show.html.erb:73-75`, `server/config/locales/briefing.en.yml:330-332`, `javascript/controllers/skypost_install_controller.js:15-61` |

## One shell follows the device

Render every HTML page through `views/layouts/briefing.html.erb`. Keep the same home link, locale, accessibility landmarks, noindex, web app scope, support code and journal. The menu reads **Your devices**, **Add a device**, **Settings**, **Developer tools**, **Install the app** when available, and **skyblip.eu**, in that order. Remove "Activate a new Go" and the station detour in Tools. Translate all strings in every Briefing locale.

| Destination | Behavior |
| --- | --- |
| `/briefing` | Show Your devices. The first visit may open a sole live device under the rules below. |
| `/briefing/setup` | Start Add a device. Accept validated hints for product, installed build, partner, handoff and channel. |
| `/briefing/activate` | Keep this shortcut and existing upstream redirects. Enter Connect with activation intent. Already activated units and Bravo continue to their available actions. |
| `/briefing/devices/:slug` | Accept lowercase hex in `go-00xxxx`, `bravo-xxxx` and `post-00xxxx`. Use the same header and offline shell on nested firmware, firmware/channel, diagnostics, browsers, terminal, screen test and handoff resources. Gate direct routes and commands as well as links. Keep captures airborne-only and the screen test Go-only. |
| `/briefing/skypost`, `/briefing/skypost/install`, `/briefing/skypost/stations/:slug` | Permanently redirect only these HTML routes to Home, Setup with a skyPost hint, and the canonical named device respectively. Preserve validated query intent. Never catch the machine endpoints with a wildcard. |

Use `views/briefing/_rail.html.erb:1-60` for both Home and the rail. Reuse the photos and button callouts from `helpers/devices_helper.rb:25-55` and `views/shared/_device.html.erb`. Keep product names and hardware labels visible without hover. Text and an icon must distinguish connected, waiting, attention and offline states without color.

| Empty Home placement | Photo and label | What the person needs to know |
| --- | --- | --- |
| First row, left | skyBlip Go, LilyGO T-Echo | Shows and shares traffic in your aircraft. Go+ uses the same path. |
| First row, right | skyBlip Bravo, Seeed MeshTracker X1 | Adds ADS-B traffic to a Go. |
| Next row | skyPost Deck, LilyGO T-Beam Supreme | Relays traffic at an airfield. For ground use only. |

Give all three cards the same background, image height and card width. Fit the full relevant silhouette. Stack in the same order on narrow screens. A photo selection supplies a hint to Add. It never authorizes writing. Keep actionable Add controls above the examples.

Populated Home uses compact rows with small thumbnails, the actual connection, last read time and any pending action. Keep paired Bravo nested under its verified Go. Put skyPost below skyBlip. Use **In the aircraft** and **On the ground** only when both groups exist. Leave uppercase styling to CSS. Order live rows first within each group. A station-only owner sees stations immediately. Use the same order and selection in the rail.

Auto-open only on the first committed Home visit, after bounded discovery and the arrival queue settle. Require exactly one row in the whole fleet, a verified live link, no user input, no selected intent, no outstanding attempt and no protected work. Never auto-open from a Turbo preview, a timeout, a remembered offline record, a return to Home or a late arrival. A preview renders inert content and consumes no handoff. When the sole live Go or skyPost has no assigned address, open Setup at **Connect**. Otherwise open the device page.

## Identify hardware before asking for a product

Restore granted runtime serial ports and remembered Bluetooth handles silently where the APIs and lease allow. Never pop a chooser, reset a board or claim an unrelated port on arrival. Queue arrivals during work. Drain every queued entry to a row or a visible explanation when work ends.

**Add a device** offers **It is plugged in** and **It is switched on nearby**. Use one chooser per requested transport. Show only actions that the browser can perform. Use one selection in context through identification, setup and navigation. Changing from ROM to runtime can require a new grant.

If the chooser closes or shows no match, keep **I don't see my device** on the same step. Offer **It is off**, **It is new** and **Another app is using it**. Show power and retry instructions for the first. Send a new board to Install or transfer that step to a compatible computer. For the last, explain how to release the other connection and retry. Android Chrome must offer the new-board path even when a blank board never appears in Bluetooth.

1. For BLE or runtime USB `1209:5afe`, request claim-free `Identity` (39) first. Use product, variant, device ID, Bluetooth tag, version, release and USB capability. Read the address separately from configuration. Treat advertised names and USB IDs as hints. In open Add, identify an unexpected product and continue with it. For a named device, channel change, pairing, installed target or active attempt, block a mismatch and offer the identified device or a retry.
2. Include `239a`, `2886`, native `303a:1001` and runtime USB in the explicit Setup picker. Route known UF2 loaders directly to the drive check. For uncertain application ports, try a short Meshtastic identification at 115200 baud. Deassert DTR and RTS promptly, test driver resets on open and avoid speculative boot commands. Restart recognized nRF boards into DFU only in an explicit install flow. Never send that command to an ESP. Keep unrelated UART bridges out of silent discovery.
3. For ESP, attempt ROM sync after the passive probe. If reset fails, show the BOOT and RST picture, hold BOOT, tap RST and retry. Read chip ID 9, eFuse MAC and JEDEC flash size before erase. The bare ROM has no `SPI_FLASH_RDID` SLIP command. After `SPI_ATTACH`, use `WRITE_REG` and `READ_REG` on SPI1 at `0x60002000` to issue JEDEC RDID (`0x9f`) and read 24 bits. Restore the controller state. Check the register sequence and MAC byte order on the bench. See Espressif's [S3 registers](https://github.com/espressif/esptool/blob/0c7cc45fb2a35a8e3208f2079c146abe46739767/esptool/targets/esp32s3.py#L34-L40) and [flash ID read](https://github.com/espressif/esptool/blob/0c7cc45fb2a35a8e3208f2079c146abe46739767/esptool/loader.py#L1241-L1245). Match the current 8 MiB board profile exactly. Compare the MAC with the expected device when known. Convert six MAC bytes to the zero-padded eight-byte ID and use the final two bytes as the tag. See `hardware/platform/zephyr/{device_id.h:18-25,bluetooth_tag.h:15-21,identity.cpp:25-36}` and `firmware/boards/lilygo/t_beam_supreme/t_beam_supreme_procpu.dts:76-119`.
4. For nRF, read `INFO_UF2.TXT` from the chosen drive. Require matching Board-ID and SoftDevice. T-Echo needs S140 6.1.1 and X1 needs 7.3.0. Give a specific repair explanation for X1 on 6.1.1. Stop on missing, unrecognized or contradictory evidence. Show double RESET for Go or hold the button while plugging in Bravo. Reject a drive that contradicts the preceding probe or a pinned target.
5. Where board evidence is silent, show the actual supported board and ask for confirmation. A supported chip, MAC and capacity cannot prove a particular PCB. A negative probe cannot be overridden by a click. If the person is unsure, stop before erase. A board that can run several products needs a separate explicit product choice. When skyBlip Panel ships on the T-Beam, a T-Beam match alone cannot select Deck. Keep Heltec and Panel out of install choices until supported builds and bench checks exist.

The local Meshtastic mapping in `javascript/skyblip/meshtastic.js:20` covers 7 and 33 for Go and 128 for Bravo. The pinned upstream [HardwareModel enum](https://github.com/meshtastic/protobufs/blob/cd06f0c6657edfa0cf3167a52f573312f7852f45/meshtastic/mesh.proto#L261-L895) assigns **12** to `LILYGO_TBEAM_S3_CORE`, 44 to `HELTEC_WSL_V3`, and 110 and 132 to Heltec V4 variants. Check actual board replies before enabling the T-Beam hint. The current build selects only T-Beam Supreme in `products/skypost/CMakeLists.txt:6`. See also `docs/skypost-plan.md:74,255`.

## Four steps cover factory and already running devices

Keep the same step names, progress, Back behavior, instructions, retry controls and error placement across products. Skip completed steps silently. Never turn a connection failure into an automatic reinstall.

| Step | Common behavior | Product work |
| --- | --- | --- |
| Install | Adopt running firmware. Otherwise identify the board, show target, build and erase scope, ask for approval, write with progress and verify bytes. Record the expected device and build before leaving. | Go and Bravo write a validated UF2. Deck writes a complete confirmed factory image through the ESP ROM. |
| Connect | Probe the running device again. Match product, known full ID, tag when available, expected build and image confirmation. Rebind the existing session only after a match. If full identity was unavailable before install, require explicit selection when candidates collide. | Activate unassigned Go and Post through the shared challenge, register and unlock exchange. Show the real button picture and remaining prompt time only after a pending reply. Read the resulting address before renaming. Bravo skips activation. |
| Set up | Gather only applicable values. Show the changes, wait for the real verdict and read back durable, nonsecret values. If an acknowledgement is lost, read before deciding to retry. | Go gets aircraft type, callsign and address. Standalone Bravo gets its applicable address. For Tango select the exact partner first, configure the Go as the source, then verify both ends before reporting pairing. Ask for the station name and a **2.4 GHz network** on Deck. Explain that it cannot join a 5 GHz-only network. Leave relay, feed and advanced choices on the device page. |
| Done | Say what was verified and link to that device. A copied file, dropped link, successful upload or QR scan alone never reaches Done. | Deck separates saved configuration from relay readiness. Show the reported join error and **Edit Wi-Fi** even when satellite time is missing. On older builds, direct the owner to **NETWORK** on the station for signal and **Last error**. A missing sky view does not block desk setup. |

Check the active browser's capabilities at each step. The six profiles below are feature sets for testing. A browser can move between them as grants, adapter state or flags change. See `javascript/skyblip/readiness.js:18-75` and `javascript/skyblip/transport.js:6-15`. Always pass a real serial handle on a serial-only path.

| Profile and examples | Running device | Go or Bravo factory | Deck factory |
| --- | --- | --- | --- |
| `full`, desktop Chrome or Edge with Bluetooth, Serial and directory picker | Prefer BLE, use USB on failure or a granted cable | Guided UF2 | Guided ROM |
| `usb`, desktop Chromium with adapter absent or Linux Bluetooth disabled | Use runtime USB. Offer Bluetooth repair and handoff for old BLE-only firmware | Guided UF2 | Guided ROM |
| `serial`, Chrome with Web Serial without File System Access | Use runtime USB and any separately detected BLE | By hand on a computer or transfer | Guided ROM without a directory picker |
| `ble`, Android Chrome or iOS Bluefy with usable Web Bluetooth | Use BLE and accept QR. Transfer on persistent small MTU if no cable works | Transfer to computer | Transfer to computer |
| `desktop`, desktop Firefox or Safari without these APIs | Copy the link or scan a QR in a compatible browser | By hand or transfer | Open in Chrome or Edge. Advanced instructions may use a verified factory image and a documented external writer |
| `ios`, iOS Safari without Web Bluetooth or Serial | Copy or share the link. Offer a compatible BLE browser or computer | Transfer to computer | Transfer to computer |

Apply the same fallback ladder everywhere. Explain the specific cause once on the current panel. Give one primary next action and put remaining viable choices behind it. Preserve entered nonsecret values. Retry a reversible read, offer the other working transport, repair the adapter or port, transfer to another browser, then offer the applicable by-hand path. Never repeat a destructive write without approval.

- Keep the chooser help and the retry action visible after cancellation. Distinguish permission denial, an occupied port, a missing Linux permission, another Briefing tab, an unsupported command, timeout, lost link, low power, firmware refusal and failed download. Recheck adapter availability. Offer working USB before phone transfer after any Bluetooth failure, including a busy connection, link loss, empty chooser or small MTU. Keep Bluetooth retry available unless the MTU prevents it. Suppress USB for known BLE-only images. Bound optional requests on older firmware and continue with supported actions.
- For manual UF2, show the matching drive picture and verify the Board-ID and SoftDevice from a selected info file before offering the matching download. Explain how to copy it. A manual copy has no automatic browser trust. Reconnect and verify as usual. The ESP ROM never presents a UF2 drive.
- Extend `models/briefing/handoff.rb:1-23`, both handoff controllers and `javascript/controllers/setup_controller.js:509-561`. Encode validated product, optional hex tag, full expected build, stage and permitted intent for all three products. Keep secrets, trust, raw handles and raw hardware IDs out of URLs. Use a short-lived target reference when a full ID was pinned and must survive transfer. Treat old codes as hints. Recompute capabilities from the build and receiving browser.
- Release the original link and claim before showing an actionable QR. Always offer **Continue here**. Invalidate the code and reacquire the lease on return. Reconnect and verify the identity and build before resuming. For a blank board, repeat identification before writing. Allow the owner to leave without scanning. A scan consumes the code once. The receiver probes anew and verifies identity. A receiver without the right APIs, or with an unusable Bluetooth link and no suitable cable, must itself offer transfer. Expired and conflicting session records cannot lock the next device to the previous install. Resume at the first unmet step and leave unrelated attempts available on their own rows.

## The device page reports only what the device proved

Use one `views/briefing/devices/_page.html.erb:1-31` shell for the main and nested pages. Reuse the header, selected rail row, facts, connection, pending operation, settings, Firmware and diagnostics. Keep `javascript/controllers/unit_controller.js:129-205,257-268` free of product-specific settings and raw prompt payloads. Render sections from device capabilities. Check the same capability again before dispatch.

- Give every known device a single **Connect** button. Prefer Bluetooth, offer working USB on failure and keep a granted live connection. Show the actual transport. Use **Last read** with a timestamp for cached values. Distinguish a server report from an attestation. Remove live words such as "Connected" and "Relaying" immediately on disconnect. Keep Disconnect separate from Forget.
- On Forget, close all associated sessions, remove local facts and grants, call Bluetooth device and serial port `forget()` where supported, and suppress restoration across arrivals and reloads if revocation fails or is unavailable. Use a local suppression record keyed to the device or handle. For anonymous port rebindings, probe without re-adding. Only an explicit Add can undo suppression. Explain how to remove remaining browser permissions. Managing keys stored by firmware is a separate action.
- Show Go's aircraft list and fitted display or sensor controls, Bravo's supported address and alarm controls, and Tango only for eligible airborne pairs. A station has no flight, pairing or aircraft controls. Show network, feeds, relay mode, antenna gain and cable loss as supported. Keep custom feed hosts and ports under advanced settings. Preserve the wide-mode test warning and OGN and ODbL attribution.
- Keep the passphrase write-only. Show "Saved on the station" only with evidence of a saved credential. Offer Replace and an explicit open-network action to clear it. An empty edit leaves the password unchanged. Preserve SSID case and spaces. Serialize the secret only into the local Set frame. Clear the input on completion, disconnect, navigation and before Turbo caching. Exclude it from Rails requests, cache, journal, QR, terminal, glass prompts, screenshots of prompts and support exports. Allowlist cached fields at the source. See `javascript/skyblip/{skypost.js:10-39,settings.js:1-10,74-79,fleet.js:125-149,terminal.js:23-30}` and `products/skypost/settings.cpp:206-224`.
- List every known unmet condition independently. Distinguish local link, saved settings, Wi-Fi join, feed, PPS, airtime, radio health, fresh signed list, quiet sky and actual relay. A server list date describes publication only. The headline in `products/skypost/state.cpp:5-15` checks PPS before Wi-Fi. Indoors it can say "TX OFF no PPS" while the password is wrong. Show both problems with a separate remedy for each. Show **Edit Wi-Fi** beside the reported cause. Never infer a bad password from a timeout. Mark unsupported facts unknown and point to **NETWORK** and **Last error** in `products/skypost/pages/pages.cpp:326-340`. Link raw technical data only from Developer tools.

### A firmware attempt stays attached to its device

Use the same Firmware page for current build, channel, changes, file selection, download, authorization, SMP progress, reboot, reconnect, proof and recovery. Preserve the paired update action where both members and transports qualify. Record both outcomes independently. Show an actionable catalog error instead of implying that the current build is latest.

1. Resolve the product, image kind, bootloader keys, downgrade policy, build and effective channel. Reuse `javascript/skyblip/channel.js:11-71` for pending choice reconciliation, wait, intermediate upgrade and cable cases. Keep the station's effective production or development track read-only until it durably stores a choice and its autonomous updater uses it. Explain automatic Wi-Fi updates. Display the last check only when reported.
2. Before a local Deck update, explain that the trial needs Wi-Fi, a feed, healthy radio and a sky view for PPS within ten minutes. Otherwise the station can roll back. Offer to update later. A quiet sky is sufficient. Factory installation uses an already confirmed image. Never require PPS just to finish a factory install.
3. Bind every download, file read, approval and upload to the intended device ID, operation generation, product and build. Validate asset size, digest, class, key compatibility and version. Keep runtime applications out of factory writers and factory images out of SMP. Show a press only on a device request. Dismiss on approval, refusal, expiry or link loss. After a refused press, **Try again** must reconnect and verify the device in a fresh session before requesting another prompt.
4. Save only sanitized attempt facts such as device ID when known, slug, kind, expected version, stage and start time. Preserve the attempt across navigation, permission changes and restarts. On return say "Update not finished. Connect to check." Never restart the write automatically.
5. Probe again after reboot. Read `update`, `install_report`, identity and running build. Distinguish confirmed target, still proving, autonomous replacement, explicit rollback, refusal, missing evidence and unreachable device. When `install_report` identifies the missing proof, name it after rollback. For example, say "It never got a satellite time signal" only when the evidence supports that cause. Otherwise report the rollback and say the cause is unknown. See `products/skypost/services/update.cpp:53-64`. Do not equate the current 120-second return budget with a station's 600-second proof deadline. Continue showing a pending check when evidence is unavailable. See `javascript/skyblip/update.js:32-35,519-545,800-854` and `products/skypost/services/link.cpp:295-307`.

## Rails and the browser share product and release definitions

Keep `Unit` as the server identity and firmware history. Keep remembered devices local to the browser. Add a `Briefing::Product` description in `server/app/models/briefing/` and serialize its static fields to Briefing. Define the product code, variants, slug prefix, group, photo, board profiles, name hints, installer, activation, pairing, settings family and potential sections. Intersect that definition with live capabilities, successful reads and transport availability. Unknown firmware gets safe, bounded reads. Never infer Go from the absence of a Bravo flag.

Use `activate-go-3f2a` and `activate-post-3f2a` as internal pending keys. Keep `activate-3f2a` as a Go-only legacy alias. Update both Rails lookup and emission, browser parsing, journal validation and reporting together. Treat product and tag as an index, then resolve by full hardware identity. Two Bravos with a colliding tag require explicit disambiguation. Never merge by tag alone. Migrate the local fleet without dropping valid Go, Bravo or Post records. Re-key the same row atomically after matching address readback. See `models/{unit.rb:31-43,99-106,event/journal.rb:4,unit/reporting.rb:9-20}`.

### One catalog supplies every view

Build `Briefing::ReleaseManifest` in the Rails models and expose `GET /briefing/releases.json` through a read-only controller. Group by product and artifact kind before choosing latest releases. A newer release without station assets must leave the last eligible station release visible. Model release, beta and development, localized changes, tag, full build, board, kind, class, key, size, SHA-256, URL and runtime USB support. Keep branch and local images explicit. Validate same-origin release paths. Use a locale-aware cache key and five-minute freshness. Never silently substitute a development image for an unavailable production image.

The three stable releases checked for this review, `v0.8.3` through `v0.8.5`, contain no skyPost artifacts. [dev-3952](https://github.com/fcatuhe/skyblip/releases/tag/dev-3952) includes both `skypost-dev-3952.factory.bin` and `skypost-dev-3952.signed.bin`. When a new Deck has only a compatible development build, show its exact name and ask "Install dev-3952? This station will follow development builds automatically. You cannot change the track in Briefing." Offer **Install dev-3952** and **Wait for a stable build**. Use the actual catalog tag in both places. Require explicit approval before writing. Default to an eligible stable build when available. Keep a running station on its existing track. If the production bootloader has no compatible release, explain why and allow waiting. Never bypass signing or downgrade checks.

During migration render `views/briefing/{_shelf.html.erb,installers/show.html.erb,firmwares/show.html.erb}` from that catalog. Preserve the compact legacy OTA projection separately. Move browser consumers off any factory metadata in the old JSON before removing it. Test response sizes with long URLs and release history. Reference `models/release.rb:48-116,235-261` and `models/skypost/manifest.rb:11-43`.

### Fleet owns links and Installer owns factory writes

Use the shared `Fleet` lifetime across Turbo visits. Remove the station eviction, redirect objects, module-global handoff, separate `SkypostLink`, station connection and installer controllers and alternate layout after parity tests pass. Keep the station settings codec as a product-specific component. Reuse `ActivationExchange`, attestation, common notices, wake lock, journal and support code. Request attestation on eligible activated connections. Bravo's keyless identity does not provide attestation.

Split `Updater` learning into identity, supported capability reads, link facts, product settings and optional SMP. Missing SMP removes update actions without preventing configuration. Gate browser proof, protocols, defaults, reports, diagnostics and browser lists. Queue commands and time out optional replies. Fail closed on missing mandatory evidence. Do not send the airborne sequence wholesale to older stations. See `javascript/skyblip/{update.js:295-331,519-541,activation.js:47-73,145-202,attestation.js:39-46}`.

Make `TabLease` acquire an atomic shared lock before opening a port. Use a setup-wide exclusive lock while the identity or changing USB address is uncertain. Bind the runtime lock to the resolved device. Coordinate idle transfers through BroadcastChannel. In browsers without shared locks, disable speculative takeover and require explicit connection with firmware claim and port-exclusion checks. An unanswered lease request cannot establish ownership. Suppress same-tab and foreign serial watchers through ROM disappearance and runtime verification. If the flash aborts during a write or the USB gap, stop the writer, close its handles and release the lease. Leave the interrupted attempt visible. The next owner must probe the port again. It can still be in ROM. Preserve unrelated arrivals and discard late callbacks from any cancelled connection.

Make `Installer` expose identify, review, write, verify and recover through two writers, `uf2` and `esp_rom`. Keep both independent of the serial console. Veto `skyblip:before-reload` from the first destructive action through write verification and re-enumeration. Intercept app navigation, language switches and Turbo visits, preserve the controller across history restoration, and request a browser unload warning. A browser can still close or crash. Reconcile such interruptions from the pending attempt. **Check again** probes the runtime after a lost return. **Install again** restarts identification and review on the same computer after a pulled cable or aborted write. **Identify again** repeats hardware checks after conflicting evidence. Every recovery path allows transfer and requires fresh approval before another write. See `javascript/{freshness.js:4-32,skyblip/fleet.js:384-404,551-598,942-952,skyblip/tab_lease.js:54-107}`.

## Share the firmware companion service and keep board policy local

Move station handling onto `common::ConfigService` in small extractions. Provide a product trait for supported commands, setting keys, validation, durable storage, approval rules, power and flight admission, status production, update reservation and health proof. Keep the station's event loop and network scheduler. Require identical protocol fixtures for the shared commands on all three products.

| Subsystem | Shared today | Divergence and destination |
| --- | --- | --- |
| Protocol | CBOR frames from `schemas/link.v1.json`, `core/comms/link_registry.h` and `javascript/skyblip/{link.js:8-40,link_registry.js:214-279}` | The station accepts 12 commands in `products/skypost/services/link.cpp:192-208`. Share validation, unsupported replies and dispatch from `products/common/services/config_service.cpp:217-313`. Add capabilities and StationStatus to the schema and regenerate both bindings. Preserve command numbers. |
| BLE and USB | Service `69c21301-0187-4204-a91d-02eb8858b440`, config 02, log 03, optional peer 04, standard SMP and shared runtime USB CDC framing. See `hardware/platform/zephyr/{skyblip_uuid.h:9-17,link_gatt.cpp:21-30,usb_link.cpp:29-34}` and `javascript/skyblip/ble.js:5-16`. | The station ignores non-config frames in its dispatcher. Gate NMEA, log and peer features by actual capability. Keep existing discovery working first. |
| Session | `core/comms/config.h:28-40` supplies claims, session checks and held replies. | Extract `products/common/services/config_link.cpp:48-64` scheduling. Drain disconnects, resume blocked replies, admit only live frames while capacity exists, then publish verdicts. A busy peer cannot take the holder's reply. |
| Identity | Shared challenge and signed identity frames in `core/comms/identity_frames.cpp:36-100`. Go and Deck use address activation. Bravo uses `KeylessIdentity` in `hardware/platform/zephyr/meshtracker_x1.h:102`. | Replace duplicate register, unlock and attest orchestration in `products/skypost/services/{activation.cpp:12-92,link.cpp:383-487}` with shared handlers from `products/common/services/config_identity.cpp:16-156`. Keep nonce, peer, expiry, low-power and in-flight rules. Retain Nordic hardware ID and key storage versus ESP MAC and flash identity partitions. |
| Approval | Common prompt reasons and button interaction | On the ground, an active USB cable validates the requesting wired peer for Set, DFU, Register and Pair across all three products. Keep button approval for destructive commands and airborne states. A USB cable never enrolls a browser into `TrustedBrowsers` and never validates a Bluetooth session: a new browser over Bluetooth always validates with the physical button. Share expiry, cancellation and lockout from `products/common/services/config_prompt.cpp:85-119,207-216`. |
| Settings | Shared command envelope and product-tagged setting keys | Replace raw 266-byte SKPS v2 persistence with a versioned, CRC32-sealed record and prior copy for rollback. Migrate v2 atomically. Keep station validation, synchronous failure recovery and airborne safe-write scheduling. See `products/skypost/{settings.h:21-35,settings.cpp:153-223,services/link.cpp:328-354}`, `core/settings/blob.h` and `products/common/services/config_link_image.cpp:30-41`. |
| Update | SMP, UploadGate, ProductCheck, InstallStore, MCUboot and landing evidence in `hardware/platform/zephyr/{mcumgr_hooks.cpp:42-101,dfu.h:44-96}` | Share admission, window ownership, staged key and approved version checks, swap recording, proof and rollback reporting. Retain product health predicates, Wi-Fi download and scheduling, radio constraints and board-specific swap layouts. |
| Product runtime | Shared link and update ports | Keep Nordic UF2, SoftDevice and offset swaps separate from ESP ROM and move swaps. Preserve GNSS, IMU and fitted display proof for airborne products. Keep station power, upright display, PPS, OGN, adsb.fi, opt-out filter, airtime and watchdog. See `products/{skyblip_go,skyblip_bravo,skypost}/sysbuild.conf:3`, `products/common/services/config_link_image.cpp:49-73` and `docs/behavior/skypost.md:50-116`. |

### Ship live status before replacing the dispatcher

Publish an additive, capability-gated `StationStatus` read and change notification from the same snapshot used by the OLED. Encode compact values for relay reason, power, network, join result and error, feed, GNSS and PPS, radio, list age, aircraft count, update stage and last check. Omit unsupported values. Coalesce changes and prioritize pending command replies. Gate diagnostics, protocol lists, browser management and terminal access individually.

Budget at most **182 bytes of payload** on a 185-byte ATT MTU. The current station uses a 256-byte local buffer and emits two host strings of up to 63 bytes plus a 32-byte SSID, 23-byte name and other keys. That can exceed the payload even with a valid local buffer. Split advanced host settings into separately bounded frames, omit defaults with explicit default semantics, and bound Set as well as Get, Defaults and StationStatus. Test maximum UTF-8 byte lengths. Return `small_mtu` with a cable or handoff path on smaller links. See `core/comms/config.h:18`, `products/skypost/{services/link.h:36,settings.h:24-31,settings.cpp:206-221}` and `core/comms/config.cpp:52-63`.

The current advertising payload uses 25 of 31 bytes. Flags take 3, the NUS UUID field 18 and HM-10 4. The name occupies the scan response. Another 128-bit UUID cannot fit in the remaining 6 bytes. Ship explicit `activate`, `skyBlip` and `skyPost` name filters alongside existing service filters before changing station advertisements. Bench-test old and new clients before dropping any service. See `hardware/platform/zephyr/link_advertising.cpp:19-38` and `javascript/skyblip/ble.js:132-149`.

### Verify the factory image and trust page independently

Validate published size and SHA-256 before any permitted personalization. Both local and downloaded images must pass the same structural checks. Match product, target board layout, version, expected signing key and approved artifact provenance. A local ESP bootloader can replace the root of trust. Require an authenticated known factory digest or an explicitly verified development artifact before programming it. A ROM transfer checksum alone only verifies the transferred bytes.

For a local or downloaded ESP factory image, require `offset === 0` and `bytes.length === 0x320000` before any erase. This is the exact sum of slot start and slot size. The current `0x800000` limit in `javascript/skyblip/esp_flasher.js:4,215-218` permits writes across protected partitions. Reject short and oversize images. Require a valid ESP32-S3 bootloader starting with 0xE9, MCUboot magic 0x96F3B83D at slot zero offset 0x20000, a 0x300000-byte confirmed slot, valid TLV bounds, the 16-byte skyPost image class at TLV 0x75, IMAGE_OK at 24 bytes from the end and the exact trailing magic. Preserve slot 1 at `0x320000`, storage at `0x620000`, identity at `0x630000` and unit key at `0x631000`. Use the layout in `scripts/factory_image.py:12-45`, `javascript/skyblip/image.js:3-22,63` and the T-Beam DTS cited above.

1. Enable the eight-key `TrustedBrowsers` store, proof, list and revocation on capable Deck builds. Never enroll a peer merely because it connected. On an approved factory install, use the public-key record format in `core/comms/{trusted_browsers.h:16-29,install_trust.h:15-23,install_trust.cpp:24-64}`. Preserve the existing UF2 behavior in `javascript/skyblip/installer.js:139-152`.
2. Compute the end of the signed image including TLVs relative to slot zero. Round up to a 4,096-byte boundary. Require `page + 4096 <= slot_bytes - 4096`, a fully erased page and no overlap with any reserved MCUboot metadata for that build. Inject the 77-byte record into the merged image at `0x20000 + page`. Never use the final trailer page at 0x31f000. If the key, safe space or support is missing, skip provisioning and explain the button path.
3. On first boot validate the record and CRC, adopt it, persist the browser list, then mark the write landed. The existing erase operation erases exactly 4,096 bytes at the supplied slot-relative offset. It does not choose the final page. See `core/comms/install_trust.cpp:66-85`, `products/common/services/config_link.cpp:269-294` and `hardware/platform/zephyr/dfu.h:101-118,187`.
4. Before enabling ESP provisioning, compare browser and firmware offsets on the same fixtures, confirm the board's erase geometry and read back the trailer and adjacent pages before and after erase. Interrupt power before persistence and before erase. Verify retry, no repeated enrollment after revocation, successful reboot and subsequent trial rollback. A failed geometry check must leave the feature disabled.

### One owner controls staging through reboot

Share a reservation between autonomous Wi-Fi OTA and local SMP. If Wi-Fi is downloading or verifying, return busy to local DFU. Wait for the autonomous writer to release staging before allowing a retry. Never relabel an in-flight write as paused. Acquire staging atomically before showing `ConfirmDfu`. Reserve for the full 30-second approval interval. Start the upload window only on authorization. On expiry, refusal, cancellation, upload failure or departure close the gate, invalidate stale chunks and release the reservation. Preserve a completed upload until its verdict has been resolved. Never allow a second writer during verification, swap or trial. Bind cancellation to that connection and prevent repeat prompts until a fresh session.

Keep the six-hour check, 15-minute relay idle condition, healthy station, external power or at least half charge and refused-image memory for autonomous OTA. Use the real update power gate at local approval and again immediately before swap. Never substitute permission to write settings. Check the actual staged version, product, trusted key, size and digest on both paths. Preserve the bootloader's final verification. Record the attempt and make rollback diagnosable even if report persistence fails. A confirmed local update and an independent autonomous update must have distinct outcomes.

Retain the 600-second station trial and watchdog rollback. Keep the ten-minute deadline independent of the browser. Confirm on Wi-Fi, feed, PPS and radio without requiring traffic. Enforce activation, fresh verified opt-out list and transmission gates independently. See `products/skypost/services/{update.h:23-44,update.cpp:28-109,156-195,power.h:35-43,link.cpp:490-520}` and `docs/behavior/products.md:88-93,344-352`.

Keep `Command::Recovery` hidden on ESP until bench tests establish that approved reset into ROM works on this board with its watchdog and USB stack. The current platform path writes Nordic UF2 boot magic. Test a separate ESP force-download reset implementation, ROM identification, clean return and manual BOOT plus RST when either reset or detection fails. See `hardware/platform/zephyr/dfu.h:127-140` and `javascript/skyblip/esp_flasher.js:215-265`.

## Five tracks deliver the migration

Ship in increments with old firmware compatibility throughout. Each row gives the acceptance gate for moving on.

| Track | Work and exit condition |
| --- | --- |
| 0. Immediate fixes | Land the hotfix table above. Require a regression test for each bug, including board refusal, wrong target, lockout and production image selection. |
| 1. Contracts and models | Freeze the route and identity grammar, release catalog and compact projection. Define capability and StationStatus frames. Reproduce the TLC results below. Register every `server/test/tla/unified/*.cfg` and expected violation in `scripts/check_tla.rb`. Enforce exact config coverage. Run everystate in PR CI and the full Java TLC replay nightly. Add contract fixtures for old and new firmware before replacing controllers. |
| 2. Briefing | Ship the name filters and shared connections first, then Home, shell, Setup, device sections and updates. Test old firmware with optional commands absent. Switch the three HTML routes and migration together. Keep the compact machine APIs accessible. |
| 3. Firmware in parallel with Track 2 | Pull StationStatus forward. Extract scheduling, claims and identity, then prompts, trusted browsers, settings durability and update ownership. Enable ESP provisioning and Recovery separately after their bench gates. Extend `firmware/test/tla/ConfigSession.tla` for reply backpressure, refusal lockout and the settled ground USB approval rule (wired peer validates ground operations without enrolling `TrustedBrowsers`, while new Bluetooth browsers require physical button validation). Extend `firmware/test/tla/UpdateFlow.tla` for shared staging, busy refusal, the prompt reservation and release on every abort. Require matching traces in the firmware and Briefing models and passing fixtures on all products before removing duplicate handlers. |
| 4. Cleanup | Remove the separate layout, obsolete HTML controllers, redirect objects, special transfer and duplicated release selectors. Replace separation assertions. Verify old URLs, locales, device generations, rollback and the physical matrix below. Leave permanent redirects and machine endpoints intact. |

### Release checks exercise the implementation

Run these checks during implementation. The TLC results below cover the proposed state machines only.

- [ ] From `server/`, run `bin/rails test test/integration/briefing/skypost_test.rb` and `bin/rails test test/system/briefing`. Replace old separation assertions at `server/test/integration/briefing/skypost_test.rb:276-306`. Test empty Home with three pictures and populated Home with one or both groups. Verify sole unactivated auto-open, the offline barrier and explicit Add after Forget. Exercise all routes and direct unsupported resources, noindex, install menu, attribution, compact manifest size, caches, list signature and asset reads.
- [ ] From `server/`, run `node --test test/javascript/test_*.mjs`. Replace the station eviction cases in `test/javascript/test_fleet.mjs:1069-1206`. Preserve the wrong-device and late-close cases in `test_skypost_link.mjs:393-692` and `test/system/briefing/skypost_connect_test.rb:17-107`. Add the negative traces below to the corresponding fleet, tab lease, installer, UF2, ESP, Tango and update suites. Test stable, development-only and incompatible catalogs, including explicit consent and waiting. Test user selection, cancellation, delayed responses, forgotten grants, stale storage, input reuse, secret exclusion and lost acknowledgements.
- [ ] From `firmware/`, run `make test`. Extend `test/products/skypost/{test_skypost_link.cpp,test_skypost_product.cpp,test_skypost_to_go.cpp}` and the common command fixtures. Check registry generation, invalid frames, bounded queues, stale peers, prompt lockout, maximum payloads, wrong keys, power transitions, migrations, rollback and opt-out enforcement. Build production and development images for all three products.
- [ ] On real T-Echo, Go+, X1 and T-Beam Supreme units, cover factory, running, previous firmware, unknown firmware, multiple units and restored grants. Verify chooser names, actual Meshtastic replies, LEDs and button photos, missing or downgraded SoftDevice, wrong drive, foreign TLV, bad trailer, short and oversize images, occupied trust page, MAC byte order, bare ROM SPI1 JEDEC capacity, ROM reset failure, fresh USB grant and trust erase boundaries. Exercise rejection on an unrelated ESP32-S3 without erasing it.
- [ ] Run all six profiles on appropriate desktop and mobile browsers. Include Linux Bluetooth disabled, missing adapter, busy serial port, phone transfer in each direction and a second transfer after a small MTU. Close an empty chooser on Android and transfer a new board to a computer. Try **Continue here** without scanning and forward again from an incompatible receiver. Check USB after ordinary BLE failure. Test Back, language change and deployment refresh during writing and after the last block. Abort with the port present and absent. Race two tabs during enumeration and require a fresh port probe after abort. Check keyboard operation, narrow screens and every locale.
- [ ] Test live settings approval, readback, both Tango partners, forgotten credentials, wrong Wi-Fi password with missing PPS, legacy NETWORK guidance, stale list, no PPS and quiet healthy operation. Exercise local BLE and USB updates against concurrent Wi-Fi, request DFU during an active Wi-Fi write, cancel or expire the prompt, verify staging release, reconnect after a refused press, lose power before swap, switch targets during download, verify an indoor rollback after ten minutes with and without a reported cause and verify a successful outdoor trial. Confirm previous settings and identity survive.

## TLC checked six TLA+ models across 102 configurations

TLC 2.19 checked both positive configurations of each module with deadlock detection enabled. All 12 completed without errors. Each of the 90 negative configurations produced the expected violation. The native everystate checker also reproduced the positive counts and negative properties. All 113 existing server configs passed `ruby scripts/check_tla.rb ~/.cache/tla/everystate server/test/tla`.

| Module | Safety distinct states | Liveness distinct states | Expected counterexamples |
| --- | ---: | ---: | ---: |
| [UnifiedFleetRouting](../server/test/tla/UnifiedFleetRouting.tla) | 2375 | 2375 | 14 |
| [UnifiedSetupFlash](../server/test/tla/UnifiedSetupFlash.tla) | 1923 | 1923 | 22 |
| [UnifiedSetupOnboarding](../server/test/tla/UnifiedSetupOnboarding.tla) | 10704 | 10704 | 19 |
| [UnifiedTabOwnership](../server/test/tla/UnifiedTabOwnership.tla) | 807 | 807 | 9 |
| [UnifiedStationUpdate](../server/test/tla/UnifiedStationUpdate.tla) | 1467 | 1467 | 14 |
| [UnifiedBriefingJourney](../server/test/tla/UnifiedBriefingJourney.tla) | 6950 | 6950 | 12 |

Each row below identifies every property in the positive configs. The short name omits the common `Unified` prefix. Safety uses `Spec` and liveness uses `FairSpec`.

| Module | Invariants | Temporal properties |
| --- | --- | --- |
| FleetRouting | `TypeOK`, `PreviewIsInert`, `NoCrossProductMerge`, `WriteRequiresTarget`, `SoleLiveOnly`, `ForgetHolds`, `LiveWordsNeedALiveLink`, `EveryArrivalIsShown`, `OldFirmwareNeverHangs`, `ReplySlotIsSafe`, `OldEpochIsInert`, `OpenAtRightStep` | `DiscoverySettles`, `EveryArrivalSettles` |
| SetupFlash | `TypeOK`, `NoDeadEnd`, `NoWriteContradictsEvidence`, `SilentBoardNeedsClaim`, `BoardDoesNotChooseProduct`, `NoCrossFlash`, `FactoryIntact`, `TrustSeeded`, `NoSelfInterrupt`, `WrittenIsNotVerified`, `AdoptBeforeInstall`, `SerialCanFlashEsp`, `TrailerSurvives` | `Finishes` |
| SetupOnboarding | `TypeOK`, `NoDeadEnd`, `CableBeforePhone`, `ReleaseBeforeHandoff`, `ResumeRequiresProbe`, `StaleInstallCannotBind`, `SkypostNeverAsksAircraft`, `BravoNeverActivates`, `ActivatedOnlyAfterReadback`, `NoSecretExposure`, `DoneMeansVerified`, `DoneSaysOnlyWhatIsKnown`, `NoRepeatUnlock`, `FailedJoinIsSaid`, `ClosedChooserHasExit`, `CanContinueHere` | `HandoffCompletes`, `OnboardingCompletes` |
| TabOwnership | `TypeOK`, `SingleOwner`, `NoMidFlashHijack`, `NoStolenWork`, `NoMisleadingError`, `CancelledStaysClosed`, `RightPort`, `AbortReleases` | `TabSettles` |
| StationUpdate | `TypeOK`, `OneStagingOwner`, `ProdNeverDowngrades`, `AttemptBoundToTarget`, `TrialNeedsAreSaid`, `PromptShownMeansDeviceAsks`, `CancelClosesWindow`, `NoUnsafeSwap`, `SuccessRequiresConfirmation`, `RefusalLocksPeer`, `PromptReleasesStaging` | `UpdateResolves`, `StationTrialResolves` |
| BriefingJourney | `TypeOK`, `OneBriefing`, `SameDevice`, `NoSilentAbandonment`, `NoDeadEnd`, `DoneMeansVerified`, `OutcomeIsHonest`, `MatchingArtifact`, `StationTrackIsFixed`, `DevNeedsConsent`, `CanContinueHere` | `JourneySettles` |

### The counterexamples isolate each guard

Combine the module name, suffix and `.cfg` to find each negative config. For example, `UnifiedFleetRoutingNoAddress.cfg` reproduces an attempted write to an unassigned station B from named station A. Each suffix names the guard or assumption under test. Parentheses give distinct states at the first violation in this TLC run. Parallel exploration can change those partial counts. An initial-state violation marked `init` produced no distinct-state total. Only positive counts are regression targets.

| Module | Negative suffix and observed count | Violation |
| --- | --- | --- |
| FleetRouting | `NoAddress` (2365) | `WriteRequiresTarget` |
| FleetRouting | `NoNamespace` (1942) | `NoCrossProductMerge` |
| FleetRouting | `NoPreview` (87) | `PreviewIsInert` |
| FleetRouting | `NoQueue` (793), `NoStation` (1387) | `EveryArrivalIsShown` |
| FleetRouting | `NoBarrier` (523) | `SoleLiveOnly` |
| FleetRouting | `NoForget` (1587) | `ForgetHolds` |
| FleetRouting | `NoWords` (1358) | `LiveWordsNeedALiveLink` |
| FleetRouting | `NoTimeout` (777) | `OldFirmwareNeverHangs` |
| FleetRouting | `NoBackpressure` (949) | `ReplySlotIsSafe` |
| FleetRouting | `NoEpoch` (1510) | `OldEpochIsInert` |
| FleetRouting | `NoConnect` (1334) | `OpenAtRightStep` |
| FleetRouting | `NoSettle` (2375) | `DiscoverySettles` |
| FleetRouting | `NoService` (2375) | `EveryArrivalSettles` |
| SetupFlash | `NoSoftDevice` (1212), `NoDriveMatch` (1459), `NoSilicon` (1221) | `NoWriteContradictsEvidence` |
| SetupFlash | `NoClaim` (1265) | `SilentBoardNeedsClaim` |
| SetupFlash | `NoIntent` (1500) | `BoardDoesNotChooseProduct` |
| SetupFlash | `NoAccurateClaim` (1534) | `PhysicalMatch` |
| SetupFlash | `NoClass` (1283) | `NoCrossFlash` |
| SetupFlash | `NoTrailer` (1315), `NoDigest` (1303), `NoLength` (1280) | `FactoryIntact` |
| SetupFlash | `NoVeto` (1293), `NoReturnVeto` (1442) | `NoSelfInterrupt` |
| SetupFlash | `NoTrust` (1161), `NoEmptyPage` (1226) | `TrustSeeded` |
| SetupFlash | `NoReadback` (1301) | `WrittenIsNotVerified` |
| SetupFlash | `NoFallback` (init), `NoGesture` (849), `NoRecovery` (738) | `NoDeadEnd` |
| SetupFlash | `NoOffset` (1118) | `TrailerSurvives` |
| SetupFlash | `NoSerialOnly` (init) | `SerialCanFlashEsp` |
| SetupFlash | `NoAdopt` (1261) | `AdoptBeforeInstall` |
| SetupFlash | `NoReconnect` (1923) | `Finishes` |
| SetupOnboarding | `NoMutual` (5044) | `DoneMeansVerified` |
| SetupOnboarding | `NoReadback` (1062) | `ActivatedOnlyAfterReadback` |
| SetupOnboarding | `NoRelease` (977) | `ReleaseBeforeHandoff` |
| SetupOnboarding | `NoReprobe` (308), `NoContinueProbe` (328) | `ResumeRequiresProbe` |
| SetupOnboarding | `NoStaleGuard` (98) | `StaleInstallCannotBind` |
| SetupOnboarding | `NoPrivacy` (1293) | `NoSecretExposure` |
| SetupOnboarding | `NoFields` (629) | `SkypostNeverAsksAircraft` |
| SetupOnboarding | `NoBravo` (339) | `BravoNeverActivates` |
| SetupOnboarding | `NoWays` (init), `NoForward` (324) | `NoDeadEnd` |
| SetupOnboarding | `NoHealth` (3286) | `DoneSaysOnlyWhatIsKnown` |
| SetupOnboarding | `NoReconcile` (4839) | `NoRepeatUnlock` |
| SetupOnboarding | `NoCable` (431) | `CableBeforePhone` |
| SetupOnboarding | `NoNewBoard` (394) | `ClosedChooserHasExit` |
| SetupOnboarding | `NoContinue` (106) | `CanContinueHere` |
| SetupOnboarding | `NoJoinError` (3405) | `FailedJoinIsSaid` |
| SetupOnboarding | `NoHandoffProgress` (10704) | `HandoffCompletes` |
| SetupOnboarding | `NoReadbackProgress` (10704) | `OnboardingCompletes` |
| TabOwnership | `NoWatcherGuard` (572) | `NoMidFlashHijack` |
| TabOwnership | `NoAtomic` (305), `NoLease` (387) | `SingleOwner` |
| TabOwnership | `NoBusy` (383) | `NoStolenWork` |
| TabOwnership | `NoTimeout` (247) | `NoMisleadingError` |
| TabOwnership | `NoCancel` (408) | `CancelledStaysClosed` |
| TabOwnership | `NoPortProbe` (130) | `RightPort` |
| TabOwnership | `NoAbortRelease` (287) | `AbortReleases` |
| TabOwnership | `NoRetry` (807) | `TabSettles` |
| StationUpdate | `NoProductionKey` (148) | `ProdNeverDowngrades` |
| StationUpdate | `NoReservation` (502), `NoQuiesce` (495) | `OneStagingOwner` |
| StationUpdate | `NoWarning` (112) | `TrialNeedsAreSaid` |
| StationUpdate | `NoTarget` (487) | `AttemptBoundToTarget` |
| StationUpdate | `NoExpiry` (494) | `PromptShownMeansDeviceAsks` |
| StationUpdate | `NoCancel` (627) | `CancelClosesWindow` |
| StationUpdate | `NoPower` (847), `NoImage` (397) | `NoUnsafeSwap` |
| StationUpdate | `NoVerdict` (1088) | `SuccessRequiresConfirmation` |
| StationUpdate | `NoLockout` (791) | `RefusalLocksPeer` |
| StationUpdate | `NoReleaseStaging` (466) | `PromptReleasesStaging` |
| StationUpdate | `NoDeadline` (1467) | `UpdateResolves` |
| StationUpdate | `NoTrialTimer` (1467) | `StationTrialResolves` |
| BriefingJourney | `NoShell` (128) | `OneBriefing` |
| BriefingJourney | `NoTicket` (300) | `SameDevice` |
| BriefingJourney | `NoProof` (620) | `DoneMeansVerified` |
| BriefingJourney | `NoHandoff` (111) | `NoDeadEnd` |
| BriefingJourney | `NoAttempt` (295), `NoNotice` (297) | `NoSilentAbandonment` |
| BriefingJourney | `NoResume` (3848) | `JourneySettles` |
| BriefingJourney | `NoCatalog` (1475) | `MatchingArtifact` |
| BriefingJourney | `NoChannelGate` (2111) | `StationTrackIsFixed` |
| BriefingJourney | `NoDevConsent` (419) | `DevNeedsConsent` |
| BriefingJourney | `NoContinue` (194) | `CanContinueHere` |
| BriefingJourney | `NoVerdict` (3558) | `OutcomeIsHonest` |

Each of the nine temporal properties has a separate negative config. Each such config names exactly one property so the runner can attribute a generic temporal violation. The mutations remove progress guarantees for settlement, queued arrivals, re-enumeration, QR resolution, settings readback, port retry, approval expiry and trial timeout. `NoResume` removes the recovery transition. A syntax error, deadlock or unrelated failure never qualifies.

### The proof boundary matters for deployment

These are exhaustive checks of bounded transition systems. They do not execute the browser, firmware, radio or bootloader. The journey checks interface assumptions between stages. It does not construct the Cartesian product of the other five models.

- Fleet uses two physical identities across three products, a shared 3F2A tag, two arrival orders, pending and remembered states, explicit Add after Forget, a held reply, one stale callback and optional-command timeout. Tab ownership uses two claimants with BLE, USB and serial ROM, plus the same-tab watcher. Tab 1 can abort while writing or while the port is absent. The model combines abort and return to ROM in one transition. Test the actual delay and atomic acquisition on hardware.
- Flash varies all six profiles, product, board evidence, image defects and one fault at a time. It models trust geometry in 4 KiB pages. `NoCrossFlash` checks the chosen product and physical match under truthful identification of silent boards. `NoAccurateClaim` keeps every implementation guard and checks the stronger unconditional `PhysicalMatch`. A person can identify an unrelated, silent ESP32-S3 as a T-Beam. That counterexample is why the plan requires picture confirmation, a safe exit and independent artifact checks.
- Flash requires an enabled transition in each unfinished phase. Recovery offers a fresh probe or identification and a transfer. After one retry the bounded model offers transfer only. The successful checks end in a verified runtime, adoption, cancellation, manual instructions or transfer. The two veto mutations abandon the attempt before or after the last block.
- Onboarding models an empty chooser and delegates a new board to Install. It abstracts the completed writer as a return to Connect. Each browser can experience one failed probe, disconnect or partner readback before retry. A first receiver can lack APIs or encounter a narrow MTU. A second transfer reaches a compatible computer. `NoForward` removes that exit. `NoJoinError` masks the failed join specifically when PPS is missing. Secrets are symbolic fields and sinks. Exercise real serializers separately.
- Station update interleaves one local and one autonomous candidate with approval, expiry, cancellation, power loss, trial, rollback and an identity switch. The model compresses 30 seconds and 600 seconds into deadline events. It checks version admission before swap and separates an autonomous replacement from local success. The journey covers a stable release, a development-only catalog, an existing development station and a production station with no compatible image. It allows one interruption per path. It checks the displayed update verdict against a separate report.
- Weak fairness of `Step` assumes that continuously enabled work advances. Onboarding and Journey also assume that a receiver eventually takes over if the user keeps opening a code indefinitely. A single code can remain unscanned while the owner chooses **Continue here** and completes setup locally. `HandoffCompletes` requires a fresh matching read after showing a code. `OnboardingCompletes` requires verified Done. These progress checks assume cooperation, eventual replies or timeout and access to a compatible browser when needed. They cannot guarantee completion after permanent power loss, repeated permission denial or an absent device.

### Run the new configs independently

Keep modules in `server/test/tla/` and their configs in [server/test/tla/unified/](../server/test/tla/unified/). The existing checker enumerates top-level configs and rejects unregistered names at `scripts/check_tla.rb:436-445`. This placement keeps its current checks green within the file scope of this change. Run the suite separately until Track 1 registers it in the checker and CI. Follow the runner's scratch directory and deadlock conventions in `scripts/check_tla.rb:303-355`. From `server/test/tla/`, use the corresponding module for each config.

```sh
java -XX:+UseParallelGC -cp /home/francois/.cache/skyblip/tla/tla2tools.jar tlc2.TLC -workers auto -cleanup -config unified/UnifiedFleetRouting.cfg UnifiedFleetRouting.tla
```

For a complete replay, run the following Ruby block from the repository root with Java on PATH. It reads the expected outcomes from the tables above. It fails on missing or extra configs, changed positive counts or an unexpected violation. Leave `EVERYSTATE` unset for TLC. Run the same block again with `EVERYSTATE="$HOME/.cache/tla/everystate"` for the native check.

```ruby
require "open3"
require "tmpdir"

$stdout.sync = true

plan = File.read("docs/unified-briefing-plan.md")
expected = {}
plan.scan(/^\| \[(Unified\w+)\].*? \| (\d+) \| (\d+) \| \d+ \|$/) do |name, safety, live|
  expected["#{name}.cfg"] = [name, safety]
  expected["#{name}Live.cfg"] = [name, live]
end
plan.scan(/^\| (\w+) \| (`No\w+` [^|]+) \| `(\w+)` \|$/) do |short, configs, property|
  configs.scan(/`(\w+)`/).flatten.each do |suffix|
    expected["Unified#{short}#{suffix}.cfg"] = ["Unified#{short}", property]
  end
end

Dir.chdir("server/test/tla")
abort "Config list changed" unless expected.keys.sort == Dir.children("unified").grep(/\.cfg$/).sort
jar = File.expand_path("~/.cache/skyblip/tla/tla2tools.jar")
expected.each do |cfg, (name, want)|
  Dir.mktmpdir do |tmp|
    if ENV["EVERYSTATE"]
      log, status = Open3.capture2e(File.expand_path(ENV.fetch("EVERYSTATE")), "-DTLA-Library=#{Dir.pwd}", "-workers", "2", "-config", "#{Dir.pwd}/unified/#{cfg}", "#{Dir.pwd}/#{name}.tla", chdir: tmp)
    else
      log, status = Open3.capture2e("java", "-XX:+UseParallelGC", "-Djava.io.tmpdir=#{tmp}", "-cp", jar, "tlc2.TLC", "-workers", "auto", "-cleanup", "-metadir", "#{tmp}/meta", "-config", "unified/#{cfg}", "#{name}.tla")
    end
    count = log.scan(/(\d+) distinct states found/).last&.first
    got = if status.success? && log.include?("No error has been found.")
      count
    elsif [11, 12, 13, 14].include?(status.exitstatus)
      if log.match?(/Temporal properties were violated|(?:Temporal property|Property) #{want} was violated/)
        File.read("unified/#{cfg}")[/^PROPERTIES\s+(\w+)\s*\z/, 1]
      else
        log[/Invariant (\w+) is violated/, 1]
      end
    end
    abort "#{cfg} expected #{want}\n#{log}" unless got == want
    puts "#{cfg} #{got} #{count || "init"}"
  end
end
```

## Astra 6.3, Opus 5.6 and Neon converged on one product-aware flow

The three proposals agree on one Add entry, four visible steps, an illustrated fallback, a first-visit auto-open barrier, shared connection ownership, verified handoff, honest offline and relay status, and a fixed station channel until both update paths honor a stored choice. Ship Briefing on existing firmware. Pull live station status forward and converge the service incrementally. The source checks settle the disputed T-Beam number, advertising budget, trust page and manifest limits.

Policy decisions settled with François.

1. **USB validation and browser trust:** On the ground, an already-plugged USB cable validates the requesting wired peer's Set, DFU, Register and Pair operations across all three products, while keeping explicit button confirmation for destructive commands and airborne states. A USB cable never validates or enrolls a browser into `TrustedBrowsers` and never authorizes a Bluetooth session. A new browser connecting over Bluetooth always validates via the physical button on the device.
2. **skyPost selection card:** Keep the ground-only use note ("Relays traffic at an airfield. For ground use only.") and omit any "not for sale" copy because skyPost will go on sale later.
3. **Station machine endpoints:** Because skyPost is still in development, `/briefing/skypost/manifest` and `/briefing/skypost/not_tracked` may be renamed or consolidated alongside firmware updates if needed, provided the compact `< 1 KB` manifest payload and signed opt-out invariants remain enforced.
