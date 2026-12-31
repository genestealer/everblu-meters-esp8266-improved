# Release Notes - v3.8.0

A published description of the RADIAN read protocol, a guard that lets the firmware send only the read request, corrected meanings for several of the meter's fields, 14 optional new sensors and frequency scans that cover the whole ±200 kHz range. No configuration change is needed, except for the MQTT build on an ESP32, where the radio's chip-select wire moves (see the upgrade notes). Some values in Home Assistant change once at the first reading.

## Highlights

- **Read-only RADIAN protocol description** (`docs/protocol/RADIAN_READ_PROTOCOL.md`, [#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)): how the meter is addressed and read, with the evidence for each fact.
- **The firmware can only send the read request** ([#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195)). Every request is checked against an allow-list before the radio is used.
- **Corrected field meanings** ([#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196), [#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170)): a battery byte of `0xFF` is 0 months, an index of 0 is a reading, the history skips months the meter did not record, replies are checked against the meter that was asked and volume units come from the meter's pulse value.
- **14 optional new sensors** from the reply the meter already sends ([#197](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/197)): pulse value, leak and backflow figures and the meter's alarm flags.
- **Frequency scans search ±200 kHz** ([#233](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/233)), the full range of offsets that can be saved, instead of ±150 kHz.
- **Meter-code check digits** are checked ([#246](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/246)) and an unset meter clock or wake hours the wrong way round no longer move the schedule ([#247](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/247)).
- **Beginner documentation** ([#263](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/263), [#264](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/264)): a short README, a step-by-step guide for each build and new pages in `docs/getting-started/` on checking your meter, choosing a build, parts, wiring, wake hours and frequency. The ESPHome guide starts from ready-made settings in `ESPHOME/packages/`.
- **Documentation website** at <https://genestealer.github.io/everblu-meters-esp8266-improved/> ([#267](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/267)): the guides with search, dark mode and a blog of releases.

## The RADIAN protocol description

`docs/protocol/RADIAN_READ_PROTOCOL.md` describes the read side of the protocol: addressing, the read commands, frame layouts, field sizes, byte order and the meaning of `0xFF` and other "not available" values. Each fact is marked verified, observed, app-only, doc-only, community claim or unconfirmed, by its evidence. Its sources, including the recovered 2016 recording of a real Itron handheld, are in `SOURCES.md` beside it. `FIRMWARE_DIFFERENCES.md` lists where the firmware differs from the protocol and which issue plans each fix. Write, settings and unlock commands are listed by code only, so that software can refuse them.

## Only the read request can be sent

Before the radio is used, the request is decoded again and checked against a list of exact requests. Today that list holds only the 0x40 read, with only the meter address free to vary. Anything else is not transmitted, in both builds. The read then ends at once and Status and Last Error say "Request blocked by send guard: firmware bug, report it". You should never see this; if you do, please open an issue.

The reply is now parsed through a table of its fields taken from the protocol description. This changes nothing on its own: a host test compares it with the old parser on every captured frame.

## Corrected field meanings

- **Battery `0xFF`** means the battery has passed its expected life. The Battery sensor now shows 0 months instead of unknown (ESPHome) or the last value (MQTT). A warning is logged with each such reading.
- **An index of 0 is a reading.** A new or reset meter reports 0. It was treated as a failed read, with retries, a cooldown and a recovery scan.
- **Monthly history** skips months of 0, which the meter did not record (for example before the module was fitted). A module fitted less than 13 months ago used to publish no history at all.
- **Replies must come from the meter that was asked**: a data frame that echoes this reader's address and carries the year and serial of the configured meter code. Anything else is discarded as "Frame received but meter fields invalid - check meter Year/Serial".
- **Volume units come from the meter's pulse value** (litres per pulse). Water: litres = index x pulse weight. Gas: m³ = index x pulse weight / 1000, unless you set a divisor. Every captured water meter is at 1 L per pulse and the one gas meter we hold a capture of is at 10 L per pulse, so both read as before.

## New sensors

Both builds can now publish: Pulse Value, Leak Threshold, Leak Days (this month), Backflow Volume, Battery Past Expected Life and binary sensors for the meter's daily leak and backflow flags and its battery, magnetic tamper, removal, stored removal, detection, memory and radio wake-up alarms. The meanings of the flags come from Itron's apps only; `ESPHOME/README.md` gives the evidence for each.

On ESPHome each is an optional key, so a configuration that uses none of them builds without them and keeps its RAM:

```yaml
everblu_meter:
  meter_code: "21-1234567-180"
  # ...your existing settings
  pulse_value:
    name: "Pulse Value"
  leak:
    name: "Leak"
  battery_past_life:
    name: "Battery Past Expected Life"
```

The other keys are `leak_threshold`, `leak_days`, `backflow_volume`, `backflow`, `battery_alarm`, `magnetic_tamper_alarm`, `removal_alarm`, `stored_removal_alarm`, `detection_alarm`, `memory_alarm` and `radio_wakeup_alarm`. On MQTT they are new retained topics with Home Assistant discovery (`docs/MQTT_TOPICS.md`); no existing topic changes.

The Meter Type entity now shows the meter's ID the right way round. It is stored reversed in the reply, so earlier versions showed `654321XX99` for a meter whose ID is `99XX123456`.

## Frequency scans cover ±200 kHz

Offsets up to ±200 kHz could be saved since v3.5.3 ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)), but the Deep Scan and the wide stage of the recovery scan stopped at ±150 kHz. A meter read at, say, +161 kHz that lost its calibration could never be found again. The wide sweep now covers exactly the range that can be saved, in both builds. A failed scan takes longer as a result (see the upgrade notes).

## Meter-code check and the meter's clock

- **Check digits**: the 3-digit suffix of the printed meter code is a check value over the year and serial. If it does not match, both builds log "check digits do not match year and serial: check the code on the meter label" at boot and ESPHome also warns when it validates the config. The meter is still read. A code without the suffix is not checked.
- **Unset meter clock**: a reply with year 0 and weekday 0 comes from a module whose clock was never set. The reading is kept but the clock is not used to correct the wake window.
- **Wake hours the wrong way round** (opening after closing) no longer set the wake window, Next Wake, Next Sleep or the auto-aligned read time. The previous ones stay and a warning is logged.

## Fixes from the v3.7.0 review

These come from [#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238):

- **ESPHome no longer loses a scheduled read** when a manual or boot read is still retrying through the scheduled minute. It runs once the retries end.
- **MQTT: a confirmation read dropped by a scan no longer hides the next failure** from Failed Reads (with `MAX_RETRIES 1`).
- **ESPHome with several meters**: CC1101 Connected stays off once any meter finds the radio dead. A Home Assistant reconnect while one meter is between retries shows the radio as Reading, not Idle.

Three more came from the v3.8.0 release review:

- **MQTT: a manual read after a failed scheduled read no longer moves the daily read time** ([#259](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/259)). It was treated as the scheduled read and auto-aligned the read time to the meter's wake window.
- **ESPHome: the read after a manual frequency scan no longer moves the daily read time** ([#260](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/260)). After a successful scheduled read, the confirmation read that follows a Deep Scan or Scan was treated as the scheduled read.
- **Both builds: the read after a manual frequency scan no longer moves the daily read time after a failed or stopped scheduled read either** ([#261](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/261)). The scheduled read never finished, so the confirmation read after a later Scan or Deep Scan took its place.

## Upgrade notes

- **MQTT on an ESP32: the radio's chip select moves from GPIO 5 to GPIO 25** ([#266](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/266)), the pin the ESPHome build uses. GPIO 5 is a strapping pin. Until now the MQTT build always used GPIO 5, so every ESP32 built for MQTT has its CSN wire there. Before or after updating, do one of these:
  - move the CSN wire from GPIO 5 to GPIO 25, or
  - keep the wire and add `#define CC1101_CS 5` to `include/private.h`.

  Without either, the radio is not found after the update. The boot log then says "ESP32: CC1101 CSN is on GPIO 25 since v3.8.0 (was GPIO 5)". So does the Last Error sensor until the next read attempt. The Diagnostic Report gives the same hint. ESP8266 boards and the ESP32-C3 are not affected, nor is ESPHome.
- **Otherwise no configuration change is needed.** The points below say what can look different in Home Assistant after the update.
- **MQTT: no frequency scan at boot unless you ask for one** ([#266](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/266)). A `private.h` without an `AUTO_SCAN_ENABLED` line used to run a Deep Scan of several minutes at start-up whenever no frequency offset was saved. Now it does not, matching `private.example.h`. A saved offset is not affected. To keep the old behaviour, add `#define AUTO_SCAN_ENABLED 1`, or press **Deep Frequency Scan** when you need one.
- **Gas meters: `gas_volume_divisor` no longer defaults to 100.** Without it the volume is worked out from the meter's pulse value. A gas meter at 10 L per pulse (the only kind we have a capture of) shows the same value as before. A gas meter at another pulse weight changes by a factor of 10 or more. Home Assistant treats a drop as a meter reset, so the Energy dashboard shows one large jump at that hour; correct it in Developer tools, Statistics. To keep the old value, set `gas_volume_divisor: 100` (ESPHome) or `#define GAS_VOLUME_DIVISOR 100` (MQTT). An MQTT `private.h` copied from an older example already has that line and keeps the old value. If the divisor differs from the meter's pulse value, a warning is logged once. The log summary shows the pulse value as `Pulse value (code)`.
- **Water meters** at 1 L per pulse (every one we have seen) see no change. A water meter at another pulse weight now shows litres instead of pulses: one large jump in the Energy dashboard, or a drop seen as a meter reset. Remove any template or filter that already scaled the reading.
- **Battery**: a meter whose battery has passed its expected life now shows 0 months (the MQTT `json` topic carries 0 instead of -1). A low-battery automation will fire. The new Battery Past Expected Life sensor shows the same state.
- **Meter Type** changes once to the meter ID the right way round. It is the same entity with the same history; on MQTT its discovery name is now "Meter ID". Update any automation or template that matches the old text.
- **History** lists only the months the meter recorded. On a module fitted less than 13 months ago, the MQTT `history` attribute has fewer than 13 entries, so a template reading `history[12]` should read `history[-1]`. The ESPHome History sensor's `months_available` counts the recorded months.
- **ESPHome packages are optional.** Your existing YAML keeps working. Before moving to the packages, read the v3.8.0 section of `ESPHOME/docs/UPGRADING.md`: a sensor whose name changes becomes a new entity in Home Assistant. On an ESP8266 the board can also forget its saved frequency offset once.
- **New sensors**: on ESPHome add the keys you want (see above). On MQTT the new entities appear through discovery on their own.
- **A failed scan takes longer.** A Deep Scan that finds nothing now wakes the meter 211 times instead of 159 (a recovery scan 244 times instead of 192), about 3 minutes longer. A scan that finds the meter costs about 5 more wake-ups.
- **Check-digit warning**: if the boot log says the check digits do not match, check the meter code against the label. The meter is still read, so nothing breaks while you do.

## What's Changed

- Fix #238 release review follow-ups: scheduler, reconnect state and tests by @genestealer in [#240](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/240) (merged into `main` by mistake, reverted there in [#242](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/242) and restored on `develop` in [#243](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/243))
- docs(research): read-only RADIAN protocol description (#194) by @genestealer in [#241](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/241)
- Protocol refactor: field-level 0x40 parser and send allow-list (#195) by @genestealer in [#244](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/244)
- Protocol refactor: semantic fixes (#196) by @genestealer in [#245](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/245)
- Check meter-code check digits; ignore unset meter clocks and reversed wake hours (#246, #247) by @genestealer in [#250](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/250)
- Protocol refactor: new sensors from the existing 0x40 reply (#197) by @genestealer in [#251](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/251)
- Replace the maintainer's meter serials in docs and tests with made-up ones by @genestealer in [#252](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/252)
- Search the whole storable offset range in frequency scans (#233) by @genestealer in [#253](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/253)
- Fix the v3.8.0 release review findings by @genestealer in [#256](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/256)
- Test the MQTT build's decisions after a read by @genestealer in [#258](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/258)
- MQTT: fix the scheduled-read flag after a failed read and test the remaining main.cpp decisions by @genestealer in [#259](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/259)
- ESPHome: a confirmation read after a manual scan is not the scheduled read by @genestealer in [#260](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/260)
- Show the frequency option in the water and gas examples (#233) by @genestealer in [#262](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/262)
- Docs: MQTT Get Started, shared beginner pages and a short README by @genestealer in [#263](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/263)
- Docs: ESPHome Get Started, beginner packages and checked examples by @genestealer in [#264](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/264)
- Docs: Get started with ESPHome, fixes from the device test by @genestealer in [#265](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/265)
- MQTT: ESP32 chip select on GPIO 25 like ESPHome, and no boot scan when AUTO_SCAN_ENABLED is missing by @genestealer in [#266](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/266)
- Docs: a Docusaurus documentation website by @genestealer in [#267](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/267)
- Fix the v3.8.0 release review findings after 86b534c by @genestealer in [#268](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/268)

## Issues closed

- [#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158) Frequency offset validation range (±100 kHz) too narrow for meters with larger deviation - no way to persist calibration or override base frequency in ESPHome variant
- [#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170) Valid frame (CRC OK) discarded when water meter reports battery as 0xFF
- [#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194) Protocol refactor: publish a RADIAN protocol description
- [#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195) Protocol refactor: field-level frame parser and send allow-list
- [#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196) Protocol refactor: semantic fixes
- [#197](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/197) Protocol refactor: new sensors from the existing 0x40 reply
- [#238](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/238) Release review follow-ups: scheduler, reconnect state and tests
- [#246](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/246) Check the meter-code check digits
- [#247](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/247) Reject an unset meter clock and wake hours the wrong way round

[#233](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/233) (scan frequency out of range) stays open until its reporter confirms the wider scan finds their meter.

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.7.0...v3.8.0>
