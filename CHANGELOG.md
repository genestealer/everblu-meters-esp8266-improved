# Changelog

All notable changes to this project will be documented in this file.

Releases are created manually by tagging commits with version tags matching `v*.*.*` (e.g., `v2.1.0`). Users should build from source and configure `private.h` with their own meter settings.

## AI Notes For Maintainers And Tools

- Treat release sections as the source of truth for shipped behavior.
- The `Unreleased` section is for in-progress work and may be rewritten before tagging.
- If an item was introduced and later superseded in the same release branch, keep only the final behavior in Added/Changed/Fixed/Removed and record superseded work in the AI metadata block.
- Keep PR coverage explicit per release so branch-only work is auditable against merge history.
- Add new versions below, not above this section.

## [Unreleased]

### Changed

- **The `review-pr` skill checks its findings and looks for two more kinds of problem** (`.github/skills/review-pr/SKILL.md`). Each Critical, Required or Optional finding now goes to a fresh agent that sees only that finding and confirms or refutes it from the code. The review agent also looks for error paths that fail silently and for changes that undo an earlier fix (`git log -L` on the lines removed or rewritten). The ideas come from Anthropic's `code-review` and `pr-review-toolkit` plugins, rewritten for this repository.

## [v4.0.0] - 2027-01-01

### AI Metadata

```yaml
release_type: major
base_branch: main
release_branch: develop
includes_prs: [269, 270, 271, 272, 273, 275, 276, 279, 280, 281, 282, 283, 285, 286, 287, 290]
notable_superseded_work:
  - "#272 guarded the optional reads with a static re-entry flag; #285 removed it and defers every ESPHome radio button with defer() instead"
  - "#271 counted requests that the send guard refused or that never reached the radio as scan wake-ups; #285 fixed this before release"
scope_summary:
  - "replies captured to their own length instead of a fixed 124 bytes; late acknowledgements recognised (#198 step 1, #269)"
  - "send allow-list gains exact read requests for 0x70 frames 1, 7 and 8 and 0x6A blocks 3 and 36 (#198 step 2, #270)"
  - "opt-in manual reads in both builds: wake profile, raw current flow, full FDR archive and an experimental frame 1 read (#188, #166, #156, #272)"
  - "frequency scans report the wake-ups they sent in the log, status and Diagnostic Report (#249, #271, #273)"
  - "frequency scans send 15 to 18 requests after the first answer instead of 21 to 24 (#249, #283)"
  - "ESPHome radio buttons act on the next main-loop pass, so an automation cannot start one inside another radio call (#285)"
  - "MQTT: discovery sends def_ent_id so Home Assistant 2025.10 and later give new entities the documented IDs (#277, #280)"
  - "MQTT: the Wi-Fi serial monitor receives every firmware log line (#278, #281)"
  - "docs: brought up to date after the protocol refactor, four old pages archived, reply field inventory (#199, #188, #276, #279, #282)"
  - "tests and CI: review follow-up tests; Codecov receives only gcovr's merged report (#275, #286, #287)"
  - "v4.0.0 release review fixes: CI builds the MQTT optional reads, tested ESPHome busy check and mqtt_id strip, docs (#290)"
```

### Added

- **Reply field inventory and listening-schedule finding** ([#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188)). The protocol docs map each field in the firmware's reads to its evidence and parser, including raw and unpublished data. They distinguish evidence that an older Cyble RF's daily window is programmable from the unproven ability to change weekdays or the schedule on our meter.
- **Read requests for 0x70 frames 1, 7 and 8 and 0x6A blocks 3 and 36** ([#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)). The requests for the optional reads below have exact send allow-list entries, with the time and access fields zero and never frame 0. The transmit loop writes a request longer than 39 bytes in two parts and the receiver follows replies up to 139 bytes.
- **Read the meter's listening weekdays and hours on demand** ([#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188)). Opt in to a separate wake-profile read in ESPHome or MQTT. It does not change the reader's schedule or the meter's settings.
- **Read the raw current flow on demand** ([#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)). The result is unitless until the units and scaling are confirmed. This is disabled by default in both builds.
- **Retrieve the full FDR archive on demand** ([#166](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/166)). ESPHome and MQTT expose the full raw archive and the meter's encoding settings without replacing monthly history. ESPHome's new buttons use the native API or local automations. If you enable `web_server:`, use ESPHome 2026.11.0 or later and keep the optional buttons internal and hidden from the web server. The standalone MQTT build keeps the samples and settings together in one retained message. Thanks to mnbf9rca for the FDR work in [PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165).
- **Try a frame 1 read without changing normal reads** ([#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156)). Both builds offer a separate experimental command for modules that ignore `0x40`. It makes one attempt without retrying or changing the clock.
- **Frequency scans say how many times they woke the meter** ([#249](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/249)). Every scan step is a full reading. Each one the meter hears adds one to its read counter and uses some of its battery. When a scan ends, its result in the log, the ESPHome `status` sensor and the MQTT `status_message` topic now ends with the number of wake-ups it sent, for example `Deep scan failed - no meter response (211 wake-ups sent)`. Requests that the send guard refused or that never reached the radio are not counted. This covers every scan: Deep Scan, Frequency Scan, the automatic scan after failed reads and the scan at first start. The beginner frequency page, the FAQ and the troubleshooting page explain the cost, give the usual number of steps for each kind of scan and say not to run scans often. Nothing new is transmitted.
- **The Diagnostic Report shows the last frequency scan** ([#249](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/249)). A new `Last frequency scan:` line gives the meter's last scan result with the number of wake-ups it sent, or `none since start-up`, in both builds. With several meters in ESPHome, each meter's report shows its own last scan.

### Changed

- **Frequency scans send fewer reads after the first answer** ([#249](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/249)). Both builds usually send 15 to 18 requests for refinement and verification instead of 21 to 24. If the chosen frequency fails verification, the scan also checks the last refinement answer before resuming acquisition, unless it was already the candidate. Scans still use only the `0x40` read and check the chosen frequency before saving it. The meter's actual read count depends on which requests it hears.
- **Replies are captured to their own length** ([#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)). The receiver reads a reply's length byte while the reply arrives and captures that frame instead of a fixed 124 bytes, then parses only up to it. The full 124-byte 0x40 reply and the 18-byte acknowledgement are captured exactly as before, so a normal read does not change. A 0x40 reply without its optional tail (52 bytes) is no longer followed by noise that could be read as history. A one-byte reply is logged with its code and counted as a failed read. When the acknowledgement arrives late, in the window meant for the data frame, it is recognised and the firmware listens once more for the data frame instead of failing the read. With `debug_cc1101: true` (ESPHome) or `DEBUG_CC1101 1` (MQTT) the acknowledgement is decoded and its bytes are logged after the data frame, with whether it is a valid acknowledgement from the meter. Nothing new is transmitted.
- **Four out-of-date pages moved to the archive** ([#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199)). `API_DOCUMENTATION.md`, `GDO2_FIFO_MANAGEMENT.md`, `SPI_RELIABILITY_GUIDE.md` and the ESPHome build notes described code that has since changed, so they are now in `docs/archive/` with a note saying so. The GDO2 section of `docs/HARDWARE.md` now explains the start-up self-test and the "GDO2 still HIGH" warning. The MQTT build error, the ESPHome config errors and `private.example.h` point to it. The ESPHome README says how to build from a local copy.

### Fixed

- **MQTT: Home Assistant entity IDs follow the docs again** ([#277](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/277)). Discovery messages set the entity ID with `obj_id`, which Home Assistant 2026.4 no longer reads, so new entities got IDs from the device and entity names (for example `sensor.everblu_meter_1234567_reading_total`) and `ENABLE_METER_PREFIX_IN_ENTITY_IDS 0` did not give them the documented unprefixed IDs. Each message now also sends `def_ent_id` with the domain of its topic (for example `sensor.1234567_everblu_meter_value`), which Home Assistant 2025.10 and later read; `obj_id` stays for older versions. Home Assistant only uses these when it first creates an entity. The unique IDs are unchanged, so existing entities keep their IDs. `docs/METER_PREFIX_CONFIGURATION.md` explains how to rename ones created on Home Assistant 2026.4 or later. ESPHome is not affected.
- **ESPHome: buttons pressed from an automation no longer run inside another radio call** ([#272](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/272) review). ESPHome runs a `logger.on_message` or `on_value` automation while the code that logged or published is still running, so a button pressed from one could start a read, scan, frequency reset, optional read or Diagnostic Report in the middle of another exchange, on the same meter or another one. These buttons now act on the next pass of the main loop, once any radio call in progress has returned. Stop Reading still acts at once.
- **MQTT: the Wi-Fi serial monitor shows every firmware log line** ([#278](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/278)). With `WIFI_SERIAL_MONITOR_ENABLED 1` only the files that included `wifi_serial.h` were mirrored, so frequency scans, the monthly history printout and the schedule, storage and NTP messages went to the USB port only. The logging macros now write through the monitor in every file. Each line still reaches the USB port once. RAM use is unchanged on `huzzah` with the monitor on or off. ESPHome is not affected.
- **Documentation brought up to date after the protocol refactor** ([#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199)). The frequency pages now say the radio listens through a 58 kHz filter and corrects about 14.5 kHz by itself, not 270 kHz and 67.7 kHz: the wider filter was only ever set at start-up. The history page describes the current code, topics and JSON, the frame validation page now says the CRC follows the reply's own length and the protocol pages record the paired full FDR read and the optional reads. The firmware differences page marks #246 and #247 as done. Old file paths, a deleted test branch, the ESPHome `meter_year`/`meter_serial` keys (now `meter_code`), the meter prefix issue link and the moved Sontex datasheet links are corrected.

## [v3.8.0] - 2026-12-30

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [240, 241, 242, 243, 244, 245, 250, 251, 252, 253, 256, 258, 259, 260, 262, 263, 264, 265, 266, 267, 268]
notable_superseded_work:
  - "#240 (#238 follow-ups) was merged into main by mistake after v3.7.0 was tagged; #242 reverted it on main and #243 restored it on develop, so its changes ship once, in this release"
scope_summary:
  - "read-only RADIAN protocol description with the evidence for each fact (#194)"
  - "0x40 reply parsed through a field table; a send allow-list lets only the read request out (#195)"
  - "semantic fixes: battery 0xFF as 0 months, index 0 is a reading, history skips unrecorded months, replies checked against the meter asked, volume units from the pulse value (#196, #170)"
  - "14 optional new sensors from the existing reply; Meter Type shows the meter ID the right way round (#197)"
  - "meter-code check-digit warning; unset meter clocks and reversed wake hours ignored (#246, #247)"
  - "frequency scans cover the full storable ±200 kHz offset range (#233)"
  - "v3.7.0 release review follow-ups: scheduled read during retries, shared ESPHome radio state on reconnect and tests (#238)"
  - "docs: beginner Get Started for MQTT, shared beginner pages and a short README landing page (#263)"
  - "ESPHome beginner docs: Get Started page, board and meter packages, examples that validate and CI checks of what a beginner pastes (#264)"
  - "MQTT: no Deep Scan at boot when AUTO_SCAN_ENABLED is missing from private.h, matching the example file (#266)"
  - "MQTT: ESP32 chip select moves from GPIO 5 to GPIO 25, the ESPHome pin; CC1101_CS keeps old wiring (#266)"
  - "docs website: Docusaurus in website/ reading the repository's pages in place, published to GitHub Pages from main only (#267)"
```

### Added

- **Read-only RADIAN protocol description** (`docs/protocol/RADIAN_READ_PROTOCOL.md`, [#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)): addressing, the read commands, frame layouts, field sizes, byte order and the meaning of `0xFF` and other "not available" values. Each fact is marked verified, observed, app-only, doc-only, community claim or unconfirmed, by its evidence. It lists every command code the Itron apps define with its class, so that a guard can refuse everything except exact read requests. Its sources, including the recovered 2016 recording of a real Itron handheld, are in a `SOURCES.md` beside it. `FIRMWARE_DIFFERENCES.md`, also beside it, lists where the firmware differs from the protocol and which issue plans each fix. markdownlint and the pre-commit hooks now check `docs/protocol/`. `RADIO_LAYER.md` gains an editor's note: that recording shows the handheld sent `00 0A 40` and 3 stop bits, not `00 28`. The README now says the firmware has been seen working on modules from 2014 and 2020 and that modules from 2011 onwards should behave the same; older modules are untested because the handheld sends them a final acknowledgement that this firmware does not. `docs/LEGAL_NOTICE.md` says the write, settings and unlock commands are listed by code only, so that software can refuse them.
- **Send allow-list: the firmware can only transmit the 0x40 read request** ([#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195)). Before the radio is used, the line-coded request is decoded again and checked against a list of exact requests: today only the bare 0x40 read, 19 bytes, with only the meter address free to vary and a matching CRC. Anything else (another command code, another length, a changed fixed field, a framing error) is not transmitted, in both the MQTT and ESPHome builds. The read then ends at once, with no retries and no recovery scan. Status and Last Error both say "Request blocked by send guard: firmware bug, report it". Host tests try all 256 command codes, every other length and every change to a fixed field. The list lives in flash, so ESP8266 RAM use does not grow.
- **The meter-code check digits are checked** ([#246](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/246)). The 3-digit suffix of the printed meter code is a check value over the year and serial (section 2.1 of `docs/protocol/RADIAN_READ_PROTOCOL.md`). When it is given and does not match, both builds log "check digits do not match year and serial: check the code on the meter label" at boot (ESPHome in the config dump, MQTT in the configuration check) and ESPHome also warns at config validation. The meter is still read, as before, so a config with a wrong suffix keeps working. The expected value is not printed, because copying it in would hide a mistyped year or serial. A code without the suffix is not checked. Every example meter code in the docs, examples and CI configs now passes the check.
- **Alarms, leak, backflow and pulse value** ([#197](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/197)), read from the reply the meter already sends. New entities in both builds: Pulse Value (litres per pulse), Leak Threshold, Leak Days (this month), Backflow Volume, Battery Past Expected Life (on when the battery byte is `0xFF`) and binary sensors for the meter's daily leak and backflow flags and its battery, magnetic tamper, removal, stored removal, detection, memory and radio wake-up alarms. The meanings of the flags come from Itron's apps only; `ESPHOME/README.md` gives the evidence for each. The other flags of the meter's diagnostic word are written to the log. MQTT: new retained topics with Home Assistant discovery (`docs/MQTT_TOPICS.md`); no existing topic changes. ESPHome: each is an optional key (`pulse_value`, `leak_threshold`, `leak_days`, `backflow_volume`, `battery_past_life`, `leak`, `backflow`, `battery_alarm`, `magnetic_tamper_alarm`, `removal_alarm`, `stored_removal_alarm`, `detection_alarm`, `memory_alarm`, `radio_wakeup_alarm`); a configuration that uses none of them builds without them and keeps its RAM.
- **Docs: beginner Get Started for MQTT and shared pages for both builds** ([#263](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/263)). `README.md` is now a short landing page that links into `docs/getting-started/`: will it work with my meter (`meters.md`), ESPHome or MQTT (`choose.md`), what to buy (`parts.md`), wiring diagrams for the ESP32 DevKit and Wemos D1 Mini (`wiring.md`), wake hours and the daily read (`wake-hours.md`), frequency calibration in plain words (`frequency.md`), an FAQ (`faq.md`) and a step-by-step MQTT guide (`mqtt.md`). `include/private.example.h` puts the required settings first, with the same defines and values (the firmware builds byte for byte the same). Corrected: a broker without login needs `NULL` for `SECRET_MQTT_USERNAME` and `SECRET_MQTT_PASSWORD` (commenting them out did not compile); `CLEAR_EEPROM_ON_BOOT` only works on ESP8266; `docs/MQTT_TOPICS.md` uses the entity names discovery publishes (`Reading (Total)`, `CC1101 State`; `status_message` has no entity); ESP32 MQTT users set `GDO0 4` and `GDO2 27`; `docs/MQTT_FIRMWARE.md` explains the defaults that differ from ESPHome; `docs/HARDWARE.md` gains the ESP32-C3 MQTT pins.
- **Docs: Get started with ESPHome, and ESPHome packages** ([#264](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/264)). `docs/getting-started/esphome.md` takes a beginner from the meter label to readings in Home Assistant: parts, wiring for the ESP32 DevKit and the Wemos D1 Mini, the ESPHome Device Builder, the first USB install, the first reading and what to do when it fails. New files in `ESPHOME/packages/` (`esp32-devkit.yaml`, `d1-mini.yaml`, `water-meter.yaml`, `gas-meter.yaml`) mean a Device Builder device needs only its meter code and two file names; the component is still fetched from Git. CI now checks every package and the YAML a beginner ends up with for both boards and both meter types, built from the Device Builder's own starting file, and a post-merge job loads the packages from Git. `ESPHOME/docs/UPGRADING.md` collects the ESPHome upgrade notes. A test of the route on real hardware led to two additions ([#265](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/265)): what to do when the file already has `substitutions:` or `packages:` and when the meter keeps not answering during its wake hours.
- **Docs: a documentation website** ([#267](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/267)) at <https://genestealer.github.io/everblu-meters-esp8266-improved/>, built with Docusaurus in `website/`. It has a home page with the Get Started buttons, a sidebar (Introduction, Get started, Hardware, Using it, Reference), search that runs in the browser with no outside service, dark mode, an "Edit this page" link and a blog made from `release_notes/`. The site reads the Markdown files where they are, so each page still has one copy and reads the same on GitHub. Links to files that are not on the site go to GitHub. `.github/workflows/docs-site.yml` builds the site on pull requests into `develop` or `main` and fails if a link points to a missing page, file, image or heading on the site. Only a push to `main` publishes it to GitHub Pages, so the site matches the released version. No analytics, cookies or tracking. `npm test` in `website/` tests the link-rewriting plugin, including links from release notes to site pages, and runs in the same workflow. `package.json` overrides six build-time dependencies with patched versions (`css-what`, `parse5`, `serialize-javascript`, `tinypool`, `uuid` and `websocket-driver`), which leaves the built site byte for byte the same ([#268](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/268)).

### Changed

- **MQTT on an ESP32: the radio's chip select is GPIO 25, as in ESPHome; existing ESP32 MQTT boards must move one wire or add a setting** ([#266](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/266)). The MQTT build drove CSN on the Arduino core's `SS` pin, GPIO 5 on the classic ESP32, a strapping pin, while the ESPHome examples and packages use GPIO 25. On the classic ESP32 it now uses GPIO 25. The new `private.h` setting `CC1101_CS` (ESP32 only) chooses another pin: `#define CC1101_CS 5` keeps a board wired for v3.7.0 or earlier working. There was no setting for this before, so every ESP32 MQTT board is affected; when the radio does not start on a classic ESP32 without `CC1101_CS`, the boot log says where CSN moved, as does Last Error until the next read attempt and the Diagnostic Report while the SPI link test fails. The report now labels that pin "chip select" rather than "hardware SPI SS". A new host suite, `native_cc1101_esp32` (run in CI), compiles the report's ESP32-only parts. The pin choice is in `src/core/cc1101_cs_pin.h`; that suite takes chip select from it as an `esp32dev` build does and checks it is GPIO 25. A host test checks that `CC1101_CS` overrides it ([#268](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/268)). ESP8266 (GPIO 15) and the ESP32-C3 (the core's `SS`, GPIO 7) are unchanged, as is ESPHome.
- **MQTT: no Deep Scan at boot when `AUTO_SCAN_ENABLED` is missing from `private.h`** ([#266](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/266)). The code default was 1, so a `private.h` without the line ran a scan of several minutes at start-up whenever no frequency offset was saved, although `private.example.h` has shipped 0 since v3.0.0 and the v3.1.0 entry below says the default changed in both builds. The default is now 0; an explicit setting is kept. Only boards with no saved offset and no `AUTO_SCAN_ENABLED` line notice: add `#define AUTO_SCAN_ENABLED 1` to keep the scan, or press Deep Frequency Scan. ESPHome is unchanged.
- **The Meter Type entity now shows the meter ID the right way round; its value changes once on upgrade** ([#197](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/197)). The ID is stored reversed in the reply (protocol section 6.4), so earlier versions showed `654321XX99` where the meter's ID is `99XX123456`. MQTT topic `meter_type` and ESPHome `meter_model_sensor` are unchanged, as are the unique IDs, so Home Assistant keeps the same entity and its history; the MQTT discovery name is now "Meter ID". Update any automation or template that matches the old text. The ID is now read from bytes 32 to 41 only. NUL bytes read as spaces and spaces at either end are trimmed. A byte above `0x7E` or a control character other than NUL leaves the ID empty. Earlier versions read bytes 32 to 42 and stopped at the first NUL, so an ID holding NUL bytes or other unusual bytes, or followed by a non-zero byte 42 (the watchdog counter), may differ from before in more than its order. Every captured meter shows its full ID.
- **The 0x40 reply is parsed through a field table** ([#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195)). `src/core/radian_parser.h` lists every field of the reply (offset, size, byte order and meaning) from `docs/protocol/RADIAN_READ_PROTOCOL.md`, checked at compile time to cover the 124 bytes once each. The parser and the monthly history read it instead of fixed offsets. No change in behaviour: a host test compares the new parser with a copy of the old one on every captured frame at every length and with single bytes changed. A debug log line now gives the history bytes as 70 to 121 instead of 66 to 117.
- **The ESPHome reconnect states are chosen by the meter reader** ([#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238)). `MeterReader::publishReconnectState()` picks what a Home Assistant reconnect publishes (radio state, status, error and Active Reading), so host tests now cover a reconnect during a scan and during retries. Its one change in behaviour, the shared CC1101 State showing Reading while any meter's read is in progress, is listed under Fixed.
- **Volume units come from the meter's pulse value** ([#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196)). Each reading carries the module's pulse value (byte 46: litres per pulse). Gas: with no `gas_volume_divisor` (ESPHome) or `GAS_VOLUME_DIVISOR` (MQTT) set, m³ = index x pulse weight / 1000. A configured divisor is still an override. A warning is logged once if it differs from the meter. The ESPHome key no longer defaults to 100 and `private.example.h` leaves the MQTT define commented out. Water: litres = index x pulse weight. Every meter in `test/fixtures/meter_frames/` is at 1 L per pulse (code 4) and reads exactly as before. A code the protocol does not define is not used: water is then taken as litres and gas is divided by 100 or the configured divisor. The monthly history and the index in the MQTT `json` topic stay in pulses. The log summary gains a `Pulse value (code)` line. Upgrade: a gas meter at 10 L per pulse (code 5 or 16, like the one gas capture we hold) sees no change. A gas meter at another pulse weight that relied on the default of 100 changes by a factor of 10 or more at its first reading. Home Assistant treats a drop as a meter reset, so the Energy dashboard shows one large jump at that hour; correct it in Developer tools, Statistics. Set the divisor to keep the old value. A water meter not at 1 L per pulse now shows litres instead of pulses: above 1 L per pulse the volume rises 10 times or more (one large jump in the Energy dashboard) and below it the volume drops (seen as a meter reset, as for gas). Remove any template or filter that already scaled the reading.
- **Replies are checked against the meter that was asked** ([#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196)). After the CRC check a reply must be a data frame (control byte `0x11`), echo this reader's address and carry the year and serial of the configured meter code (sections 2.1, 2.3 and 4.1 of the protocol description). Anything else is discarded as "Frame received but meter fields invalid - check meter Year/Serial". Every capture in `test/fixtures/meter_frames/` passes when read with its own meter code. The host test that compares the parser with the one it replaced ([#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195)) now leaves out the fields changed here on purpose and checks them separately.
- **Example meter serials in the docs and tests are made up** ([#252](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/252)). `docs/METER_PREFIX_CONFIGURATION.md`, three pages in `docs/archive/` and host tests that used real meter serials as example values now use 1234567, 8765432 and 7654321. The captured frames in `test/fixtures/` and the tests that match them against their meter code are unchanged.
- **MQTT: the decisions after a read have host tests** ([#258](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/258)). Retry, cooldown, recovery scan, failed-read count, status text, confirmation-read flags and scheduled-read deferral move unchanged from `src/main.cpp` into `src/services/read_outcome.h`, which `test_embedded_unit` covers. No change in behaviour; ESP8266 RAM is unchanged.
- **MQTT: the rest of the read-sequence decisions have host tests** ([#259](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/259)). These also move unchanged into `src/services/read_outcome.h`: the cooldown after a failed sequence, the resets after a successful read and the confirmation read queued after a scan. So do the busy refusals for MQTT commands, the checks before a scan, a frequency reset or a diagnostic report and the states published on a reconnect. No change in behaviour; ESP8266 RAM is unchanged.
- **The water, gas and Nano ESP32 examples show the `frequency:` option** ([#262](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/262)). `ESPHOME/example-water-meter.yaml`, `ESPHOME/example-gas-meter-minimal.yaml`, `ESPHOME/example-nano-esp32.yaml` now carry it commented out, with when to set it (the meter answers far from 433.82 MHz or its saved offset has been reset) and a note that a saved offset is added on top. Only the advanced and multi-meter examples showed it before ([#233](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/233)).
- **Docs: the ESPHome examples and reference are corrected and reorganised** ([#264](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/264)). The examples read Wi-Fi and the API key from `secrets.yaml`, add a fallback hotspot, use OTA encryption and mark the part a Device Builder user copies; the water example is for a D1 Mini. Every example now has the wake-hours sensors and the Diagnostic Report button. `ESPHOME/README.md` is now the one reference for options, sensors and buttons. Every YAML block on it validates. Wrong advice is gone: setting `frequency` to a scan's result (the saved offset was then added twice), guessing a frequency and status values the firmware never publishes. `ESPHOME/docs/ESPHOME_INTEGRATION_GUIDE.md` now points to where each of its sections went. Architecture and code style moved to the developer guide.

### Fixed

- **ESPHome no longer loses a scheduled read to a read that is still retrying** ([#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238)). When a manual or boot read was retrying through the whole scheduled minute, that day's scheduled read was dropped. It is now owed and runs once the retries end, as after a scan or a cooldown. The MQTT build already did this.
- **MQTT: a confirmation read dropped by a scan no longer hides the next failure** ([#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238)). With `MAX_RETRIES 1`, a manual scan started in the 2 seconds before a queued confirmation read left a flag set. The next failed sequence was then left out of `failed_reads`.
- **MQTT: a manual read after a failed scheduled read no longer moves the daily read time** ([#259](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/259)). Once a scheduled read had failed all its retries, the next successful manual or forced read was treated as the scheduled one and auto-aligned the read time to the meter's wake window. Each read now records whether it is the scheduled read, as in the ESPHome build.
- **ESPHome: after a successful scheduled read, the read after a manual frequency scan no longer moves the daily read time** ([#260](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/260)). When a Deep Scan or Scan moved the offset after a successful scheduled read, the confirmation read that follows was treated as the scheduled read and auto-aligned the read time again. A successful read now ends the scheduled read, as in the MQTT build.
- **After a failed or stopped scheduled read, the read after a manual frequency scan no longer moves the daily read time** ([#261](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/261), [#268](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/268)). Both builds. A scheduled read that failed all its retries, or was stopped, never finished, so the confirmation read after a later Scan or Deep Scan that moved the offset was treated as the scheduled read and auto-aligned the read time. A manual scan's confirmation read is now the scheduled read only if one is still owed, for example one the scan held up. A recovery scan's confirmation read after a failed scheduled read still counts as that read. Host tests cover both builds, with Stop and with a failure.
- **ESPHome with several meters: CC1101 Connected stays off once any meter finds the radio dead** ([#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238)). Each meter kept its own copy of the radio state, so after one meter's scan found the radio dead a Home Assistant reconnect let another meter publish Idle and CC1101 Connected turned back on. The meters now share one radio state, like the sensor.
- **ESPHome with several meters: a reconnect while one meter is between retries no longer shows the radio as Idle** ([#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238)). The CC1101 State sensor is shared, so an idle meter republishing after the busy one replaced Reading with Idle until the next attempt. It now shows Reading while any meter's read is in progress. Each meter's own status, error and Active Reading are unchanged.
- **A battery byte of `0xFF` is published as 0 months** ([#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170), [#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196)). It means the battery has passed its expected life, not "not reported" (section 10 of `docs/protocol/RADIAN_READ_PROTOCOL.md`). The reading was already kept. Now the ESPHome Battery sensor shows 0 instead of unknown, the MQTT build publishes `battery` as 0 instead of leaving the last value and the `json` topic carries 0 instead of -1. A warning is logged with each such reading. Upgrade: a meter in this state drops to 0 months at its first reading, so a low-battery automation will fire.
- **An index of 0 is a reading** ([#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196)). A new or reset meter reports 0. It was treated as a failed read (retries, then a cooldown and a recovery scan) and a frequency scan counted it as no answer. A reading dropped by the plausibility check against history now carries the "meter fields invalid" failure instead of relying on a volume of 0.
- **Monthly history skips months the meter did not record** ([#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196)). A monthly index of 0 is a month that was not recorded, for example before the module was fitted. The count stopped at the first 0 from the oldest month, so a module fitted less than 13 months ago published no history: MQTT skipped `liters_attributes` and the ESPHome History sensor showed `months_available` 0. Months of 0 are now skipped: `history` lists the recorded months and `months_available` counts them. A month missing in the middle no longer discards the whole history. Its usage is counted in the next recorded month. The history checks and the plausibility check against history compare recorded months only. Upgrade: on such a module the MQTT `history` attribute has fewer than 13 entries, so a template reading `history[12]` should read `history[-1]`.
- **An unset meter clock no longer corrects the wake window** ([#247](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/247)). Year 0 with weekday 0 means the module's clock was never set (section 6.4 of the protocol description). It was taken as a real date, so the clock offset and the corrected wake window came from a meaningless time. The reading is kept, the clock is dropped and the log says "Meter clock not set (year 0, weekday 0)". The wake window then uses the raw hours.
- **Wake hours the wrong way round are not used for scheduling** ([#247](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/247)). The opening hour must be no later than the closing hour (section 6.1). A reply with the opening hour after the closing hour is still a reading, but its hours no longer set the wake window, Next Wake and Next Sleep or the auto-aligned read time; the previous ones stay and a warning is logged. No capture in `test/fixtures/meter_frames/` has an unset clock or reversed hours. A host test checks that.
- **Frequency scans now search ±200 kHz around the base frequency, not ±150 kHz** ([#233](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/233)). Offsets up to ±200 kHz could be saved (since v3.5.3, [#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)), but the Deep Scan and the wide stage of the recovery scan stopped at ±150 kHz. A meter that had been read at, say, +161 kHz and then lost its calibration could never be found again, because some meters ignore a request more than a few kHz below where they last answered. The wide sweep now covers exactly the range that can be saved, in both builds. Its edges are checked so an offset found at the very edge is not rejected on the next boot. Cost: a Deep Scan that finds nothing now wakes the meter 211 times instead of 159 (a recovery scan 244 times instead of 192), about 3 minutes longer. A scan that finds the meter costs about 5 more, because the sweep now starts 50 kHz lower. A simulated-meter test built from the meter's scan curve in `test/fixtures/scan_curves/` checks that both scans find it at +161 kHz and at ±190 kHz.

## [v3.7.0] - 2026-12-28

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [164, 168, 190, 192, 213, 214, 215, 216, 217, 218, 219, 221, 222, 223, 226, 227, 228, 229, 232, 234, 237, 239]
notable_superseded_work:
  - "#192 shipped the ESPHome gas divisor while the Home Assistant guide still subtracted raw history units from the m³ volume; #217 corrected the guide and README and #219 added the tests and the counter fix before release"
  - "the #208 review suggested deferring the MQTT scheduled read while retries run; it was held back because EspMQTTClient delayed calls could stall across the millis() wrap. It landed in #222 with wrap-safe delayed calls"
  - "markdownlint-cli2 first fixed every Markdown file on commit; #213 made it manual and report-only; #215 turned the check back on once the repository was clean"
  - "v3.6.1 was planned as a patch release; it was folded into v3.7.0 because develop also carried the new #200 options"
scope_summary:
  - "opt-in wake-up length and request stop bits for meters that do not answer (#200)"
  - "ESPHome gas volume in m³ (#189) and ESPHome 2026.1/2026.2 support (#168)"
  - "v3.6.0 review findings in the reader, scheduler and both builds (#208), MQTT delayed calls safe across the millis() wrap and ESPHome Last Error cleared after a good read"
  - "CI gate, ESPHome release watch, Node 24 actions, fork-friendly CI and a test harness with mutation tests, sanitisers and simulated meters (#230 part 1)"
  - "docs reorganised: archive, reference material by source, tracked research and third-party notices"
```

### Added

- **`scripts/run-tests.ps1 -Esphome` and `-Lint`**: `-Esphome` regenerates `ESPHOME-release/` (the test configs load the component from there) and runs `esphome compile` on four of the CI test configs (every option on ESP8266, two meters, no `api:` and ESP32). It builds in a temp folder per checkout, so a checkout in Google Drive or OneDrive does not fail with "Access is denied" and parallel worktrees do not share build output. `-Lint` runs `ruff check` and `ruff format --check` as the code-quality workflow does. `-All` now includes both. `ruff` is in `scripts/requirements-dev.txt`.
- **`CI passed` gate** (`.github/workflows/ci-gate.yml`): one check on every pull request that waits for the other workflows on the same commit and fails if any failed, so branch rules can require it even though most workflows only run when their files change.
- **ESPHome release watch** (`.github/workflows/esphome-watch.yml`): daily, any new ESPHome release or beta on PyPI is tested against `main` and `develop`. Everything is tested again on Mondays. Each run covers pytest, `esphome compile` of seven local test configs and the git-source install, the five configs the component must reject and `esphome config` of the examples. A failure opens or updates an issue labelled `esphome-compat`, so a breaking ESPHome release is found before users update.
- **Tests for the workflow scripts** (`tests/ci/`, run by `.github/workflows/ci-scripts.yml`): `wait_for_ci.py` (latest run per workflow, the calling workflow ignored, skipped runs pass, no runs, timeout, API retries) and the ESPHome version choice.
- **Parallel agents** (`scripts/agents/`, `parallel-agents.json`, `.github/hooks/`): AI agents working in the repository at the same time claim the files they edit. A Copilot hook lists the claims when a chat starts. A second hook asks before git commands that could stage or discard another session's uncommitted work (`git add -A`, `reset --hard`, `stash`, `push` and the like). `worktree.ts` gives a big task its own worktree on branch `agent/<name>` with `include/private.h` copied in. The rules are in `AGENTS.md`. Needs Node 22.18 or later on `PATH`. The guard's tests (`node --test scripts/agents/git-guard.test.ts`) run in `ci-scripts.yml`. The release skill now stages its files by name instead of `git add -A`. The `review-pr` template removes its worktree without `--force`.
- **Documentation index** (`docs/README.md`): every current guide, grouped by task, with pointers to the reference material and the archive. `AGENTS.md` tells agents to start there.
- **Reference material by source** (`docs/datasheets/`): the CC1101 datasheet, the Itron product sheets, the Radian Association's 2001 web pages and the La Maison Simon wiki page each have a folder, with the unchanged original in `source/` and a Markdown copy beside it for reading and search. `scripts/convert_references.py` generates the copies (docling for PDFs, markitdown for saved web pages) with a metadata block giving the original's SHA-256 and source; `--check` reports any that are out of date. Its dependencies are in a separate `scripts/requirements-docs.txt` because docling needs PyTorch. `docs/datasheets/README.md` lists everything.
- **`THIRD_PARTY_NOTICES.md`**: the `radian_trx` reference copy and the parts of `src/core/cc1101.cpp`, `utils.cpp`, `utils.h` and `crc_kermit.cpp` that derive from it are not covered by the MIT licence; `wiringPi`'s headers are LGPL. `LICENSE.md` points to it.
- **Research notes in Git** (`research/`): `research/` is no longer ignored, so reviewed notes on the meters and the RADIAN protocol are versioned and searchable. The first is the radio-layer prior-art study (wake-up, line coding, envelope, CRC and timing against every public source found). The read-only protocol description follows with #194. Raw and private material stays out of Git in the ignored `research-data/`. A new section of `docs/LEGAL_NOTICE.md` explains how the research was done and what it leaves out.
- **Wake-up length and stop-bit options** ([#200](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/200)), aimed at meters that never answer ([#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156)). The wake-up burst before each request can be 2 s (default, 77 blocks of 8 bytes), 2.5 s (94) or 3 s (113). The request can be sent with 3 stop bits (default) or 2, which shortens it from 39 to 36 bytes. MQTT: `WAKEUP_DURATION_MS` and `TX_STOP_BITS` in `private.h`, checked when building. ESPHome: per-meter `wakeup_duration` and `tx_stop_bits`, so meters sharing one radio can differ. With neither set the device sends the same bytes as before. The transmit loop's limit is now worked out from the burst length: the fixed limit ran out before a 3 s burst had been sent.
- **Mutation tests for the receive path** ([#230](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/230), `test/test_native_meter_fixtures/test_mutation.cpp`): the captured frames are corrupted with a fixed-seed PRNG (bit errors, bursts, wrong length bytes, byte and sample slips, truncation, pure noise) and run through decode, CRC and parse. Every error CRC-16 is guaranteed to catch must be caught, heavier damage may only pass at the CRC's chance rate, nothing may write past the decoder's buffer and the decoder must keep recovering at least 90% of single wrong samples and 95% of single sample slips (94% and 98% today). They use only the public functions, so they carry over to the planned parser and decoder rewrites.
- **Sanitiser host environment** (`[env:native_asan]`): the `native` suites with AddressSanitizer and UBSan, run by a new job in `coverage.yml` and by `run-tests.ps1`. On Windows it builds with UBSan in trap mode only, as MinGW has no sanitiser runtime.
- **Simulated meters from recorded scans** (`test/simulated_meter.h`, `test/fixtures/scan_curves/`): `scripts/extract-meter-fixture.py --scan-output` turns the scan-step lines of a log into a CSV. The host tests build a meter from each one: its band, how often frames are lost inside it, RSSI, FREQEST and whether it goes quiet after a jump. The deep and recovery scans run against every curve over 20 seeds, including band drift of up to 95 kHz between days; a band that drifts out of reach of both the local sweep and the base ±150 kHz wide one is reported as not found, with the old tuning kept. With `--scan-output` the extractor adds any frames in the same log only with `--append`, so it cannot overwrite the committed fixture lists. The first curve is rommess's deep scan from #158; with the #179 refine fix undone, both scenarios fail. The extractor's tests are in `tests/scripts/`. `docs/METER_CAPTURE_AND_CI_TESTING.md` describes what captures to collect next.
- **Real-meter scan captures** ([#230](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/230), [#237](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/237)): a temporary build swept two of the maintainer's meters ±28.6 kHz around their tuning, two reads a step. The results are scan curves (`test/fixtures/scan_curves/maintainer_2026-12-28_m*_sweep.csv`) and 17 raw frames, including every lost frame that decoded to any bytes. The extractor records each read's outcome from the sweep log, the simulated meter treats an unexplained in-band silence as a missed request and the radio replay test expects a CRC-failed capture to come out of the driver as `CrcFailed` with no volume. The extractor no longer pairs a read's raw buffer with the next read's decoded bytes when a dump is empty.
- **MeterReader tests** for auto-align in a timezone ahead of UTC (the read time wraps to the previous UTC day), auto-align when the meter reports an empty wake window and a scan requested while a read still has retries pending.

### Changed

- **pre-commit**: markdownlint-cli2 updated to v0.24.2 (the bump from pre-commit.ci's #169). pre-commit.ci's monthly autoupdate PRs now target `develop` (`autoupdate_branch`); pre-commit.ci reads that setting from `main`, so it applies from the next release.
- **Volume sensor defaults** (unit, device class, icon, decimal places and state class by meter type) moved into `volume_sensor_defaults()` in the component's `__init__.py`, with pytest cases for water, gas and user overrides.
- **Release workflow**: waits for CI on the tagged commit and does not publish if a run failed or the commit ran no CI. Uses `release_notes/RELEASE_NOTES_vX.Y.Z.md` as the release body when it exists, and creates the release with `gh` instead of `softprops/action-gh-release@v1`, whose Node runtime GitHub no longer supports.
- **CodeQL** also runs on pull requests into `main` and `develop`.
- **ESPHome pull request checks** also compile `test.esp32-ard`, so an ESP32-only break is caught before merge.
- **README tables of contents** are regenerated by a `doctoc` pre-commit hook, on commit and by pre-commit.ci's autofix on pull requests, instead of the TOC Generator workflow. That workflow pushed commits straight to `main` and `develop`, which the required `CI passed` check would block. Its commits ran no CI. The output is unchanged. doctoc needs LF input (with Windows CRLF line endings it added a blank line on each update, which markdownlint rejects), so `.gitattributes` checks both READMEs out as LF and a `mixed-line-ending` hook converts the CRLF copies still in older clones before doctoc runs.
- **Markdown cleanup**: the remaining markdownlint issues are fixed (code fences without a language, hard tabs, unaligned tables in the ESPHome integration guide, heading levels in the v3.0.0 release notes, bare URLs, list markers and extra blank lines). Formatting only; no wording changed. The copied `code-review-and-quality` skill and the nikiforovall review prompt are excluded so they stay as upstream wrote them. With the repo clean, `markdownlint-check` runs again on every commit that stages a `.md` file (report only; `markdownlint-fix` stays manual).
- **Host tests** ([#208](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/208)): a failed assertion in `test_native_meter_reader` no longer crashes the rest of the run. Unity leaves a failed test by `longjmp`, so its readers were never destroyed and the reset before the next test wrote through `FrequencyManager`'s pointer to them. The reset now drops that state without touching it. `initial_read_on_boot` is now taken by `MeterReader::loop()` rather than the ESPHome component, so its wait for another meter's scan (#209) has a host test. New tests cover saving an offset of exactly ±0.200 MHz, a failed confirmation read after a manual scan and the failed-read count after a recovery scan. The cancelled-scan test now checks for a status that exists.
- **`CONTRIBUTING.md`, `test/README.md` and the `run-tests.ps1` header** no longer say the script runs the same checks as CI. CI also runs cppcheck, clang-format, the `native_cc1101_debug` and `native_cc1101_legacy` host suites, the `ESPHOME-release/` sync check and builds for more boards.
- **Old documentation archived**: 22 code reviews, refactor and implementation reports, superseded guides and early protocol analyses moved from `docs/` to `docs/archive/`. Each page except the `.docx` has a note saying it no longer describes the code and naming its replacement. `docs/archive/README.md` lists them. `TROUBLESHOOTING.md` no longer sends readers to the corrupted-readings walkthrough, whose byte offsets were wrong; it asks for a hex dump in an issue instead.
- **`radian_trx` reference copy**: the zip in `docs/datasheets/` is replaced by its six extracted files in `docs/datasheets/maison-simon/radian_trx/`, byte for byte, with their source and history in `SOURCE.md`.
- **GitHub Actions moved to their Node 24 majors** ([#220](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/220)): `actions/checkout` v7, `actions/setup-python` v7, `actions/cache` v6 (with `cache/restore` and `cache/save`), `actions/upload-artifact` v7, `actions/download-artifact` v8, `actions/setup-node` v7, `github/codeql-action` v4 and `codecov/codecov-action` v7. The old majors targeted Node 20, which GitHub now replaces with Node 24. Each bump was checked against the action's release notes and none needed other workflow changes.

### Fixed

- **ESPHome Last Error now clears after a successful read.** The reader reset its own copy to `None` but never published it, so the sensor kept showing the last failure (for example a CRC error from a first attempt that a retry then fixed). The MQTT build already cleared it.
- **`extract-meter-fixture.py` marked truncated frames CRC-valid.** When the length byte claimed more bytes than were decoded, the fixture recorded a CRC pass that the firmware never gives, so the replay test failed until the line was edited by hand. It now records a failure.
- **The RADIAN line coding is described as NRZ** ([#190](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/190)). Code comments and `docs/FRAME_VALIDATION.md` said the meter sends each bit as `0xF0` or `0x0F` with 3 stop bits. The signal is plain NRZ at 2.4 kbps and the meter sends 2 stop bits; the four samples per bit come from our 9.6 kbps receiver. `docs/LEGAL_NOTICE.md` no longer suggests Manchester encoding. Comments and docs only; the code is unchanged.
- **ESPHome 2026.1 and 2026.2 compile again** ([#168](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/168)). The component now uses the API state-subscription query available before 2026.3. Home Assistant readiness still requires a state subscription, not just an API connection.
- **CI works on forks** ([#167](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/167), [#164](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/164)): the Codecov upload is skipped when no token is configured.
- **Unused workflow permissions removed** ([#164](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/164)): `pull-requests: write` from `memory-and-size.yml` and `security-events: write` from `dependency-check.yml`.
- **The ESPHome git smoke test and the ESPHome watch install from the repository running them** ([#164](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/164)), at the branch under test, so a fork tests its own code.
- **The component release script works with macOS sed** ([#164](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/164)).
- **ESPHome gas meters report volume in m³** ([#189](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/189), [#192](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/192) by @RainGiving). The volume sensor now divides by `gas_volume_divisor`. Gas volumes default to 3 decimal places. With the default divisor of 100, a reading of 81415 drops to 814.15 m³. Home Assistant treats the drop as a meter reset in long-term statistics, so the Energy dashboard shows one large jump at the update; correct that hour in Developer tools, Statistics. Remove any filter that already divides the reading.
- **Gas templates in the Home Assistant guide**: the `history` JSON stays in the meter's own units, so the gas section of `ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md` now divides `current_month_usage` and `monthly_usage` by `gas_volume_divisor` and rounds to 3 decimal places. Without that, Last Month Total subtracted raw units from a volume in m³.
- **`counter` in the ESPHome integration guide**: it was described as an alternative volume counter in L or m³. It is the meter's read counter, which wraps from 255 to 0.
- **ESPHome compile on Windows for ESP32**: `src/core/utils.cpp` used `time()`, `localtime()` and `strftime()` without including `<time.h>`. On Linux ESPHome's precompiled header supplied it, but ESPHome skips that header on Windows, so `esphome compile` of an ESP32 config failed there.
- **`native_cc1101` test with a placeholder `private.h`**: `test_get_meter_data_resolves_the_configured_meter_code` failed when `include/private.h` held the template's `xx-xxxxxxx-xxx` meter code, which a fresh checkout or worktree needs for the firmware builds. The test now expects "not attempted" for a code the driver cannot parse, as the driver reports.
- **Radio Connected stayed on when a recovery scan found the radio dead** (ESPHome, [#208](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/208)). The scan ended with the radio state `Error`, which the binary sensor reads as connected. It now ends `unavailable`. A radio that comes back during a scan is also reported as connected from then on, so a Home Assistant reconnect republishes `Idle` and `Ready` without waiting for the next good read.
- **Stop on one meter during another meter's scan now cancels that meter's own retries.** It published the "Scan belongs to meter" message and returned, so its pending retry still fired once the scan ended. ESPHome multi-meter setups only.
- **A scheduled read held up by a scan is no longer taken twice.** When the scan queued a confirmation read, the deferred scheduled read fired straight after it, reading the meter twice a second apart. A confirmation read that succeeds now serves it. If the confirmation read misses, the scheduled read stays owed and runs after the cooldown with its own retries and recovery scan. Both builds.
- **The recovery scan is re-armed with scheduled readings disabled.** Each scheduled reading arms one recovery scan, so with `disable_scheduled_readings` (ESPHome) or `DISABLE_SCHEDULED_READINGS=1` (MQTT) one empty scan turned recovery off until a read happened to succeed. Each manual read now arms it instead.
- **A failed confirmation read after a recovery scan counted the failure streak twice** in Failed Reads. Both builds.
- **The MQTT scheduler could skip a day.** After a scheduled read it waited 23 hours before polling again, which landed after the next day's read time whenever the read had run late (after a cooldown or a scan) or auto-align moved the time earlier. It now keeps polling every 500 ms; the date latch still allows one read a day.
- **MQTT state on reconnect**: `cc1101_state` and `active_reading` show a scan or retry sequence already running instead of `Idle` and `false`. The first-boot scan starts before MQTT connects, so it showed `Idle` until its next phase.
- **ESPHome state on Home Assistant reconnect**: Radio State and Active Reading show a scan or read already running instead of `Idle` and off. Status and Last Error keep the scan's or read's messages instead of being reset to `Ready` and `None`.
- **MQTT commands refused while the radio is busy now say so.** `trigger`, `trigger_force`, `deep_scan`, `scan`, `reset_frequency` and `diagnostic_report` publish `Busy: frequency scan in progress` or `Busy: read retries in progress` to `status_message` instead of doing nothing.
- **MQTT Frequency Scan and Stop Frequency Scan buttons** have `avty_t` and `obj_id` in their discovery entries like the other buttons, so they go unavailable with the device.
- **The ESPHome Scan button is refused while a scan or a read is running** and logs the press, like the other buttons.
- **Log messages**: a recovery scan no longer reports `Wide acquisition` before `Local acquisition`; a refused scan request says whether a scan, a read or an uninitialised reader stopped it; the MQTT start-up log shows the stored offset when `AUTO_SCAN_ENABLED=0` instead of claiming 0.0 MHz; the ESPHome sensor count logs `time_start` and `time_end` as text sensors.
- **MQTT delayed calls across the `millis()` wrap.** Read retries, the scheduler's 500 ms poll and the confirmation read after a scan used EspMQTTClient's `executeDelayed()`, whose due time overflows every 49.7 days. A call queued just before the wrap ran at once. One due just before it waited another 49.7 days if the loop was busy across it: scheduled reads stopped, or a retry count left above zero refused scans and the reset and diagnostic commands. A fixed-size queue in `src/core/delayed_calls.h` now runs them, with host tests. A call already queued is not queued again, so each reconnect no longer adds another 500 ms poll chain.
- **The MQTT scheduler no longer reads while another read is retrying.** A scheduled read that fell due while a manual read was still retrying (for example one sent in the seconds before a queued confirmation read) reset its retry count and read again mid-sequence. It now waits, as it does for a scan, and runs once the retries end, or after the cooldown if they fail.

### Removed

- **`scripts/hooks/pre-commit` and `scripts/install-hooks.ps1`**: the old Git hook regenerated `ESPHOME-release/` with the PowerShell script, alongside the pre-commit framework's `esphome-release-sync` hook, which uses the shell script that the CI sync check runs. Only the pre-commit framework hook remains. Anyone who installed the old hook should run `pre-commit install --overwrite`. `.gitignore` now also ignores the empty `__pycache__` file the shell script creates, which the hook would otherwise leave untracked in `ESPHOME-release/` for the next `git add` to pick up. The `markdownlint-cli2` hook linted and fixed every `.md` in the repo, so on commit it rewrote unrelated files and failed. It is now split into `markdownlint-check`, which only reports, and `markdownlint-fix`, which applies fixes and only runs when asked (`pre-commit run markdownlint-fix --hook-stage manual --all-files`). Both run as one process (several at once crashed while fixing the same files) and skip git-ignored paths such as `.pio/` and `private-notes/`.
- **`meter-fixture-tests.yml`**: it ran three of the five host suites that `coverage.yml` runs, on the same triggers.
- **Weekly scheduled run in `esphome-external-component.yml`**: replaced by the ESPHome release watch.
- **`toc.yml`** (TOC Generator workflow): replaced by the `doctoc` pre-commit hook.
- **Hand-made `.txt` copies of the datasheets** and the empty `docs/MQTT_DISCOVERY_OPTIMIZATION.md`. The generated Markdown copies replace the `.txt` files.
- **`.copilotignore`**: GitHub sets Copilot content exclusion in repository settings, not from a file. `AGENTS.md` and the path-specific instruction already mark `ESPHOME-release/` as generated.

## [v3.6.0] - 2026-12-26

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [161, 162, 163, 177, 181, 183, 186, 187, 203, 204, 205, 206, 207, 209, 210, 211, 212]
notable_superseded_work:
  - "the staged scan verified its candidate at the refinement sample nearest the first response, about 9.5 kHz below the last frequency that answered; some meters do not reply that far below, so every scan failed and restored the old tuning (#179). Ties now go to the latest sample"
  - "per-meter calibration first ignored the single v3.5.x offset, so every ESPHome meter started uncalibrated after the upgrade; each meter now adopts it on first boot (#179)"
  - "the recovery scan first swept upward from 20 kHz below the saved tuning; it now starts at the tuning and steps outward (#179)"
  - "per-meter adaptive tracking from FREQEST was carried into this release and then removed: FREQEST read at frame sync is -1 or 0 at any tuning (#179)"
  - "the MQTT build first skipped the tuned_frequency republish and the confirmation read after manual and start-up scans, and the unknown-schedule warning was unreachable; all three were Copilot review findings on #163, fixed in #183"
  - "the once-per-day scheduler latch was first keyed on tm_yday, which restarts at 0 every January and suppressed the next year's occurrence of the same day; it was re-keyed on ScheduleManager::dateKey() before release"
  - "the MQTT day-of-week fix was committed twice while the two review branches were stacked (ffce31c and da258a4) and lands once"
  - "a scan stage that re-read a known-good frequency whenever misses built up, to tell a sleeping meter from a wrong frequency, was added and then removed before release: it aborted scans that had not yet found the meter, and a drifting response band left its check point unreliable even after it was pointed at the most recent decode"
  - "two-sided edge bracketing and the full 793 Hz sweep of the resulting window were written, shipped to field test and then replaced by a fixed nine-frequency refinement: field logs showed the bracket was tracking the meter's duty cycle rather than its carrier"
  - "the first refinement implementation clipped its window to the scan range, which shifted the sample grid off the frequency that had just answered, and treated a response it could not reproduce as the end of the scan; both were corrected before release"
  - "per-meter offsets were first loaded only from each meter's own key, so on ESP8266 ESPHome, where preference slots follow first-use order, a reboot could hand a meter another meter's slot and drop its calibration; the legacy key is now always read first so the order is stable. Develop builds whose slots shift lose their calibration once"
  - "initial_read_on_boot could be consumed before the meter reader was initialised, a failed radio init left the radio state at Reading or Idle instead of unavailable and Stop did not cancel a queued confirmation read; all three were Copilot review findings on #163"
  - "the new docs pages gave GPIO 25 as the ESP32 chip select for the MQTT build (it uses the core's SS, GPIO 5), said 0xFF battery and counter bytes were rejected and described adaptive FREQEST tracking as active; the ESPHome README said the v3.5.x offset was not imported"
  - "a local review of #163 found three bugs: the MQTT scheduler re-sent a retained cooldown status every 500 ms once the read window moved from tm_sec == 0 to the whole minute; Stop ended a scan as Aborted, leaving the radio state at Error; the MQTT Diagnostic Report was not refused during a retry sequence as this changelog says. The ESPHome README and the calibration design doc also still described adaptive tracking, bracketing and a first-response tie-break. All were fixed before release"
  - "initial_read_on_boot also waits while another meter's scan holds the radio, since the reader refuses that read and the flag would otherwise be used up (Copilot review on #163). Docs corrected before release: counter wraps from 255 to 0, stored offsets up to ±0.2 MHz, recovery scan re-armed by each scheduled reading, `Confirming new calibration` reported on ESPHome only"
  - "the migration template for Last Month Total first subtracted current_month_usage from the volume whenever the history parsed, so the empty document published at boot made it report the whole meter volume; it is now unavailable until months_available is above 0 (Copilot review on #163). Current Month Usage (total_increasing) had the same problem, so each reboot read as a meter reset, and Last Month Usage showed 0 until two months of history existed; both are now unavailable until the history has the data they need"
scope_summary:
  - "The cumulative history array is removed from the ESPHome history JSON, which had pushed the entity state past Home Assistant's 255-character limit and rendered it unknown"
  - "Frequency calibration is per meter: each entry has its own base frequency, saved offset, sensors and scan controls"
  - "Scans are staged (coarse acquisition, fine fallback, bounded local refinement, verification) and step from the main loop on both targets"
  - "Reset Frequency Offset erases the stored calibration rather than saving a zero, so auto-scan and the calibration quality guard re-arm"
  - "New opt-in to disable automatic scheduled readings on both targets, plus Scan and Stop Scan buttons on the standalone MQTT build"
  - "Scheduler correctness: the configured day of week is honoured on MQTT, reads fire anywhere in the scheduled minute, the schedule waits for a valid clock, and a read deferred by a scan or a cooldown is still taken once the radio is free"
  - "NTP sync no longer blocks the MQTT connect callback on the standalone build"
  - "The host CC1101 simulation gained the FIFOs, so the whole radio read now runs on a desktop against real captured frames"
  - "Multi-meter setups no longer share one base frequency, so each entry's frequency: is honoured; the calibration entities move from radio-global to per meter and must be declared on every entry"
  - "Frequency scans no longer fail on meters that stay silent when asked well below the last frequency they answered on (#179), and the v3.5.x offset is carried into each meter's calibration"
  - "FREQEST no longer moves the frequency offset; adaptive_threshold has no effect"
  - "Readings with the read counter at 0 or 255, or battery reported as 0xFF, are kept (#170)"
  - "New diagnostic sensors show the meter's wake window in local time, and auto-align uses it; ESPHome auto_align_time now works (#185)"
  - "README rewritten as an onboarding guide, reference material moved to docs/"
```

> **⚠️ BREAKING CHANGE** - The ESPHome `history` text sensor no longer carries the cumulative `history` array. Home Assistant templates that read `history.history[...]` require migration (see below). The MQTT / standalone build is unaffected.

### Breaking Changes

- **Cumulative `history` array removed from the ESPHome history JSON** ([#67](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/67)): Home Assistant rejects entity states longer than 255 characters and renders the entity as `unknown`. Thirteen seven-digit cumulative readings pushed the document past that limit, which is why the sensor went unknown. The payload is now:

  ```json
  {"monthly_usage": [16773, 16703, ...], "current_month_usage": 7276, "months_available": 13}
  ```

  The deltas in `monthly_usage` are small enough to always fit. The MQTT build publishes history as an attribute, which has no length limit, so it is unchanged and still carries the full cumulative series.

### Migration Required

- **If you have a template reading `history.history[-1]`** (the newest cumulative snapshot), derive it from the volume sensor instead: `volume - current_month_usage`. The two are equal by definition, since `current_month_usage` is that difference. Updated templates are in `ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md`.
- **If you only use `monthly_usage`, `current_month_usage` or `months_available`**, no action is needed.
- **Multi-meter ESPHome setups must move the calibration entities onto every meter.** `frequency_offset`, `tuned_frequency`, `frequency_estimate`, `deep_scan_button` and `reset_frequency_button` used to be radio-global, and `example-multi-meter.yaml` told you to declare them on the first meter only. They are now per meter, so a YAML carried forward unchanged leaves meters 2 and up calibrating silently with no entities to show it. Copy the block onto each entry; `example-multi-meter.yaml` shows the new layout.
- **No scan is needed after upgrading.** On the ESPHome build each meter adopts the single offset that v3.5.x saved for the radio on first boot, and keeps its own from then on. With several meters each one starts from that same value; run a scan on any meter that reads poorly.
- **ESPHome read times may move.** `auto_align_time` (default `true`) now works, so the scheduled read moves into the meter's wake window after the first scheduled read. Set it to `false` to keep your configured time.

### Added

- **Opt-in to disable automatic scheduled readings** ([#159](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/159)): `DISABLE_SCHEDULED_READINGS` in `include/private.h` (default `0`) and `disable_scheduled_readings` in the ESPHome YAML (default `false`), threaded through `IConfigProvider::areScheduledReadingsDisabled()`. The daily read is skipped; manual and on-demand reads still work, so a meter can be read only when you ask for it. Useful where the utility's own read counter matters, or for a meter you only want to sample occasionally.
- **`Frequency Scan` and `Stop Frequency Scan` buttons on the standalone MQTT build**, on the `everblu/cyble/<serial>/scan` and `.../stop_scan` topics. Scan searches around the saved tuning and widens automatically if nothing answers, which is the cheap first move when a working meter goes quiet; the existing `Deep Frequency Scan` still starts across the full ±150 kHz. Stop cancels at the next transaction boundary and restores the previous tuning, so a scan started by mistake no longer has to be waited out or the device rebooted.
- **A per-meter `scan_button` in ESPHome**, alongside the existing deep scan, reset and stop buttons, and `frequency_estimate` is now a per-meter sensor rather than one shared value.
- **The host CC1101 simulation now models the FIFOs**, so `get_meter_data_for_meter()` runs end to end on a desktop against the captures in `test/fixtures/meter_frames/raw_frames.lst`: wake-up burst, both receive stages, the oversampled decode, the CRC check and the parser, plus the failure modes. Two more host environments, `env:native_cc1101_debug` and `env:native_cc1101_legacy`, build the same suite with `debug_cc1101` and with `DISABLE_GDO2_FIFO_MANAGEMENT`. Adds the `home_003` fixture and its raw capture and tests for the calibration, scheduling and reporting paths this release touched.
- **Sensors for the meter's wake window in real local time** ([#185](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/185)). The meter reports its wake and sleep hours on its own clock, which is often wrong (drift, no summer time, another zone). Each read now compares that clock with the device's time and publishes, as diagnostic entities on both builds: Wake Time (Local), Sleep Time (Local), Next Wake, Next Sleep and Meter Clock Offset (minutes). MQTT topics are `wake_time_local`, `sleep_time_local`, `next_wake`, `next_sleep` and `meter_clock_offset`; ESPHome keys are `wake_time_local`, `sleep_time_local`, `next_wake_time`, `next_sleep_time` and `meter_clock_offset`. Without a meter clock in the frame the meter's hours are used as they are and no offset is published. Without a set device clock (a manual read before time sync) only the local wake and sleep times are published.

### Changed

- **ESPHome history sensor always publishes a parseable document** ([#67](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/67)): a reading that decoded no history, and the state published at boot, are now a valid empty document rather than `unavailable`, so templates parsing the JSON never see `unknown`. History is published on every successful read, so a read without history clears the sensor rather than leaving the previous reading's payload in place.
- **Per-meter ESPHome calibration:** each meter has independent base frequency, saved offset and frequency sensors. Add Scan, Deep Scan, Reset and Stop buttons to each entry. Reads reapply that meter's tuning; another meter cannot reset or cancel an active scan. On first boot after upgrading each meter adopts the offset v3.5.x saved for the radio, and Reset Frequency Offset removes that old value too, so a reset still sticks after a reboot ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)).
- **Staged scans in both targets:** wide acquisition uses nominal 10 kHz jumps, with one nominal 2.5 kHz fallback pass if empty. From the first response the scanner samples nine settings spanning ±9.5 kHz, twice each, ranks decode reliability before FREQEST, and confirms the candidate before saving. Among equally good samples the latest wins, so verification reads close to the last frequency that answered: some meters stay silent when asked about 9.5 kHz below it ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)). A response that cannot be reproduced is treated as a false start and the sweep carries on from where it left off, up to twice per scan. Local recovery, and the Frequency Scan button, start at the saved tuning, step outward and widen if empty. MQTT scans now step from the main loop rather than blocking it, so Wi-Fi and MQTT stay serviced for the duration.
- **Calibration safeguards:** cancelled or unsuccessful scans restore previous tuning, radio faults abort, first-time calibration requires verification, and stored offsets are accepted up to ±200 kHz (already in v3.5.3), beyond the ±150 kHz scan range so an offset refined at its edge survives a reboot (#158). Frequency-word conversion now rounds to the nearest register value. FREQEST is captured at data-frame sync rather than after decoding and logging.
- **Confirmation read after a scan verifies a tuning:** a scan only reaches its verified outcome by decoding frames, so the meter is awake at that moment. Previously the reader published the new offset and went idle, leaving a recovery scan to sit out the full `retry_cooldown` on a calibration that had just been proven to work. It now takes one read on the tuning it verified, reported on ESPHome as `Confirming new calibration`. It is a single attempt: a miss ends the failure streak rather than starting a fresh retry cycle, and does not trigger another scan. A scan started by a failed read takes that reading even when it re-confirms the offset already stored, since the meter has just answered either way; a scan you press yourself queues nothing when the offset is unchanged. Both builds, and the MQTT build republishes `tuned_frequency` after every scan.
- **The frequency offset is no longer adjusted from the radio's frequency estimate (FREQEST)** ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)). Read at frame sync it shows -1 or 0 at any tuning, so it cannot follow drift; v3.5.x read it after the frame, where it sat near its limit and moved the offset about 7 kHz per read. `adaptive_threshold` (ESPHome) and `ADAPTIVE_THRESHOLD` (MQTT) now have no effect. The Frequency Estimate sensor is still published.
- **Auto-align uses the meter's wake window corrected for its clock error** ([#185](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/185)), to the minute, instead of treating the meter's hours as local time. If your meter's clock is out, the aligned read time will move.
- **README rewritten as a short landing page** with a step-by-step onboarding guide (meter label to Energy dashboard) and a flowchart. Reference material moved to new pages: `docs/HARDWARE.md`, `docs/MQTT_FIRMWARE.md`, `docs/MQTT_TOPICS.md`, `docs/HOME_ASSISTANT.md`, `docs/TROUBLESHOOTING.md` and `docs/FRAME_VALIDATION.md`.

### Fixed

- **Valid readings are no longer discarded when the meter's read counter wraps through 255 and 0** ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)), **or when the meter reports battery life as 0xFF** ([#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170)). An unreported battery shows as unknown on ESPHome; the MQTT build skips the `battery` topic and the JSON payload carries -1.
- **ESPHome `auto_align_time` had no effect** ([#185](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/185)). It was accepted in the configuration but the scheduled read time was never moved into the meter's wake window. It now is, after each scheduled read, and Reading Time (UTC) shows the aligned time, including after Home Assistant reconnects.
- **Documentation statements that no longer matched the firmware:** the first-boot frequency scan is off in `private.example.h`, auto-align uses the start of the wake window in the example file, the read counter wraps from 255 to 0, MQTT history is published as `liters_attributes` (there is no `history` topic), frames are 124 bytes, and leading zeros in the meter serial are accepted. In the ESPHome docs the CC1101 is the 433 MHz version (not 868/915 MHz), battery life is in months, ESPHome 2026.1.0 is the minimum and `time_start`/`time_end` are text sensors.
- **One unlucky recovery scan no longer disables automatic recovery for good.** The scan that follows a failed read was armed again only by a successful read. Meters answer on their own schedule, so a scan that swept while the meter happened to be silent found nothing, and from then on the firmware retried the old frequency every day without ever scanning again. The drift the scan exists to correct could then only be cleared by pressing Scan by hand. Each scheduled reading now arms one fresh attempt, so a genuinely unreachable meter (a flat battery, say) still costs at most one scan per scheduled reading. Both builds.
- **A meter that goes quiet and returns on its usual frequency is now read straight away.** The reading owed after a recovery scan was taken only when the scan changed the stored offset, so a meter that came back on the tuning already saved was left unread until the hour-long cooldown expired, despite having answered repeatedly during the scan moments earlier. Both builds.
- **Reset Frequency Offset now clears the stored calibration instead of saving a zero.** A stored zero still counts as calibrated, so a reset meter could not start a first-boot automatic scan, and any frequency a later scan found had to beat that zero in the stored-calibration quality guard. The value is now erased. If flash refuses the erase, the offset is left alone and the reason is published to the Last Error sensor rather than reporting a silent success. Both builds ([#104](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/104)).
- **A frequency scan no longer maps the meter's duty cycle and calls it a response band.** From the first successful decode the scanner used to walk outwards until five consecutive misses closed each edge, then sweep everything between them at 793 Hz. That assumes a miss means the tuning is wrong. It does not: the meter decodes over a span far wider than the scan's resolution, and a miss almost always means the meter was not transmitting at that moment. A field log shows the consequence: the same setting, 433.819061 MHz, read `reads=0 RSSI=-107` at 18:31:55 and `reads=189 RSSI=-79` ninety seconds later. The scan mapped a 171 kHz "band", queued a 25 minute sweep of it, and set an upper edge that excluded the frequency the meter was known to answer on. Acquisition is unchanged; from the first response the scanner now samples four steps either side at 2.380 kHz, twice each, and goes straight to verification. The window is clipped in whole steps, so a response near the end of the scan range is still sampled rather than having the grid shifted off it, and a response that refinement cannot reproduce resumes the sweep instead of ending the scan. Cost after the first response is fixed at around 20 reads instead of scaling with the width of the band. Both builds ([#104](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/104)).
- **Pressing Stop on the wrong meter no longer appears to do nothing.** One CC1101 is shared, but each meter has its own Stop button and only the meter that started a scan can cancel it. The other meters now log and publish `Scan belongs to meter NN-NNNNNN - use that meter's Stop button` to their Last Error sensor instead of silently ignoring the press. ESPHome multi-meter setups only.
- **Frame hex dumps are suppressed during a frequency scan.** `debug_cc1101: true` made every scan step dump the raw and decoded frames, which is what the scan's own log suppression was meant to prevent; the hex dumper wrote to the log directly and escaped it. One reported scan log was 35% frame dumps. High-level scan progress is unchanged.
- **The fine sweep window in the log now matches the window actually swept.** It reported the bracket edges rather than the sweep bounds, understating each end by one bracketing step (~2.4 kHz). The bracketing stage has since been replaced, and the refinement logs the window it samples.
- **A multi-meter setup no longer has one meter's `frequency:` silently overwrite every other meter's.** `FrequencyManager::begin()` was called once per entry against a single global base frequency, so whichever entry initialised last decided the frequency for all of them, and a scan always swept around that value rather than the triggering meter's. This was documented as a limitation in v3.4.0 and as a warning in `example-multi-meter.yaml`; each meter now keeps its own base frequency, and the warnings are gone.
- **The standalone build re-ran the startup deep scan on every boot when the stored offset was genuinely 0.0 kHz.** `main.cpp` inferred "nothing stored" from `offset == 0.0f`, so a device whose crystal is on spec never recognised its own saved calibration and spent roughly two minutes scanning before every connection to MQTT. It now asks `FrequencyManager` whether a calibration was actually stored. ESPHome already used that flag.
- **The standalone build ignored the configured reading schedule's day of week.** `main.cpp` never called `ScheduleManager::setSchedule()`, so a `DEFAULT_READING_SCHEDULE` of, for example, weekdays only was printed in the logs and published in Home Assistant discovery while the reading day was still picked from the default. ESPHome was unaffected.
- **An unrecognised reading schedule is now reported rather than silently never matching.** A schedule string that matched none of the presets or weekday names made `isReadingDay()` return false for every day, so the device simply never took a scheduled reading and said nothing about why. It now logs `Unknown reading_schedule '<value>'; skipping scheduled read.` The ESPHome schema already rejects an invalid value at config time, so this affects the standalone build in practice.
- **A scheduled read could be lost for the whole day.** Both schedulers fired only when a poll happened to observe `tm_sec == 0`, a one-second window per day, so a blocking read, a frequency scan or a Wi-Fi reconnect spanning that second silently skipped the day's reading. The read now fires anywhere inside the scheduled minute, latched to one occurrence per day.
- **The schedule no longer latches on an unset clock or while a scan owns the radio.** `onScheduled()` waits for a plausible epoch before matching, so the 1970 clock at boot cannot satisfy a 00:00 schedule and consume that day's read. Both schedulers now defer instead of latching during a frequency scan, where the read would previously have been dropped and lost until the next day. A deferred occurrence is remembered rather than only retried while the scheduled minute is still current: a staged scan, or the hour-long cooldown after a failed read, easily outlasts that minute, and the day's read is now taken as soon as the radio is free. The once-per-day latch is keyed on the full date rather than `tm_yday`, which restarts at 0 every January and suppressed the next year's occurrence of the same day.
- **NTP sync no longer stalls the MQTT connect callback** on the standalone build. It spun in a `delay()` loop for up to 10 seconds waiting for the clock on every reconnect, holding up `mqtt.loop()` and `ArduinoOTA.handle()` with it. `configTzTime()` is now kicked off and the callback returns; a non-blocking poll in `loop()` watches the clock and logs the outcome once.
- **A very weak signal was reported as "too strong".** The dBm conversion returned `int8_t`, but the weakest readings map below -128 dBm (register value 128 converts to -138), which wrapped to a positive number and satisfied the `> -50 dBm` near-field saturation heuristic. The conversion, the diagnostic struct field and the local variables are now `int`, and the function is declared in `cc1101.h` so the boundary tests can cover the whole 0-255 register range.
- **ESPHome configurations without `api:` never took a scheduled reading.** Scheduled reads wait until Home Assistant is connected. Only an API connection opened that gate, so a device publishing over MQTT alone (or nothing) only read when asked. Without `api:` the gate is now opened once the reader starts. Affected v3.5.2 and v3.5.3.
- **The ESPHome manual-read and deep-scan buttons are guarded like the others.** They only null-checked the meter reader, unlike the scan and reset buttons, which also require an initialised radio and reject a press while a scan or read is already running. A deep scan could therefore be launched on an unconfigured or busy radio. The standalone build's `Reset Frequency Offset`, `Deep Frequency Scan` and `Diagnostic Report` commands are now guarded the same way, so clearing the calibration or probing the radio part way through a scan or a retry sequence is rejected instead of acted on.
- **The `Status` text sensor in `example-advanced.yaml` was missing the `id` its own `on_value` automation refers to**, so the example failed to compile as published.
- **The release workflow no longer interpolates its `workflow_dispatch` tag input into a shell command.** The tag and version are passed through the environment and the input is validated against the `v*.*.*` shape, closing a script-injection path open to anyone able to trigger the workflow.

### Removed

- **`averageMonthlyUsage`** from `HistoryStats` and `calculateStats()`. It divided the total usage by `monthCount + 1`, counting the phantom oldest month (whose usage is always 0) as a period, so the figure was wrong. Nothing read it: it was never published over MQTT or the ESPHome API, and the only consumer was a unit test that asserted the buggy result and so locked the defect in. Rather than invent a definition for an undocumented metric, the field is gone.
- **`echo_cc1101_version()` and `show_cc1101_registers_settings()`** from the CC1101 driver. Both dumped register state to the serial log, and neither had a caller anywhere in the firmware. Being non-`static` with no declaration in `cc1101.h`, they raised no unused-function warning and were compiled into every build of both targets. `cc1101_print_diagnostic_report()` already reports the part number, version and key registers in a form meant for pasting into a bug report.

## [v3.5.3] - 2026-11-30

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: hotfix/v3.5.3
includes_prs: [184]
scope_summary:
  - "A frequency offset moved past 150 kHz by adaptive tracking now survives a reboot (#158)"
  - "Saved offsets are accepted up to +/-200 kHz; the deep scan still sweeps +/-150 kHz"
```

### Fixed

- **An offset that adaptive tracking moves past 150 kHz now survives a reboot** ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)). v3.5.2 accepted saved offsets up to ±150 kHz, the same as the deep scan. A meter found near the edge of the scan could then be nudged past it by adaptive frequency tracking after a good read (146.149 kHz to 150.910 kHz in the report). The new value was saved, rejected at the next boot with `out of range [-0.15, 0.15]`, and every read failed until another deep scan. Saved offsets are now accepted up to ±200 kHz, adaptive tracking stops at that limit and an offset outside it is never saved. Reported with logs by @rommess.

## [v3.5.2] - 2026-11-30

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: hotfix/v3.5.2
includes_prs: [178]
scope_summary:
  - "Bug fixes backported to v3.5.x while v3.6.0 is held for a stability investigation of develop"
  - "Saved frequency offsets between 100 and 150 kHz now survive a reboot (#158)"
  - "The standalone ESP32 build can save its frequency offset at all (#173)"
  - "An ESPHome configuration without an api: section now starts the meter reader (#171)"
```

### Fixed

- **A frequency offset between 100 and 150 kHz now survives a reboot** ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)). The deep scan sweeps ±150 kHz, but a stored offset was only accepted on load if it was within ±100 kHz. A meter that needed, say, 140 kHz was found and read once, then the offset was discarded at the next boot with `Invalid freq_offset value ... out of range [-0.10, 0.10]` and every read failed until the next scan. The load range now matches the scan range. Diagnosed and tested on hardware by @nlandeker; reported by @romek2000 and @rommess.
- **The standalone ESP32 build saves its frequency offset** ([#173](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/173)). The magic number was stored under a separate `freq_offset_magic` key, which is longer than the 15 characters ESP32 NVS allows, so the save failed with `KEY_TOO_LONG` while the log still reported success. After a reboot the offset was rejected as `magic mismatch`. The magic number and offset are now stored together in one entry under the original key, and over-long keys are refused with an error. Nothing needs migrating because the old layout never saved successfully. Reported by @carbon-astatine. The ESP8266 and ESPHome builds were not affected.
- **ESPHome configurations without an `api:` section now start the meter reader** ([#171](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/171)). Start-up waited for a Home Assistant API connection, and that code is compiled out when there is no `api:` section, so the radio was never initialised: the carrier read 0 MHz and scans failed with `Radio init callback not set`. Without the API the meter reader now starts once the network is connected. Diagnosed by @DenisMartin0.

### Changed

- **CI compiles a configuration without `api:`** (`test.esp8266-no-api.yaml`, MQTT only) so the start-up path for #171 stays covered.

## [v3.5.1] - 2026-11-30

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: hotfix/esphome-device-relation
includes_prs: [176]
scope_summary:
  - "No firmware behaviour changes; the version string is the only source change"
  - "ESPHome 2026.11 made `relation:` required on sub-devices, so the multi-meter example stopped validating"
  - "Every ESPHome example now passes `esphome config` on current ESPHome; four had been failing for some time"
  - "CI now validates the examples, covers sub-devices and runs weekly against the newest ESPHome on main and develop"
```

### Fixed

- **The multi-meter example works with ESPHome 2026.11 and later.** ESPHome 2026.11 made `relation:` a required option for sub-devices under `esphome: devices:`, so `example-multi-meter.yaml` failed with `'relation' is a required option for [devices]`. Each meter device now has `relation: via`, because each meter is separate hardware reached over RF. Older ESPHome versions reject the key, so the example sets `min_version: 2026.11.0`. Existing multi-meter configurations need the same one-line change per device.
- **The other ESPHome examples validate again.** `example-water-meter.yaml`, `example-advanced.yaml`, `example-nano-esp32.yaml` and `example-gas-meter-minimal.yaml` used the pre-2024.6 `ota:` form without `platform: esphome`, which ESPHome rejects. The Nano ESP32 example also had `platformio_options` under `esp32:` instead of `esphome:`, and the advanced example set the global log level below the component's `DEBUG` level and referenced a `meter_status` id that was never declared.

### Changed

- **CI checks what users copy.** A new `example-configs` job runs `esphome config` on every `ESPHOME/example-*.yaml`, pointed at the checked-out component by `.ci/esphome/prepare_examples.py`. Previously the examples triggered the workflow but were never validated.
- **CI covers sub-devices.** New `test.esp8266-multi.yaml` declares two meters on one radio, each under its own `relation: via` sub-device. It fails without `relation:`.
- **CI runs against the newest ESPHome weekly**, on `main` and on `develop`, so a breaking ESPHome release is caught even when nothing in this repository has changed.
- **The ESPHome CI jobs use Python 3.13.** ESPHome 2026.7 and later need Python 3.12 or newer, so on Python 3.11 CI had quietly kept installing ESPHome 2026.6.5 and never tested a current release.
- **The ESP32 and memory-size builds no longer pass `-v` to PlatformIO.** PlatformIO Core 6.2.0 fails verbose ESP32 builds with `TypeError: unsupported operand type(s) for +: '_Null' and 'str'` ([platformio-core#5516](https://github.com/platformio/platformio-core/issues/5516)).
- **`research/` is ignored by Git.** It holds third-party APKs and private correspondence used for protocol research.

## [v3.5.0] - 2026-07-31

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [151, 152, 153, 154]
notable_superseded_work:
  - "the diagnostic report body was first written inline in the ESPHome component, then moved into the shared CC1101 driver so the MQTT build could emit a byte-for-byte comparable block"
  - "the GDO0 self-test verdict was first a boolean defaulting to 'passed'; it became tri-state before release so a report taken before cc1101_init() cannot vouch for a check that never ran"
  - "dump_config() was expanded into a single oversized ESP_LOGCONFIG call in #151, which truncated on real hardware; it was split across several calls before release"
scope_summary:
  - "New Diagnostic Report button on both the ESPHome and MQTT builds, printing one copy-pasteable block of pin config, live SPI self-test, key CC1101 registers and GDO line levels"
  - "New GDO0 wiring self-test in cc1101_init(), catching a gdo0_pin pointed at the wrong GPIO that previously failed silently as noise 'reads'"
  - "The SPI link self-test moved into setup() and its result added to dump_config(), which now also reports actual GPIO numbers"
  - "Frames whose length byte exceeds the decoded payload are rejected instead of accepted unchecked, with a distinct truncation message"
  - "The ESPHome component now requires ESPHome 2026.1.0 or later, enforced during config validation"
  - "GitHub releases no longer carry prebuilt firmware binaries; users build from source with their own private.h"
```

### Breaking Changes

- **The ESPHome component now requires ESPHome 2026.1.0 or later.** `dump_config()` and the new diagnostic report print their pin assignments through `GPIOPin::dump_summary(char *, size_t)` and `GPIO_SUMMARY_MAX_LEN`, which first shipped in that release. Config validation enforces the floor with `cv.require_esphome_version()`, so an older install now fails during validation with a clear message instead of part-way through the C++ compile. The standalone PlatformIO build is unaffected.
- **A frame whose length byte claims more bytes than were decoded is now discarded.** Previously `radian_validate_crc()` returned "valid" without verifying anything in this case, so a truncated or misaligned capture bypassed the only integrity gate on the radio path and left the downstream parser sanity checks to catch the damage. If a meter's frames are consistently truncated, this turns intermittently-corrupt readings into no readings, so the failure is now logged distinctly: `Frame truncated: length byte claims N bytes, only M decoded - the CRC trailer was never received` rather than the generic CRC message, which sent people looking at the aerial and the frequency. The captured `home_001` test fixture is one of these frames and is now marked `crc_valid=0`; parse coverage for the same meter comes from the complete `home_002` frame.

### Added

- **`diagnostic_report_button`**: a new optional button that logs a single copy-pasteable block containing the configured CS/GDO0/GDO2 pins, a live SPI link self-test, the key CC1101 registers (PARTNUM, VERSION, MARCSTATE, FREQ2/1/0, MDMCFG4/3/2, PKTCTRL0), RSSI/LQI and the current GDO0/GDO2 line levels. It deliberately does not require the meter reader to be initialised, because the most common reason to press it is that the radio never came up.
- **`Diagnostic Report` MQTT button**: the standalone MQTT build exposes the same report as a Home Assistant button and on the `<base>/diagnostic_report` topic (payload `report`). The report body was moved into the shared CC1101 driver, so both integrations print byte-for-byte comparable blocks and a bug report needs only one set of instructions. As well as going to the serial / WiFi serial log, the report is published retained to `<base>/diagnostic_report_state` and surfaced as a `Diagnostic Report` sensor whose state is the time it was taken and whose `report` attribute holds the text, so it can be read from Home Assistant without a serial cable. A Home Assistant state is capped at 255 characters, hence the attribute.
- **GDO0 wiring self-test**: `cc1101_init()` now checks that GDO0 reads LOW while the radio is IDLE, mirroring the existing GDO2 self-test. The pin is configured with a pull-up, so a wrong or unconnected GPIO reads HIGH. Previously a mis-assigned `gdo0_pin` failed silently in a way that resembled success: every sync-word wait returned immediately, producing `GDO0 triggered at 0ms` and "received" frames that were only noise. The verdict is exposed through `cc1101_collect_diagnostics()` and shown in the diagnostic report, so a fault that appears mid-life is visible rather than only at the first boot after a miswire.

### Changed

- **The SPI link self-test now runs during `setup()`**, not on the first Home Assistant connection. A stuck MISO or a wrong `cs_pin`/`miso_pin` is a hard wiring fault, and users typically capture only the boot log, which previously contained no evidence of it.
- **`dump_config()` reports the actual GPIO numbers** for the CS, GDO0 and GDO2 pins instead of just `configured`, and adds the RX attenuation setting and the SPI link self-test result. Support requests usually consist of this block alone, which could not be checked against a board pinout without the numbers.
- **The SPI write/read-back probe restores the sync word it borrowed.** `SYNC1`/`SYNC0` are the scratch pair, and the last pattern written is `0x55`/`0xAA`. `cc1101_init()` rewrites them immediately afterwards, but `cc1101_collect_diagnostics()` runs against a configured, listening radio, so without the restore the operational sync word silently became `0x55AA`.
- **The diagnostic snapshot parks the radio for the probe and puts it back.** The datasheet requires IDLE when programming `SYNC1`/`SYNC0`, and `cc1101_init()` ends in `cc1101_rec_mode()`, so the button is normally pressed on a radio sitting in RX. `cc1101_collect_diagnostics()` now captures `MARCSTATE` first, strobes `SIDLE` for the probe and re-enters RX afterwards if that is where the radio was; without it, asking for a report would have left a listening receiver deaf.
- **The GDO0 self-test verdict distinguishes "not run" from "passed".** The report works without the meter reader, so it is usually taken when the radio never came up, which is exactly when `cc1101_init()` and therefore the self-test have not run. Reporting `passed` there cleared GDO0 of a fault that was never checked. The same applies to the GDO0/GDO2 line levels, which are now reported as unknown until the pins have been given a mode rather than sampling a floating input.
- **The GDO0 warning is re-armed when the test passes.** It is still rate-limited so a frequency scan (which calls `cc1101_init()` per step) does not repeat it dozens of times, but a connection that starts failing hours into a run is now logged rather than swallowed by a boot-time one-shot.
- **`MARCSTATE` is reported by name** in the diagnostic report. As a bare number a state such as `0x11` reads as a fault, when it is usually just a receiver parked with nothing draining the FIFO (`RXFIFO_OVERFLOW`).
- **The diagnostic report decodes `FREQ2/1/0` into the actual carrier frequency** and prints it alongside the configured base. The two differ by whatever calibration offset is in effect, so reporting only the configured value hid a ~31 kHz discrepancy that could otherwise be spotted only by doing the register arithmetic by hand.
- **Standalone MQTT publishes no longer build their topics as Arduino `String`s.** A single read published around 20 topics as `String(mqttBaseTopic) + "/suffix"`, allocating and freeing two heap blocks each time and fragmenting the ~40 KB ESP8266 heap over the life of the device. A `publishSub()` helper formats the topic into a stack buffer instead, consistent with how the rest of the file already builds topics.
- **`StorageAbstraction::clearAll()` logs a warning on ESPHome** instead of silently returning `false`, so a factory-reset caller can tell the difference between a failure and a no-op. ESPHome's preference API has no bulk-erase primitive; individual keys must be cleared with `clearKey()`.
- **GitHub releases no longer build or attach prebuilt firmware binaries.** The release workflow previously built five board variants and attached the `.bin` files. Those builds used a placeholder `private.h`, so the binaries could never contain a working meter serial, Wi-Fi credentials or MQTT settings, and flashing one produced a device that could not read anything. Users build from source with their own `private.h`, which is what the README has always instructed. This removes the build matrix from `.github/workflows/release.yml` and shortens the release run considerably.

### Fixed

- **`dump_config()` was truncated mid-line on real hardware.** It emitted the whole block as a single `ESP_LOGCONFIG` call, which ran to roughly 480 characters once the RX attenuation, CS pin and SPI self-test lines were added. The logger truncates a message at its transmit buffer (512 bytes including the line header), so the block stopped at `SPI Link Self-Test: PASSED (P` and lost the PARTNUM/VERSION values, i.e. exactly the field that was added so support requests would carry it. It is now split across several calls, the same way the diagnostic report already was.
- **The unbounded `sprintf()` building the standalone `/json` payload** is now `snprintf()`, matching the rest of `src/main.cpp`.

### Removed

- **Dead diagnostic code in the CC1101 driver:** `cc1101_wait_for_packet()`, `cc1101_check_packet_received()` and `is_look_like_radian_frame()` had no callers and were not part of the `cc1101.h` public API. They also held the only unbounded call into the hex-dump helper. The live receive path is `receive_radian_frame()` and is unchanged.
- **The unreachable carry branch in `setMHZ()`.** `freq0` is a `byte`, so `if (freq0 > 255)` could never be true; the loop above it already subtracts a whole FREQ1 step before `freq0` can reach 256.

## [v3.4.0] - 2026-07-30

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: main
includes_prs: [144, 146, 147, 150]
notable_superseded_work:
  - "the non-blocking deep scan fix (issue 133) was merged separately into develop as #145 and into main as #144 plus #146; this release ships the main-side history, and develop is fast-forwarded to match afterwards"
scope_summary:
  - "The deep frequency scan is stepped from the main loop instead of blocking it, so the Stop Reading button can abort a manual scan"
  - "cc1101_init() now runs a write/read-back self-test over SYNC1/SYNC0 before trusting the radio, catching a stuck or undriven SPI bus that previously looked like a healthy connection"
  - "Frequency scan log lines name the meter being interrogated and the configured frequency, so a multi-meter setup with mismatched frequency: values is visible in the log"
  - "New env:native_cc1101 host test environment links the real CC1101 driver against a simulated register file with injectable SPI bus faults"
```

### Added

- **Frequency scan logging now names the meter being interrogated and reports the scan centre alongside that meter's configured frequency.** In a multi-meter setup (several `everblu_meter:` entries sharing one CC1101), *which meter answers* a scan is per-entry, but *which frequency range is swept* is a single value shared by every entry, set by whichever entry's `setup()` ran last. `performFrequencyScan()` and the auto-scan-on-failure warning now log the meter code and gas/water type, so a mismatch between the swept centre and an entry's configured `frequency:` is visible in the log instead of silently narrowing the scan window away from the carrier. `ESPHOME/README.md` gains a "Frequency scans in multi-meter setups" section documenting the per-meter/global split and warning that every entry sharing a radio must use the same `frequency:` ([#147](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/147)).
- **`cc1101_init()` verifies the SPI link before trusting anything the radio reports.** The previous check only rejected a `VERSION` register read of `0x00` or `0xFF`, so a MISO line stuck at any other constant, floating, or held by another device on a shared bus passed, and every later read of `RSSI`, `LQI`, `MARCSTATE` and the RX FIFO returned that same byte, looking like a plausible but wrong reading. A write/read-back self-test over `SYNC1`/`SYNC0` with two complementary bit patterns runs first: a constant or undriven MISO cannot follow both, which also catches a missing device, a wrong `miso_pin`, a board bus-routing multiplexer left in the wrong position, and a second SPI device holding the line. Failure is fatal (`radio_connected` stays `false`) with a log message naming the likely cause. A device that answers correctly but inconsistently across repeated reads gets a warning instead of a hard failure, and an unrecognised-but-stable silicon revision (not `0x04` or `0x14`) is now accepted with a warning rather than rejected outright ([#150](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/150), fixes [#148](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/148)).
- **`env:native_cc1101`**, a new PlatformIO host test environment that links the real `src/core/cc1101.cpp` against a simulated CC1101 register file instead of the usual `FakeRadio` seam, with fault injection over MISO (stuck-at-any-constant, absent device, unstable bus). `test/native_shims/SPI.h` routes `SPI.transfer()` to a pluggable handler so the self-test above is exercised against the faults it exists to catch.

### Changed

- **The deep frequency scan is now stepped from the main loop instead of blocking it** ([#133](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/133)). `FrequencyManager` gained `beginDeepFrequencyScan()`, `isScanInProgress()` and `loopScan()`, which advance the sweep one frequency at a time and keep all of the previous window-map, zoom, post-lock verification and quality-guard behaviour. `MeterReader::loop()` drives the scan, so the ESPHome API keeps being serviced and the Stop Reading button now aborts a manual scan at the next step boundary rather than being buffered until the whole scan finishes. The auto-scan after a failure streak is started the same way. `performDeepFrequencyScan()` is kept as a blocking wrapper for the standalone MQTT build, so its behaviour is unchanged ([#144](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/144), [#146](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/146)).
- The radio state reports `Frequency Scanning` while a manual deep scan runs, and returns to `Idle` when it ends.

## [v3.3.0] - 2026-07-28

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [139, 140, 141, 142]
notable_superseded_work:
  - "PRs 137 and 138 were closed unmerged; the read-failure classification and the frequency-scan stack-corruption fix they carried shipped via the develop rollup in 142"
  - "the three-way failure classification from 138 was widened to four cases in 141 with the addition of NotAttempted"
scope_summary:
  - "ESP8266 static RAM cut from 82.5% to 58.7% by holding log strings in flash and compiling out the WiFi serial monitor"
  - "Failed reads are classified into four causes, each with the matching remedy"
  - "Four memory-safety and scheduling bugs found by the new host test suites, including a stack overrun and a stack corruption during frequency scans"
  - "Host-runnable test suites for MeterReader, FrequencyManager, meter history, the transmit path and the ESPHome publisher"
  - "ESPHome RSSI percentages now use the shared conversion, so published values shift"
```

### Added

- **Host-runnable test suites covering the service layer.** The embedded unit suite now builds and runs on the host, and new native suites exercise `MeterReader`, `FrequencyManager`, `MeterHistory`, the CC1101 transmit path and `ESPHomeDataPublisher`. A new `env:native_esphome` PlatformIO environment compiles the shared sources the way the ESPHome external component does (`USE_ESPHOME` defined, source folders flattened onto the include path) against recording sensor stubs in `test/native_esphome/`, which covers the publisher code that is otherwise `#ifdef`'d out of the MQTT build. Link seams for the CC1101, offset storage and the WiFi serial mirror live in `test/native_fakes.{h,cpp}`, and `test/native_shims/Arduino.h` supplies the minimal Arduino surface the service code needs. Both native environments build with `-fstack-protector-all`, which is what turned the hex-dump overrun below from silent corruption into a test failure ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139)).
- **`scripts/run-tests.ps1`**, which runs the same checks as CI locally (native tests, firmware builds, the ESPHome Python tests and ruff), plus `scripts/requirements-dev.txt` pinning the Python tooling those checks need.
- **A release process skill for Copilot** at `.github/skills/release/SKILL.md`, describing the end-to-end version bump, changelog, release notes, validation and tagging workflow, along with a second code review prompt under `.github/prompts/`.

### Changed

- **Log format strings are now held in flash rather than DRAM on ESP8266.** `TS_PRINTF`, `TS_PRINTLN` and the `LOG_D`/`LOG_I`/`LOG_W`/`LOG_E`/`LOG_V` macros route through `printf_P(PSTR(...))` and `println(F(...))`, and the remaining bare `Serial.print*` banner lines in `main.cpp` use the same helpers. A string literal otherwise lands in `.rodata`, which on ESP8266 is DRAM, not flash. Static RAM drops a further 10.2 percentage points. Output is unchanged. Note for contributors: on ESP8266 these macros now require a compile-time literal format string, so `TS_PRINTF(someCharPointer)` will not compile; use `TS_PRINTF("%s\n", someCharPointer)`. ESP32 and the native host build keep the plain form ([#140](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/140)).
- **The WiFi serial monitor is now compiled out entirely when `WIFI_SERIAL_MONITOR_ENABLED` is `0`** (the default). The flag previously only skipped the calls to `wifiSerialBegin()`/`wifiSerialLoop()`, so the 8 KB transmit ring buffer, the 1 KB `printf` scratch buffer and the `WiFiServer`/`WiFiClient` objects were linked in regardless. Setting the flag to `1` restores the previous behaviour and its 8904-byte cost. When disabled, `Serial` is no longer remapped through the mirror and resolves to the hardware UART, and nothing named `WiFiSerial` is declared; use `Serial`, which the header remaps to the mirror when the monitor is on. ESPHome builds, which never enabled the monitor, also drop the unused buffers ([#140](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/140)).
- **`WIFI_SERIAL_MONITOR_ENABLED` in `private.example.h` is now wrapped in `#ifndef`** so a build can override it with `-DWIFI_SERIAL_MONITOR_ENABLED=1` without a macro redefinition. The ESP8266 CI matrix uses that to build the HUZZAH target both with and without the monitor, and `env:native` pins it on so the mirror and its host fakes stay compiled. If you carried an older `private.h` forward, add the same `#ifndef` guard to keep command-line overrides working.
- **Combined effect of the two items above on ESP8266 static RAM: 82.5% to 58.7% of the 81920-byte budget** (67604 to 48092 bytes, a 19512-byte saving). With the WiFi serial monitor enabled the figure is 69.6%, down from 82.5%.
- **Failed reads now report which of four causes applied**, instead of always reporting `"No meter response (asleep/out of range/wrong Year/Serial)"`: no reply at all, a reply that failed CRC (marginal RF link), a reply that passed CRC but carried invalid meter fields, or a read the radio never attempted because the meter identity is unusable. Status, error and log messages point at the matching remedy. `tmeter_data` gains a `failure` field (`ReadFailure` enum); the classification is sticky across a retry sequence, and both builds report it. Note that the retry messages report the symptom of the attempt that just failed, while the final message reports the most informative symptom of the whole sequence ([#138](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/138), [#141](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/141)).
- **A missing or malformed `METER_CODE` no longer reports a radio symptom.** `get_meter_data()` returns without keying the transceiver when `METER_CODE` is undefined or fails to parse, and when it is called on an ESPHome build that should use `get_meter_data_for_meter()`. Those paths now classify as `ReadFailure::NotAttempted` and report `"Meter identity not configured - check METER_CODE"` rather than advising the user to check distance and antenna placement ([#141](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/141)).
- **Hex dumps of long buffers wrap instead of overrunning.** `show_in_hex_one_line()` and `show_in_hex_one_line_GET()` (modes 2 and 3) previously described a single logical line whose length grew with the buffer; they now wrap at the 256-byte line buffer, so a long frame is logged across several lines rather than one. See the matching entry under Fixed.
- **ESPHome RSSI percentage values will change on upgrade.** The ESPHome publisher carried its own copy of the dBm-to-percentage conversion, mapping -120..-50 dBm onto 0-100%, while the shared helper in `utils.cpp` maps -120..-40 dBm. The same reading was therefore logged as one figure and published to Home Assistant as another: -70 dBm appeared as 62% in the device log and 71% in the `rssi_percentage` sensor. Both now use the shared helper, so ESPHome values drop slightly (-70 dBm now reports 62%, -50 dBm now reports 87% instead of 100%). Expect a one-off step down in Home Assistant history, and retune any automation thresholds set against that entity. MQTT values and the LQI percentage are unchanged ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139)).
- **The ESP32 environments are pinned to `espressif32@6.12.0`** (arduino-esp32 2.0.x). Later releases of the platform ship arduino-esp32 3.x, which drops the implicit `WiFi.h` include that `EspMQTTClient` relies on, so the MQTT build failed with `'WiFi' was not declared in this scope`. The pin should be removed once the MQTT client dependency supports arduino-esp32 3.x.
- **Ruff no longer lints Python code fences inside Markdown.** Ruff 0.16 began formatting them, and the docs deliberately carry abbreviated, illustrative and "before" snippets that are not meant to be formatter-clean. `esphome` is also now declared as third-party, because on a case-insensitive filesystem ruff's first-party detection matched the repository's own `ESPHOME/` directory and split the imports across two sections, so local runs disagreed with Linux CI.

### Fixed

- **Stack buffer overrun when dumping a long buffer in hex.** `show_in_hex_formatted()` modes 2 and 3 appended to a 256-byte stack array without wrapping. A full 124-byte RADIAN frame needs 372 characters, and because `snprintf()` returns the length it *would* have written, the write position ran past the end of the array and the remaining-space argument underflowed to a huge value instead of clamping. The helper now wraps to a new line before it can overrun, and rejects a null buffer. The native test environments build with `-fstack-protector-all` so the next such bug aborts instead of corrupting memory silently ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139)).
- **Stack corruption during a frequency scan.** `frequency_manager.h` carried a duplicate `struct tmeter_data` behind an `#ifndef __CC1101_H__` guard that never fired for `frequency_manager.cpp`, so that translation unit used a struct missing `meter_time` and `meter_type` (since v3.2.0). As the meter-read callback returns `tmeter_data` by value, every scan step wrote ~48 bytes past the caller's return slot. The duplicate is removed in favour of including `cc1101.h` ([#138](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/138)).
- **Crash when publishing a null radio state (ESPHome).** `ESPHomeDataPublisher::publishRadioState()` guarded the null before updating the text sensor, but then dereferenced it in the `strcmp` that derives the CC1101 Connected binary sensor ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139)).
- **Post-failure cooldown was skipped when a read failed at `millis() == 0`.** The cooldown used a non-zero timestamp as its "running" flag, so a failure in the first millisecond after boot left the scheduler free to retry immediately. Both deployment paths now track it with an explicit flag: `MeterReader::m_inCooldown` for ESPHome and `g_inCooldown` in `main.cpp` for MQTT ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139), [#141](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/141)).
- **`MeterHistory::generateHistoryJson()` could return a length greater than the supplied buffer** and emit a truncated, unparseable JSON document that callers would then publish. It now refuses to truncate and returns 0 ([#139](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/139)).

## [v3.2.0] - 2026-07-09

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: radian-decode-improvements
includes_prs: [134]
notable_superseded_work:
  - "capture-to-end-of-transmission RX experiment added then reverted: it lingered on RF noise until timeout and broke the ACK->data transition; fixed-length capture restored"
scope_summary:
  - "First working end-to-end RADIAN CRC-16/KERMIT validation on live frames"
  - "Full 124-byte frame decode: recovers the 13th history month, meter real-time clock and meter type/identifier"
  - "New ESPHome Meter Clock and Meter Type sensors, Stop Reading button, best-effort deep-scan cancel"
  - "Offline decoder replay tests driven by raw pre-decode RF captures"
```

### Added

- **Meter real-time clock and type/identifier decode**, with matching ESPHome sensors (`meter_clock_sensor`, `meter_model_sensor`) and MQTT topics plus Home Assistant discovery. The clock is decoded from frame bytes [24-26, 28-30] and the ASCII identifier from [32-42], following the RADIAN reference.
- **13th (most recent) monthly history value**: the frame carries 13 months of history, not 12. The final month was previously truncated by the short capture and is now decoded.
- **Stop Reading button** (ESPHome `stop_reading_button`): cancels the current read/retry sequence and requests best-effort cancellation of an in-progress deep frequency scan (it bails at the next scan step; see [#133](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/133)).
- **Diagnostics under `debug_cc1101`**: a raw pre-decode RX buffer dump and a CRC-boundary scan that reports the true frame length and CRC convention.
- **Offline decoder replay tests**: `extract-meter-fixture.py` now also emits raw pre-decode captures to `test/fixtures/meter_frames/raw_frames.lst`, and the new `test_replay_raw_meter_fixtures` native test replays them through the real decoder (`radian_decode_4bitpbit()` → CRC → parse). This covers the 4x-oversampled bit-recovery path offline, not just the parser. Seeded with three meters read twice each.

### Fixed

- **RADIAN CRC now validates end-to-end on live frames for the first time.** Two stacked defects meant the CRC was never actually checked: the raw capture truncated the frame so the CRC trailer was never received, and `radian_validate_crc()` computed the checksum over the wrong range (it skipped the length byte). The frame is 124 bytes; the CRC-16/KERMIT is computed over bytes [0..121] (including the length byte) with the trailer at [122-123]. Verified against multiple live captures.
- **`extract-meter-fixture.py` CRC check used the wrong convention**: it computed the CRC over bytes [1..], skipping the length byte, so captured fixtures were marked `crc_valid=0`. It now matches the firmware and covers bytes [0..].

## [v3.1.1] - 2026-07-08

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: develop
includes_prs: [128]
notable_superseded_work: []
scope_summary:
  - "CC1101 TX data-rate restoration fix for reliable wake-up bursts on repeat reads"
```

### Fixed

- **Wake-up burst truncated to ~60ms on the second and later reads** ([#127](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/127)): `receive_radian_frame()` switches `MDMCFG4` to the 4x-oversampled 9.6 kbps RX rate, but `get_meter_data_for_meter()` never restored the 2.4 kbps TX rate before transmitting. Only the first read after boot worked (fresh from `cc1101_init()`); every later read clocked the wake-up burst out 4x too fast, draining the TX FIFO and hitting `TXFIFO_UNDERFLOW` (MARCSTATE 0x16) after ~60ms instead of the full ~2s burst. The TX phase now rewrites `MDMCFG4`/`MDMCFG3` to 2.4 kbps on every read.

## [v3.1.0] - 2026-07-07

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: develop
includes_prs: [105, 106, 111, 117, 119, 120, 121, 124]
notable_superseded_work:
  - "Manual wide-scan UX/topic naming work superseded by Deep scan naming and behavior"
  - "Earlier scan-flow iterations replaced by final two-phase Deep scan + optional auto-scan-on-failure behavior"
scope_summary:
  - "Frequency calibration reliability and scan workflow"
  - "MQTT sensor/discovery correctness and telemetry"
  - "Decoder correctness, plausibility validation, and history payload shaping"
  - "CI/tooling improvements including Codecov and developer frame-decoder tooling"
```

### Added

- **`Reset Frequency Offset` MQTT button**: the standalone MQTT build now exposes the same frequency-offset reset action as the ESPHome component, with a Home Assistant button and MQTT topic that clears the stored offset and re-tunes the radio.
- **Reading plausibility guard (history cross-check)**: a reading is now rejected when its implied current-month usage (current volume minus the newest history snapshot) exceeds 100× the largest historical monthly usage. Skipped when history is insufficient (fewer than 2 valid months, flat history, or a volume predating the newest snapshot). Both builds (shared `radian_parser`).
- **Codecov code coverage reporting**: a dedicated `coverage.yml` GitHub Actions workflow runs the native PlatformIO test suite with gcov instrumentation (`--coverage`) and uploads results to Codecov via `gcovr`. Coverage is tracked for the three platform-neutral core files exercised by the native tests — `crc_kermit.cpp`, `radian_parser.cpp`, and `radian_decoder.cpp`. A Codecov badge has been added to the README.
- **Expanded native test coverage** ([#125](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/125)): added edge-case unit tests for `radian_decode_4bitpbit()` (glitch recovery, buffer truncation, framing-error handling), `radian_validate_crc()`, and `radian_parse_primary_data()`, raising patch/project coverage of the shared core.
- **Timestamps in MQTT serial log output**: all tagged `[TAG] message` log lines in the standalone (MQTT) firmware now carry a `[HH:MM:SS]` UTC timestamp prefix matching the ESPHome log format. Timestamps are emitted from the moment the firmware starts (showing `[00:00:00]` until NTP syncs, then real UTC wall-clock time). Affects `[STATUS]`, `[MQTT]`, `[TIME]`, `[FREQ]`, `[WIFI]`, `[OTA]`, `[HISTORY]`, `[ERROR]`, `[WARN]`, `[SCHEDULE]`, and all other tagged lines. Plain banner/separator lines (`===...`, `METER READ - START`, etc.) are intentionally left without timestamps.
- **`tuned_frequency` and `frequency_estimate` MQTT sensors**: the standalone (MQTT) build now publishes Home Assistant discovery messages for `Tuned Frequency (MHz)` (unit `MHz`, topic `tuned_frequency`) and `Frequency Estimate` (unit `kHz`, topic `frequency_estimate`), matching the equivalent sensors already present in the ESPHome component.
- **`AUTO_SCAN_ON_FAILURE_ENABLED`** (both builds, opt-in, default `0`): when `MAX_RETRIES` is reached and the firmware enters cooldown, optionally run a narrow ±20 kHz / 1 kHz Deep scan once per failure streak to recalibrate the carrier-frequency offset. Set `#define AUTO_SCAN_ON_FAILURE_ENABLED 1` in `private.h` or `auto_scan_on_failure: true` in ESPHome YAML to enable. Disabled by default to avoid unexpected Wi-Fi/MQTT disruption during the scan (scans block 1–2 minutes).
- **Near-field RF saturation detection**: when a data frame is received but fails CRC and the RSSI is very strong (> −50 dBm), the firmware now logs an explicit `*** NEAR-FIELD SATURATION DETECTED ***` warning explaining that the device is **too close** to the meter (front-end overload), rather than the generic weak-signal message. Both README troubleshooting sections document the symptom and the fix (move 1–2 m away).
- **`scripts/capture-mqtt-log.ps1`**: convenience script that builds, uploads, and captures a timestamped serial monitor log to `temp/mqtt_<date>.log`.
- **`docs/FREQUENCY_CALIBRATION_SYSTEM.md`**: design reference covering the CC1101 bandwidth/FOC register changes, two-phase scan algorithm, FREQEST adaptive tracking loop, CC1101 hardware frequency-resolution boundary, and Fast-scan removal rationale.
- **RADIAN frame decoder developer tool** ([#119](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/119)): added a local/offline decoder utility at `tools/hex_decoder.cpp` (with helper scripts) for protocol analysis and fixture/debug workflows.
- **ESPHome config validation - ESP32 Arduino framework required**: the `everblu_meter` component now fails fast during `esphome config` with a clear message ("requires ESP32 Arduino framework") when an ESP32 target is not using `framework: type: arduino`, instead of failing later in the C++ build with `fatal error: Arduino.h`. ESP8266 is unaffected.
- **ESPHome config validation - GDO0/GDO2 pin conflict**: configuration is now rejected at validation time when `gdo0_pin` and `gdo2_pin` resolve to the same GPIO (the two CC1101 status outputs must be on different pins).
- **ESPHome config validator test coverage**: added negative `esphome config` fixtures (`.ci/esphome/everblu_meter/test.invalid-*.yaml`) and Python unit tests (`tests/esphome/test_validators.py`, 27 cases) exercising the meter-code, GDO2-required, framework, pin-conflict, and reading-schedule validators. Wired into the ESPHome CI workflow as new `negative-validation` (asserts invalid configs are rejected with the expected error) and `python-unit-tests` jobs.
- **`esphome-release-sync` pre-commit hook**: a new local hook (`.pre-commit-config.yaml`) re-runs `ESPHOME/prepare-component-release.sh` whenever files under `src/`, `ESPHOME/components/everblu_meter/`, or the release script itself change. This keeps the generated `ESPHOME-release/` tree in sync when pre-commit.ci autofixes (`ruff`, `clang-format`) rewrite source files — pre-commit.ci now regenerates and commits the release output automatically, so the "ESPHOME Sync Check" job no longer fails on autofix commits. Uncovered and fixed a pre-existing formatting drift in `ESPHOME-release/everblu_meter/__init__.py` (a missing blank line vs. its source).

### Changed

- **MQTT auto-scan recovery now retries once immediately after a successful re-tune**: when `AUTO_SCAN_ON_FAILURE_ENABLED` finds and stores a new frequency offset after max retries, the standalone build performs one final read attempt before entering the 1-hour cooldown. The extra attempt runs at most once per failure streak and only when the scan changed the offset.
- **Deduplicated the RADIAN 4-bit-per-bit decoder** ([#118](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/118)): `decode_4bitpbit_serial()` in `cc1101.cpp` now delegates to the shared, platform-neutral `radian_decode_4bitpbit()` (single source of truth for firmware and the native `hex_decoder` tool). Added native round-trip test coverage. No behavioural change.
- **CC1101 AGC profile rebalanced** ([#109](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/109)): `AGCCTRL2` changed from `0xC7` (42 dB magnitude target, 3 DVGA steps disabled) to `0x43` (33 dB target, 1 DVGA step disabled). The 9 dB lower target gives the AGC loop headroom to reduce gain for strong near-field signals without degrading sensitivity for weak/distant meters. Affects both the MQTT standalone and ESPHome builds (shared driver `src/core/cc1101.cpp`).
- **`RX_ATTENUATION_DB` option added** (MQTT standalone, `include/private.h`): limits the CC1101 LNA gain for permanently close-mounted installations. Values `0` (default) / `6` / `12` / `18` dB. See `include/private.example.h` for usage.
- **`rx_attenuation` option added** (ESPHome, `everblu_meter:` YAML key): equivalent to `RX_ATTENUATION_DB` for the ESPHome build. Values `0` (default) / `6` / `12` / `18`.
- **`AUTO_SCAN_ENABLED` / `auto_scan` default changed to `false`** (both builds): the startup Deep frequency scan no longer runs automatically on first boot. The CC1101 RX bandwidth was widened to 270 kHz (±67.7 kHz automatic carrier-offset compensation) in this release, which means most installations lock onto the meter at the nominal 433.82 MHz without any scan. Enabling the scan unconditionally caused a 6-minute Wi-Fi/MQTT blackout on every new device without benefit. Set `#define AUTO_SCAN_ENABLED 1` (`private.h`) or `auto_scan: true` (ESPHome YAML) to restore the previous behaviour. The scan remains available at any time via the "Deep Frequency Scan" button.
- **CC1101 RX bandwidth widened 58 kHz → 270 kHz and FOC_LIMIT raised to ±BW/4** (`MDMCFG4 0xF6 → 0x66`, `FOCCFG 0x1D → 0x1E`) in the shared radio driver — affects **both** the MQTT and ESPHome builds. This is the most significant change in this release. The narrow 58 kHz filter with ±7.25 kHz automatic frequency-offset compensation could not tolerate a CC1101 reference-crystal error of more than a few ppm, which is why software frequency scanning was previously needed just to hear the meter. The 270 kHz filter gives the chip **±67.7 kHz of automatic carrier-offset correction (~±156 ppm at 433 MHz)**, so the radio now locks onto the meter at the nominal 433.82 MHz even with a badly off-spec crystal — usually with **no scan required at all**. The RADIAN signal is only ~15 kHz wide, so the extra bandwidth costs ~6.7 dB of noise floor, negligible against the typical >20 dB link margin. Frequency scanning remains available as a fallback for extreme drift or weak signals. See `docs/FREQUENCY_CALIBRATION_SYSTEM.md` for the full derivation.
- **Deep frequency scan algorithm overhauled** (both builds) — two phases replace the previous single-pass sweep:
  - **Phase 1 — window mapping**: scans the configured range in coarse steps, continuing past the first successful decode (`reads_counter > 0`) until `MISS_TOLERANCE` (5) consecutive misses, recording `firstHitFreq` and `lastHitFreq`. Exits as soon as the window closes — no longer scans to the end of range unnecessarily.
  - **Phase 2 — zoom**: always runs. Re-scans `firstHitFreq − step` to `lastHitFreq + step` with 4× finer steps to locate the exact carrier centre. Falls back to the window midpoint if all zoom steps miss (FREQEST adaptive tracking refines further on the next successful read). Single-point windows still trigger the zoom — the coarse hit may be at the band edge.
  - **Zoom step clamped to the CC1101 hardware minimum** (`Fxosc / 2^16 = 26 MHz / 65536 ≈ 397 Hz`). Steps finer than this silently round to the same register value, retesting the same physical frequency; the zoom step is now `max(scanStep × 0.25, 397 Hz)`.
  - `performDeepFrequencyScan()` is now parameterised with optional `scanRangeMHz` (default `0.150`) and `scanStepMHz` (default `0.0025`); existing callers are unaffected by the defaults. The auto-scan-on-failure path uses a narrow `±20 kHz / 1 kHz` call (~41 steps, ~30 s); the manual Deep Scan command and startup scan retain the full `±150 kHz` range.
- **Standalone (MQTT) build now shares the `FrequencyManager` implementation with ESPHome** instead of carrying its own duplicate ([#110](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/110)). `src/main.cpp` previously reimplemented the Deep scan, adaptive FREQEST tracking, and EEPROM/Preferences offset storage (plus a duplicate `FEED_WDT()` watchdog helper) — so every frequency-calibration fix (including the #104 quality guard) had to be written twice. `main.cpp` now registers its `cc1101_init` / `get_meter_data` callbacks with `FrequencyManager` (`src/services/frequency_manager.cpp`) and delegates scanning, adaptive tracking, and persistence to it, keeping only thin MQTT glue (status/offset topic publishing) local. The scan/adaptive/storage logic is now single-sourced across both targets. The ESP8266 EEPROM layout is unchanged (magic `0xABCD` at address 0), so stored calibrations survive the upgrade; on ESP32 the shared store additionally writes a `freq_offset_magic` key, so an offset saved by a pre-refactor ESP32 build is treated as absent once (triggering a one-time re-scan if auto-scan is enabled). Minor behavioural note: remote WiFi-serial log lines are no longer drained per scan step (they arrive after the scan completes) since that MQTT-build-specific pump does not exist in the shared scanner.
- **Deep scan now ranks by decode quality and will not regress a good calibration** (both builds, [#104](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/104)). Previously the scan persisted its chosen frequency unconditionally, ranking candidates by RSSI / first successful decode — so a strong-RSSI frequency tens of kHz off the true carrier (still decoding but with corrupted, CRC-failing bits) could overwrite a well-centred stored offset and degrade subsequent reads. The scan now: (1) performs a **post-lock verification read** at the chosen candidate frequency, measuring demodulation quality via `|FREQEST|` (smallest = best-centred on the carrier); and (2) when a known-good offset is already stored, **only overwrites it if the candidate is strictly better** — it verifies the existing offset too and keeps it unless the candidate decodes with a smaller `|FREQEST|` (or the stored offset no longer decodes at all). A candidate that fails post-lock verification never replaces a working stored offset. First-time calibration (no stored offset) still persists the scan result as before.
- **Deep Scan renamed** from "Scan Frequency" / MQTT topic `freq_scan` to "Deep Frequency Scan" / MQTT topic `deep_scan`. The Home Assistant button name and icon (`mdi:radar`) updated to match.
- **Read retry interval** reduced from 10 seconds to 5 seconds between successive attempts after a failed read.
- **History payload shaping for monthly usage** ([#124](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/124)): `monthly_usage` now omits the oldest history month (which has no previous month for delta computation), and the JSON-building path was consolidated to keep history payload generation consistent.
- **Example YAML board configuration**: all five example YAMLs now include both an ESP8266 and ESP32 board configuration block; the inactive one is commented out with a clear `==========` section header so users can switch boards by toggling comments. All ESP32 blocks explicitly set `framework: type: arduino` (required since ESPHome 2026.1.0, whose default ESP32 framework is ESP-IDF — the `everblu_meter` component depends on Arduino headers and fails to compile under ESP-IDF).
- **Example YAML SPI pin guidance**: each example now carries a comment on the `spi:` block noting the alternative board's CLK/MOSI/MISO pins (e.g. ESP8266 `GPIO14/13/12` ↔ ESP32 `GPIO18/23/19`).
- **ESP32 CS pin changed from GPIO5 to GPIO25** in `example-advanced.yaml` and `example-gas-meter-minimal.yaml`: GPIO5 is an ESP32 strapping pin that causes boot warnings; GPIO25 is non-strapping, non-SPI, and output-capable. The `example-gas-meter-minimal.yaml` SPI pins and GDO2 pin were also corrected to their ESP32 equivalents (`GPIO18/23/19` and `GPIO27`), which had been left at ESP8266 values.
- **Pin references standardised to `GPIO` prefix** throughout all example YAMLs: bare integer values (e.g. `gdo0_pin: 4`) have been replaced with the `GPIO` prefix form (`gdo0_pin: GPIO4`) for consistency.
- **`reading_schedule` is now validated at config time and case-insensitive** (ESPHome): the option previously accepted any string and silently fell back to `Monday-Friday` at runtime when unrecognised. It is now validated against the known presets/weekdays (matching the C++ `ScheduleManager::isValidSchedule`) and accepts any letter case, normalising e.g. `monday-friday` -> `Monday-Friday` and `FRIDAY` -> `Friday`. An unknown value now fails `esphome config` with the list of valid options.

### Fixed

- **LQI value and percentage corrected** (both builds). The CC1101 LQI register packs `CRC_OK` in bit 7, so a good frame reported an LQI inflated by 128 (e.g. `243` instead of `115`); the stored value now masks bit 7 (`& 0x7F`). LQI is also a demodulation-*error* metric where a lower value is a better link, so `calculateLQIToPercentage()` now uses the 7-bit range and inverts the mapping (LQI `0` → `100%`). The ESPHome build's separate `ESPHomeDataPublisher::calculateLqiPercentage()` was aligned to match, so both builds now agree.
- **Missing newlines in two CC1101 debug log lines** (`src/core/cc1101.cpp`) caused adjacent log messages to run together; the `rssi/lqi/F_est` and `tmo/free_byte/sts` lines now terminate with `\n`.
- **`F_est` printed as unsigned in CC1101 debug output** (`src/core/cc1101.cpp`): the signed `FREQEST` register logged e.g. `F_est=255` instead of `-1`; now printed signed.
- **Stray `)` in the MQTT connection log line** (`src/main.cpp`): `[MQTT] Connected to MQTT Broker)` → `[MQTT] Connected to MQTT Broker`.
- **ESPHome build fix**: `TS_PRINTLN` / `TS_PRINTF` were defined only in the MQTT branch of `logging.h`, so shared files using them failed to compile for ESPHome. The ESPHome branch now also defines them (routed through `ESP_LOGI`).
- **Radio-state hang in `cc1101_rec_mode()`**: the wait loop that spins until the CC1101 reports an RX MARCSTATE (`0x0D`/`0x0E`/`0x0F`) had no timeout. If the radio wedged in a stuck state (e.g. `0x11` RXFIFO_OVERFLOW) it would spin forever while feeding the watchdog — hanging the whole firmware with the activity LED on and no reboot or further logs. The loop is now bounded: on timeout it flushes the RX FIFO (`SFRX`) and re-strobes RX once to recover, and if that still fails it returns so the caller's GDO0 wait times out gracefully.
- **`frequency_estimate` was incorrectly published to `frequency_offset`** in the MQTT `publishMeterReading()` path. The raw CC1101 `FREQEST` register value (the chip's live carrier-offset measurement) is now routed to the correct `frequency_estimate` topic (converted to kHz) and no longer overwrites the persisted offset value published by `publishFrequencyOffset()`.
- **`tuned_frequency` and `frequency_estimate` MQTT sensors blank in Home Assistant** (standalone build). Discovery messages were published but state topics were never written. `adaptiveFrequencyTracking()` now publishes both after every read; `tuned_frequency` is also seeded at boot from the stored calibration.
- **`AUTO_SCAN_ON_FAILURE_ENABLED` C++ default was `true` instead of `false`** (`src/adapters/implementations/define_config_provider.h`): when the macro was not defined in `private.h`, `isAutoScanOnFailureEnabled()` returned `true`, silently enabling failure-recovery scans even though `private.example.h` documented the default as `0` (disabled). The default is now `false` to match the documented behaviour; users who rely on this feature must explicitly set `#define AUTO_SCAN_ON_FAILURE_ENABLED 1`.
- **Boot-uptime timestamp showed `[boot+0s]` instead of elapsed seconds** (`src/core/logging.h`): `everblu_log_timestamp()` used `time()` for the pre-NTP-sync branch, which returns 0 (Unix epoch) on ESP8266 before the clock is set, so the label was always `[boot+0s]`. It now uses `millis()/1000` (actual seconds since reset). The static buffer was also enlarged from 16 to 20 bytes to prevent truncation.
- **Deep scan quality guard treated a valid 0.0 kHz calibration as "no prior calibration"** (`src/services/frequency_manager.cpp`): the guard used `previousOffset == 0.0f` to decide whether to skip the quality comparison and accept the scan result unconditionally. A device whose crystal is perfectly on-spec (offset genuinely 0.0 kHz) would have matched this check and bypassed the protection. A dedicated `s_hasStoredCalibration` flag (set by `begin()` when the NaN sentinel is not returned, and by `saveFrequencyOffset()` on every successful save) is now used instead, correctly distinguishing "no value ever saved" from "stored value happens to be 0.0".
- **Serial history table month labels were off by one** (`src/services/meter_history.cpp`): `printToSerial()` labelled the oldest history entry as `-13` when `monthCount=13`. The formula `monthCount − i` was incorrect; it now uses `monthCount − 1 − i`, matching the `getMonthLabel()` helper and making the oldest entry correctly display as `-12`.

### Removed

- **`MQTTDataPublisher` class** (`src/adapters/implementations/mqtt_data_publisher.{cpp,h}`). The standalone build publishes via `main.cpp` directly and never used this adapter; only the ESPHome build uses `IDataPublisher`. Removed to eliminate dead code.
- **Fast frequency scan** (both builds). It was redundant — the two-phase Deep scan does a coarse window-mapping pass followed by a fine zoom, making the old coarse-only Fast scan unnecessary. Removed: `performFastFrequencyScan()`, the `fast_scan` MQTT command and Home Assistant button, and the ESPHome `fast_scan_button` config option. Use the Deep scan (`deep_scan` MQTT topic / `deep_scan_button`) instead.

### Pull Requests Included In This Release Branch

- [#105](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/105): standalone manual wide-scan button groundwork; later superseded by the current Deep-scan UX/topic naming reflected above.
- [#106](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/106): frequency-scan logging/UX follow-up captured in the scan-related Changed entries.
- [#111](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/111): MQTT frequency-management refactor to shared `FrequencyManager` implementation.
- [#117](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/117): CC1101 AGC rebalance and attenuation configuration improvements.
- [#119](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/119): RADIAN hex/frame decoder developer tooling additions.
- [#120](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/120): LQI/CRC-bit correctness and related logging/value presentation fixes.
- [#121](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/121): decoder deduplication/test follow-up and review-fix pass.
- [#124](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/124): monthly-usage history payload correction (omit oldest month).

## [v3.0.1] - 2026-06-26

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

Non-breaking hardening follow-up to the v3.0.0 GDO2 changes. The default and both opt-out paths are unchanged; correctly-wired setups behave identically to v3.0.0.

### Fixed

- **TX FIFO overflow guard (GDO2 path).** The wake-up FIFO feed loop in `get_meter_data_for_meter()` now verifies real TX free space via `TXBYTES` before writing in GDO2 mode, matching the safety the SPI-polling fallback already had. A miswired / stuck-LOW GDO2 can no longer drive the 64-byte TX FIFO into overflow.

### Added

- **Stuck-GDO2 diagnostics.** When the TX interrogation-frame gate waits the full safety window with GDO2 still HIGH, the driver now logs an explicit "GDO2 still HIGH - check wiring" warning and increments a lifetime counter (`cc1101_get_gdo2_timeout_count()`), so a wiring fault is no longer silently misread as "meter asleep / out of range".
- **Boot-time GDO2 wiring self-test.** `cc1101_init()` performs a one-time check that GDO2 reads LOW with an empty TX FIFO and HIGH once the FIFO is filled past the threshold. A failed toggle logs a warning and bumps the same diagnostic counter, so a miswired GDO2 is flagged at boot instead of only after the first failed read.
- **ESPHome `gdo2_timeouts` diagnostic sensor** (optional) exposing that counter to Home Assistant.

### Changed

- **GDO2 input now uses a pull-up** (matching GDO0), so a disconnected/miswired GDO2 reads HIGH and fails loudly via the stuck-HIGH path instead of floating. ESP8266 has internal pull-ups on every GPIO except GPIO16.
- **ESPHome config validation** now rejects setting both `gdo2_pin:` and `disable_gdo2_fifo_management: true` (previously the opt-out was silently ignored when a pin was also present).

## [v3.0.0] - 2026-06-24

### AI Metadata

```yaml
release_type: major
base_branch: main
release_branch: historical
includes_prs: [79, 87, 91, 92]
notable_superseded_work: []
scope_summary:
  - "GDO2 FIFO management became default with explicit opt-out path (breaking migration)"
  - "Radio reliability/diagnostics hardening and release-bundle standardization"
  - "CI workflow trigger/cost optimization and documentation rendering cleanup"
  - "Single-day schedule support"
metadata_status: derived_from_main_tag_range_and_pr_descriptions
```

> **⚠️ BREAKING CHANGE** - CC1101 GDO2 hardware-assisted FIFO threshold management is now the **default** mechanism for talking to the radio on **both** the standalone (MQTT) and ESPHome targets. You must wire CC1101 GDO2 to a free GPIO and configure it, **or** explicitly opt out. Existing setups that did not wire GDO2 require migration (see below).
>
> This release also rolls in the previously unreleased v2.4.0 work: the hardware-assisted GDO2 FIFO mechanism (TX + RX) plus reliability, diagnostics, and data-validation improvements. Preserves ESP8266 (Arduino) and ESP32 + ESPHome support.

### Breaking Changes

- **GDO2 is required by default.** The GDO2 hardware FIFO mechanism is now enabled by default instead of being optional:
  - **MQTT / standalone firmware**: `include/private.h` must define either `GDO2 <pin>` (to enable, recommended) or `DISABLE_GDO2_FIFO_MANAGEMENT` (to opt out and keep legacy SPI polling). If neither is defined, the build fails with a clear compile-time `#error` from `src/core/cc1101.cpp` pointing to the README and `docs/GDO2_FIFO_MANAGEMENT.md`.
  - **ESPHome component**: `gdo2_pin:` is now required unless `disable_gdo2_fifo_management: true` is set. If neither is provided, configuration validation fails with a descriptive `cv.Invalid` error explaining both options and linking to the docs.

### Migration Required

- **If you want the new (recommended) behaviour**: wire CC1101 GDO2 to a free GPIO that does not collide with the SPI bus or GDO0, then:
  - MQTT: add `#define GDO2 <pin>` to `include/private.h` (e.g. `#define GDO2 4`).
  - ESPHome: add `gdo2_pin: <GPIO>` to your `everblu_meter:` block (e.g. `GPIO4` on ESP8266, `GPIO27` on ESP32).
- **If you cannot/do not want to wire GDO2**: opt out explicitly to keep the prior SPI-polling behaviour:
  - MQTT: add `#define DISABLE_GDO2_FIFO_MANAGEMENT` to `include/private.h`.
  - ESPHome: add `disable_gdo2_fifo_management: true` to your `everblu_meter:` block.

### Added

- **Hardware-assisted GDO2 FIFO threshold management** (Issues [#83](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/83), [#84](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/84)): the CC1101 driver uses the GDO2 pin as a hardware FIFO threshold signal on both standalone (MQTT) and ESPHome targets, dynamically reconfiguring `IOCFG2` per phase:
  - **TX phase** (`IOCFG2 = 0x02`): GDO2 asserts at the TX FIFO threshold and replaces the stale SPI `TXBYTES` status check and fixed `delay()` in the WUP feeding loop and interrogation-frame gate, proactively preventing `TXFIFO_UNDERFLOW` under ESPHome scheduler load.
  - **RX phase** (`IOCFG2 = 0x01`): GDO2 signals the RX FIFO threshold / end-of-packet, letting the RX drain loop skip unnecessary `RXBYTES` SPI reads while still draining promptly.
- `gdo2_pin` configuration in the ESPHome Python schema (`__init__.py`) and C++ integration, plus the standalone `GDO2` macro; new `cc1101_set_gdo2_pin()` API and `GET_GDO2_PIN()` accessor so both targets share the same logic.
- `disable_gdo2_fifo_management` ESPHome option and `DISABLE_GDO2_FIFO_MANAGEMENT` standalone macro to explicitly opt out of the GDO2 mechanism.
- **Single-day reading schedules**: the reading schedule now accepts a single weekday (e.g. `Monday`) in addition to the `Monday-Friday` / `Monday-Saturday` / `Monday-Sunday` presets, so meters can be read on just one day of the week. (Thanks [@b4dpxl](https://github.com/b4dpxl), [#79](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/79).)
- **ANSI colour support for the standalone Serial / WiFi serial monitor**: log lines are colourised by level (`LOG_*`) and by leading subsystem tag (e.g. `[METER]`, `[FREQ]`) for easier scanning in the VS Code terminal, PlatformIO monitor, or telnet. ESPHome's own logger is unaffected. Disable at build time with `-D EVERBLU_LOG_COLOR=0`. `platformio.ini` now sets `monitor_filters = direct` so the escape sequences render instead of being rewritten to glyphs.
- **Wide frequency scan button for ESPHome radio crystal calibration** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): a dedicated `wide_frequency_scan_button` runs the wide-band (±100 kHz) coarse + fine sweep (`performFrequencyScan(true)`). Previously ESPHome only exposed the narrow ±30 kHz refine scan, so a CC1101 whose crystal was off by more than 30 kHz could never lock onto the signal, never saved an offset, and appeared broken/per-meter. Wired through `EverbluMeterTriggerButton` codegen and added to all example YAMLs. The standalone (MQTT) build already performs a first-boot wide scan and is unchanged.
- **Robust ESPHome deploy script** (`scripts/deploy-esphome-to-ha.ps1`, [#97](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/97)): a runnable replacement for the ad-hoc `Remove-Item`/`Copy-Item` deploy notes that clears read-only attributes and uses `robocopy /MIR`, so a partial/aborted copy can no longer leave a broken component on the Home Assistant share.
- Native unit tests covering RADIAN volume and out-of-range time rejection, plus expanded `schedule_manager` schedule-matching tests.
- **Developer tooling**: repo-wide linting/formatting via `.clang-format` (ESPHome code style) for C++, `ruff.toml` for Python, and `.yamllint` for YAML; `ESPHOME/format-component.ps1`/`.sh` helper scripts; an expanded pre-commit configuration; and comprehensive ESPHome CI fixtures (`.ci/esphome/*`) exercising all sensors, options, and code paths (including a legacy GDO2 opt-out config).

### Changed

- **Default maximum read retries lowered from 10 to 5** on both the standalone (MQTT) and ESPHome targets ([#98](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/98)). The count remains user-configurable via `MAX_RETRIES` (`include/private.h`) and `max_retries` (ESPHome, range 1–50); examples, docs, and `ESPHOME-release/` were updated accordingly.
- **Frequency calibration sensors are now global (per-radio)** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): `frequency_offset`, `tuned_frequency`, and `frequency_estimate` use static pointers (first-registration wins), so the single radio-wide offset is reflected in one set of Home Assistant entities instead of being duplicated per meter. The frequency offset is a property of the **radio**, so all meters on one CC1101 share the same base frequency.
- **Device-level sensors are now shared across meters** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): `CC1101 Connected`, `CC1101 State`, and `Firmware Version` describe the single shared radio/firmware, so their sensor pointers are now static (first-registration wins) and are declared once in the multi-meter example instead of being duplicated per meter.
- **Suppressed verbose per-attempt logging during frequency scans** ([#97](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/97)): frequency scans invoke a full meter-read sequence at every step, which flooded the log with irrelevant `[METER]`/`[CC1101]`/`[RX]` detail. A `g_echo_debug_quiet` flag honoured by `echo_debug()`, plus a non-copyable/non-movable `EchoDebugQuietGuard` RAII helper, wraps the wide/narrow scan functions on both the ESPHome and standalone builds; high-level scan progress (`LOG_*`) remains visible.
- **`ESPHOME/prepare-component-release.ps1` now retries lock-prone file operations** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): OneDrive/antivirus can briefly hold handles on `ESPHOME-release/` files; the clear, copy, flatten, include-rewrite, and LF-normalize steps are now wrapped in an `Invoke-WithRetry` helper that waits with an increasing delay before giving up, so the release script and pre-commit hook no longer fail mid-run.
- `FIFOTHR` changed from `0x47` (TX threshold 33 bytes) to `0x49` (TX threshold 25 bytes), guaranteeing ≥ 40 free bytes so the 8-byte WUP buffer and 39-byte interrogation frame can be written after a single GDO2 check. Applied regardless of GDO2 wiring.
- **Non-blocking WiFi serial monitor**: all TCP output now flows through a power-of-two ring buffer drained in `loop()`, so a slow or full TCP socket can no longer stall the main loop. Dropped-byte counts are reported to the client on overrun, the buffer is reset on each new client connection, and the welcome banner now includes the ESP8266 reset reason.
- `include/private.example.h` now enables `#define GDO2 4` by default and documents the `DISABLE_GDO2_FIFO_MANAGEMENT` opt-out.
- All ESPHome examples (`example-water-meter.yaml`, `example-gas-meter-minimal.yaml`, `example-advanced.yaml`, `example-nano-esp32.yaml`, `example-multi-meter.yaml`) now set `gdo2_pin` by default with safe free-GPIO choices and opt-out notes, and include SPI-bus pin warnings (avoiding GPIO12/13/14 on ESP8266).
- **Configuration logging**: the ESPHome `dump_config` and the standalone startup banner report whether GDO0/GDO2 are configured and how FIFO threshold detection is performed. `dump_config` reports the GDO2 fallback state as "disabled (legacy SPI polling fallback)" and the standalone banner reports whether GDO2 is enabled, explicitly disabled via `DISABLE_GDO2_FIFO_MANAGEMENT`, or misconfigured.
- **Meter-read logging clarity** (standalone): each read is now wrapped in `METER READ - START / COMPLETE / FAILED` banner blocks, with the firmware version folded into the START banner (removing the duplicate `[STATUS] Firmware version` line). A successful TX FIFO drain (`MARCSTATE 0x16`) is reported neutrally as the normal end of transmit instead of a false "No response" failure, and the "meter asleep / out of range / wrong Year-Serial" guidance is deferred until both the ACK and data-frame stages actually fail. CRC-failure and frame-timeout messages were reworded to point at RF link quality (antenna/frequency) rather than a code fault, the "First 32 bytes" hex dump is kept on a single line, and a malformed UTC seconds separator (`%02d:%02d/%02d` rendering `16:09/17` instead of `16:09:17`) was corrected at all three time-print sites.
- **WiFi serial live streaming during frequency scans**: the standalone frequency-scan loops now drain the WiFi serial ring buffer between steps, so remote log output streams live during a scan instead of arriving all at once when it completes.
- **Repo-wide formatting/style pass**: C++, Python, and YAML sources reformatted to the new `.clang-format`/`ruff`/`yamllint` rules (accounts for the large mechanical churn in `everblu_meter.cpp`/`.h`, `__init__.py`, and others); no behavioural change.
- **CI workflows** reworked across all nine workflows: added `concurrency` with cancel-in-progress, `paths:` filters so jobs only run on relevant changes, a draft-PR skip guard, and manual `workflow_dispatch`, while retaining continuous per-push PR feedback and `develop` push builds ([#92](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/92), [#94](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/94)).
- `CONTRIBUTING.md`, README, and `ESPHOME/docs/*` updated, including ESPHome Device Builder compatibility notes and a fix for malformed Markdown list structure in the README configuration/advanced sections ([#87](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/87)).
- README and `ESPHOME/README.md` updated: GDO2 documented as required-by-default with opt-out instructions, wiring tables marked accordingly, and ESPHome documentation links surfaced prominently near the top of the main README.
- Standardized file header comments across `src/core/` to the Doxygen `@file`/`@brief` style already used throughout `src/services/` and `src/adapters/`, resolving documentation drift from multiple contributors; added missing headers to `crc_kermit.h`/`.cpp`, `radian_parser.h`/`.cpp`, and `meter_code_parser.h`, and converted plain-comment headers in `cc1101.cpp`, `wifi_serial.h`/`.cpp`, and `version.h`.
- Added the `docs/GDO2_FIFO_MANAGEMENT.md` design document (TX and RX paths).
- Regenerated the `ESPHOME-release/` bundle so it reflects the new GDO2 support and standardized headers.
- Bumped firmware version to `3.0.0`.

### Fixed

- **Frequency offset now persists across power-cycle reboots on ESP8266** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): ESPHome assigns preference storage slots by `make_preference()` call order and defaults to RTC memory (wiped on power loss). The previous code created a new preference object inside every `saveFloat`/`loadFloat`, so save and load landed on different slots - the post-save read-back passed but the value was never found again after a reboot. One `ESPPreferenceObject` per key hash is now cached and reused for save/load, with `in_flash=true` so the offset is written to the flash sector and survives a full power cycle. ESP32 (NVS) and the standalone EEPROM path are unaffected.
- **Restored frequency calibration is now confirmed at boot** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): `begin()` distinguishes a genuinely persisted offset (even `0.0`) from "nothing stored" using a NaN sentinel, logs an explicit RESTORED-vs-not-found line, and publishes the restored offset and tuned frequency to Home Assistant at boot so persistence can be verified without waiting for the first read.
- **ESPHome `clearKey`/`hasKey` are now consistent and flash-safe** ([#96](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/96)): `clearKey()` previously used a fresh `make_preference<float>(hash)` targeting a different slot/length than `saveFloat`/`loadFloat` and omitting `in_flash`, so it could not reliably invalidate the stored offset. It now reuses the cached flash-backed preference object and writes a zeroed magic so a later `loadFloat` fails its magic check and returns the default. Both `clearKey()` and `hasKey()` guard against a null `global_preferences`, treat a zeroed magic as absent, and sync the cleared slot to flash so the clear survives a reboot.
- **RX frame truncation when GDO2 is wired**: the Stage-2 payload receive loop runs in `PKTCTRL0_INFINITE_LENGTH` mode where the CC1101 never generates an end-of-packet, so GDO2 (`IOCFG2 = 0x01`) only asserted at the 40-byte RX FIFO threshold and the final sub-threshold remainder of each frame was skipped indefinitely. The Stage-2 loop now always polls `RXBYTES` to drain the tail (Stage-1 fixed-length sync loop and TX-side GDO2 logic are unchanged).
- RADIAN data validation now rejects physically impossible meter volumes (> 1 billion litres), guarding against corrupted decode alignment. (Out-of-range time-value rejection already shipped in v2.3.0.)
- `meter_reader` now maintains the active reading state throughout the retry sequence (the "Active Reading" sensor and radio state stay asserted across the whole retry sequence and are cleared only on final success or after max retries, instead of flickering idle between attempts).
- Refresh `MARCSTATE` on a GDO2 underflow break and guard the interrogation-frame write with a FIFO-ready check.
- **Junk sensor values before the first read** ([#69](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/69)): the ESPHome component now publishes its known-at-boot configuration (meter year/serial, schedule, reading time, frequency, firmware version) and sensible idle placeholders (radio `Idle`, status `Ready`, error `None`, `active_reading` false) at the end of `setup()`, so display lambdas and other components no longer read uninitialised sensor state before Home Assistant connects. Numeric sensors with restored history are left untouched so HA-restored values are not overwritten.
- Guard against a null `gmtime()` result in the scheduled-read check and standalone time prints to avoid a potential null dereference.

## [v2.3.0] - 2026-05-15

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: historical
includes_prs: [74, 75, 76, 78, 81, 82]
notable_superseded_work: []
scope_summary:
  - "Migration from year/serial fields to unified meter_code with stricter validation"
  - "ESPHome multi-meter support and validation/schema hardening"
  - "Fixture-based native regression testing and CI automation for frame replay"
  - "Optional MQTT Home Assistant discovery publishing toggle"
  - "Generated-output policy for ESPHOME-release enforced in docs/repo config"
metadata_status: derived_from_main_tag_range_and_pr_descriptions
```

> **⚠️ BREAKING CHANGE** - This release enforces strict validation of the meter code format. Existing configurations with flexible serial lengths (1–8 digits) **will not validate** without migration. See [Migration Required](#migration-required) below.

### Breaking Changes

- **Meter Code Validation**: The meter code format is now strictly enforced as `YY-SSSSSSS[-NNN]`:
  - `YY`: Exactly 2-digit year
  - `SSSSSSS`: Exactly 7-digit serial number (leading zeros allowed)
  - `NNN`: Optional 3-digit suffix (check digits, ignored if present)
- Serial numbers shorter or longer than 7 digits will now be rejected.
- Error messages updated to clarify "exactly 7 digits" instead of "1 to 8 digits".

### Migration Required

- Update your `METER_CODE` in `include/private.h` to match the strict format `YY-SSSSSSS[-NNN]`.
- Ensure all ESPHome YAML configurations use valid meter codes with exactly 7-digit serials.

### Changed

- Updated `src/core/meter_code_parser.h` to enforce strict 7-digit serial validation.
- Updated ESPHome validator to require `len(serial_str) == 7`.
- Updated error messages and examples to reflect the exact format.
- Updated test cases to validate only 7-digit serials.

### Fixed

- Added new test case to reject short serials (<7 digits).
- Removed outdated references to "1 to 8 digits" in comments and documentation.

## [v2.2.1] - 2026-05-07

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

### Added

- Added compile-time MQTT option `ENABLE_HA_DISCOVERY` (default `1`) to allow disabling Home Assistant discovery topic publishing (`homeassistant/...`) while keeping raw MQTT telemetry and command topics active (Issue #77).

### Changed

- Updated `include/private.example.h` and README configuration guidance with the new Home Assistant discovery toggle.
- Bumped firmware/component version to `2.2.1`.

## [v2.2.0] - 2026-04-21

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: historical
includes_prs: [57, 72]
notable_superseded_work: []
scope_summary:
  - "ESPHome SPI bus integration with explicit spi_id/cs_pin schema (breaking config migration)"
  - "Broader ESPHome external-component CI matrix and local component build test tooling"
metadata_status: derived_from_main_tag_range_and_pr_descriptions
```

> **⚠️ BREAKING CHANGE** - This release contains a breaking ESPHome configuration schema change due to the explicit SPI integration. Existing `everblu_meter` YAML configurations **will not validate** without migration. See [Migration Required](#migration-required) below.

### Breaking Changes

- ESPHome component configuration schema changed.
- Existing ESPHome YAML that relied on implicit CC1101 SPI wiring will no longer validate.
- `everblu_meter` now requires explicit SPI integration fields:
  - top-level `spi:` bus definition
  - `spi_id` under `everblu_meter`
  - `cs_pin` under `everblu_meter`

### Migration Required

- Add a top-level `spi:` block with your board-specific CLK/MOSI/MISO pins.
- Add `spi_id` and `cs_pin` to `everblu_meter`.
- Keep `gdo0_pin` configured under `everblu_meter`.

### Changed

- Bumped firmware/component version to `2.2.0` to reflect the large ESPHome SPI integration and migration impact.
- Consolidated release notes for SPI schema migration, example updates, and ESPHome CC1101 integration hardening.
- Updated ESPHome example configurations to the new SPI schema (`spi:` bus + `spi_id` + `cs_pin`) across water, gas, advanced, and Nano ESP32 examples.
- Added SPI migration guidance in ESPHome README with explicit before/after configuration snippets.
- Clarified ESPHome CC1101 SPI transport behavior and comments to avoid implying the `500kHz` setup call controls ESPHome transfer speed.

### Fixed

- Reduced misleading `[ERROR] TX ABORTED due to TXFIFO_UNDERFLOW` and related `[ERROR]` log messages that appeared whenever a meter did not respond during polling. These are expected conditions (meter asleep, out of range, or wrong Year/Serial configured) and are no longer logged at error level. They now appear with `[METER]`/`[RX]` prefixes and include context explaining likely causes.
- Updated ESPHome `error_sensor` text (visible in Home Assistant) to display actionable messages such as `"No meter response (asleep/out of range/wrong Year/Serial) - retrying"` and `"No meter response after max retries - check distance and meter Year/Serial"` instead of generic failure strings.
- Prevented ESPHome boot state republish from overwriting CC1101 init failures with `status=Ready` and `error=None`.
- Removed unused `cs_pin` storage from ESPHome CC1101 SPI bridge (`cc1101_set_spi_device` now takes only the SPI device pointer).
- Removed unused `CONF_CS_PIN` import in ESPHome component schema module.
- Corrected Nano ESP32 example to include required SPI fields and removed unsupported `consecutive_failures` sensor.

## [v2.1.4] - 2026-03-29

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

### Changed

- Applied build updates and ESPHome `2026.3` compatibility updates (PR #68 by @davidc).

### Fixed

- Updated ESPHome API usage from `is_connected(true)` to `is_connected_with_state_subscription()` per ESPHome `2026.3.0` API changes.
- Resolved ESPHome compatibility issue tracked in #65.

## [v2.1.3] - 2026-03-12

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

### Changed

- Bumped firmware version to `2.1.3` for both standalone MQTT firmware and ESPHome release component.
- Updated README release callout to reflect current `V2.1.3` release.

### Fixed

- Documented a reproducible recovery path for ESP32 PlatformIO builds failing with `ModuleNotFoundError: No module named 'intelhex'`.

## [v2.1.2] - 2026-02-13

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

### Fixed

- CC1101 LQI/FREQEST register reads on buffer overflow (only read when packet completes normally)
- TX underflow error logging (distinct message vs successful completion)
- Comment typo in SFTX flush operation

## [v2.1.1] - 2026-02-13

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

### Fixed

- Schedule logic bug where "Monday-Sunday" schedule excluded Sunday
- ESPHome component memory leak from raw `new` allocations without destructor
- Schedule constant mismatch in ESPHome Python code (removed "Everyday", "Saturday", "Sunday")
- Duplicate STRINGIFY macro definition with include guards
- ESPHome namespace compliance for `setup_priority` constant

### Added

- Comprehensive unit tests for schedule manager covering all day combinations
- Cross-platform Git hook installation with automatic executable bit setting
- PowerShell executable detection in pre-commit hook with graceful fallback

### Changed

- Updated schedule documentation to use standardized names
- Updated ESPHome testing checklist to reflect current schedule options

### Removed

- `SCHEDULE_EVERYDAY` constant - use `SCHEDULE_MONDAY_SUNDAY` instead
- References to legacy "Everyday", "Saturday", "Sunday" schedule options

## [v2.1.0] - 2026-01-19

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: historical
includes_prs: [45]
notable_superseded_work: []
scope_summary:
  - "ESPHome integration moved to production-ready status with hardware validation"
  - "Expanded sensor/control surface and adaptive frequency tracking rollout"
  - "Dual-mode packaging workflow for ESPHOME-release maintained from shared sources"
metadata_status: derived_from_main_tag_range_and_pr_descriptions
```

**🎉 ESPHome Integration is NOW FULLY WORKING! 🎉**

Major production release with fully functional ESPHome component integration.

### Added

- **ESPHome Integration**: Full production support with 15+ sensors, Home Assistant binary state gating, and button controls
- **Adaptive Frequency Tracking**: Intelligent frequency offset optimization based on successful reads with configurable thresholds
- **Enhanced Sensors**: Read attempts counter, frequency offset monitoring, tuned frequency reporting, and meter status indicators
- **Dual-Mode Release Package**: `ESPHOME-release/` directory for ESPHome distribution, dynamically built from shared source
- **Release Build Scripts**: Cross-platform PowerShell and bash scripts to prepare component distribution
- **Storage Persistence**: Frequency offset persistence with verification (note: offset discovery not persistent between ESPHome reboots)
- **Button Controls**: Manual read triggers, frequency offset reset, and radio reinitialization commands

### Changed

- Updated YAML configuration examples (advanced, minimal, water meter) with new sensors and features
- Enhanced data publishing in both ESPHome and MQTT adapters for new metrics
- Improved logging for frequency adjustments and read attempts
- IntelliSense optimization for ESPHome component development
- Documentation and repository URL updates for release clarity

### Fixed

- ESPHome radio initialization and sensor availability handling
- Log routing in ESPHome to capture all MeterReader logs in UI
- Repository URL references in documentation
- VSCode configuration for ESPHOME-release folder integration

### Known Issues

- CC1101 discovered best frequency not persistent between ESPHome reboots (frequency offset offset discovery mechanism needs refinement)
- All core functionality remains operational despite this limitation

### Testing

- ESPHome integration fully tested on hardware
- Standalone MQTT mode validated on ESP8266
- Dual-mode shared codebase verified with ~95% code reuse

### Dual-Mode Architecture

The `ESPHOME-release/` folder is **dynamically built** from shared source files via `prepare-component-release.ps1` (Windows) or `prepare-component-release.sh` (Unix):

1. **Single Source, Dual Distribution**: Core business logic in `src/` is shared between standalone MQTT and ESPHome modes
2. **Release Preparation**: Build scripts copy entire `src/` tree + ESPHome adapter layer into `ESPHOME-release/everblu_meter/`
3. **Include Path Preservation**: No file modifications-pure structural copy preserves all relative includes
4. **Component Integration**: ESPHome loads all `.cpp`/`.h` files directly from the release package
5. **Maintenance Simplification**: Bug fixes and features in `src/` automatically included in next component distribution

This approach eliminates code duplication while supporting both MQTT discovery and native ESPHome integration seamlessly.

## [v2.0.0] - 2026-01-08

### AI Metadata

```yaml
release_type: major
base_branch: main
release_branch: historical
includes_prs: [37]
notable_superseded_work: []
scope_summary:
  - "Large architecture refactor to adapter/dependency-injection design"
  - "Initial dual-target foundation for standalone MQTT and ESPHome component mode"
  - "ESPHome support introduced but not yet production-hardened in this release"
metadata_status: derived_from_main_tag_range_and_pr_descriptions
```

Major architectural refactor with ESPHome integration support.

### Added

- **ESPHome Integration** (⚠️ UNTESTED): Custom component with 15+ sensors, example YAMLs, and documentation
- **Dependency Injection Pattern**: Abstract interfaces (IConfigProvider, ITimeProvider, IDataPublisher) for platform-agnostic operation
- **Dual-Mode Support**: Choose between standalone MQTT or ESPHome with ~95% code sharing
- WiFi Serial Monitor support for remote debugging

### Changed

- Reorganized code structure: `adapters/`, `core/`, `services/` directories
- MeterReader now platform-agnostic using dependency injection
- Improved separation of concerns and maintainability

### Fixed

- Missing includes causing compilation failures
- WiFi Serial Monitor now captures all MeterReader logs
- ESP32 build error with watchdog timer include

### Testing

- ✅ Standalone MQTT mode tested on ESP8266
- ⚠️ ESPHome integration UNTESTED - use with caution

### Breaking Changes

- Source code structure reorganized
- Internal APIs changed due to adapter pattern

⚠️ **Note**: ESPHome component is untested. Standalone MQTT mode validated on hardware.

## [v1.2.0] - 2026-01-07

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

- Major release version bump.

## [v1.1.7] - 2025-01-07

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.6:

### Fixed in v1.1.6

- Automatically append METER_SERIAL to MQTT client ID to prevent conflicts when running multiple devices on the same broker (#35)
- Restored Home Assistant button discovery by removing unsupported per-button availability payloads
- Device now gracefully handles missing CC1101 radio without continuous reboots
- CC1101 State sensor now shows "unavailable" instead of "Idle" when radio is not connected
- WiFi and MQTT functionality maintained even when CC1101 radio is disconnected

## [v1.1.6] - 2026-01-07

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.5:

- Add support for gas meters in addition to water meters (Issue #32)
- Add `METER_TYPE` configuration option to select between water (default) or gas meters
- Gas meter readings automatically convert to cubic meters (m³) with configurable divisor
- Add WiFi-based TCP serial monitor for remote debugging via Telnet (disabled by default)
- Add support for multiple board environments in OTA configuration
- Add OTA update support for all boards with intelligent device boot detection
- Add `MAX_RETRIES` configuration option for customizable retry behavior
- Fix auto-alignment to only apply to scheduled reads, not manual MQTT reads (Issue #34)
- Update MQTT discovery and Home Assistant integration for both meter types
- Improve logging with consistent context prefixes for easier debugging
- Rename MQTT entities from `water_meter_*` to `everblu_meter_*` for clarity
- Update documentation with comprehensive setup and configuration guides

## [v1.1.5] - 2025-11-18

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.4:

- Address Copilot AI review feedback
- Fix critical VLA stack overflow bug causing data corruption (Issue #20)
- Add `.txt` versions of datasheets
- Document dredzik improvement experiments and validate 4x oversampling strategy
- Add error handling for invalid `reads_counter` values during meter report parsing

## [v1.1.4] - 2025-11-18

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.3:

- Fix MQTT discovery JSON construction issues and improve overall code quality
- Fix MQTT discovery for water meter reading sensor
- Improve MQTT topic initialization for meter serial handling
- Add optional MQTT debugging output
- Prefix MQTT topics and entity IDs with `METER_SERIAL` to support multi-meter deployments

## [v1.1.3] - 2025-11-18

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.2:

- Enhance RADIAN CRC validation to handle frame length discrepancies
- Add CRC-16/KERMIT verification for RADIAN frames
- Add CRC validation support for RADIAN protocol frames in the CC1101 interface
- Improve error logging around CRC failures

## [v1.1.2] - 2025-11-18

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.1:

- Implement automatic wide-frequency scan control on first boot
- Add functions to update and validate reading schedule times using local and UTC time
- Fix multiple definition of `validateConfiguration` (Issue #22)
- Clean up formatting and improve readability of `getch` function
- Add configuration validation helpers with corresponding unit tests
- Add comprehensive Doxygen-style API documentation and `API_DOCUMENTATION.md`

## [v1.1.1] - 2025-11-17

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.1.0:

- Add additional plausibility checks for parsed meter readings (liters) to reject clearly impossible totals before publishing
- Harden historical volume validation to discard inconsistent history blocks while keeping valid primary meter fields
- Make historical attributes JSON generation more robust by using a larger buffer, tracking remaining space, and avoiding malformed payloads on truncation

## [v1.1.0] - 2025-11-17

### AI Metadata

```yaml
release_type: minor
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.0.1:

- Add first-layer protection against corrupted RADIAN frames using decode-quality and plausibility checks
- Prevent obviously invalid meter data from being published to MQTT
- Surface firmware version (`EVERBLU_FW_VERSION` from `version.h`) as Home Assistant device software version via MQTT discovery
- Add retry handling, frequency scan notifications, and connectivity watchdog
- Add timezone offset support
- Add datasheets to the repository

## [v1.0.1] - 2025-11-01

### AI Metadata

```yaml
release_type: patch
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

What's changed since v1.0.0:

- Add WeMos D1 Mini board configuration to release workflow
- Make decoder tolerant to stop-bit errors and fix FALSE macro usage
- Add CC1101/RADIAN debug output control to `private.h` and `cc1101.cpp`
- Rename `config.h` to `private.h` and update related documentation
- Update `.gitignore`

## [v1.0.0] - 2025-10-30

### AI Metadata

```yaml
release_type: major
base_branch: main
release_branch: historical
includes_prs: unknown
notable_superseded_work: []
scope_summary: []
metadata_status: inferred_from_changelog
```

- Initial tagged release

---

Format inspired by Keep a Changelog. For full details, see the Git commit history and GitHub Releases.
