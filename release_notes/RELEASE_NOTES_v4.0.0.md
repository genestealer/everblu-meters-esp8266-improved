# Release Notes - v4.0.0

New read-only reads you can run by hand (the meter's listening hours, a raw flow value, its full stored history and an experimental read for modules that ignore the normal one), replies received to their own length, frequency scans that wake the meter less and say how often they woke it and MQTT fixes for Home Assistant entity IDs and the Wi-Fi serial monitor.

**v4.0.0 has no breaking changes and needs no configuration change.** Existing configurations build and read as before. The points below say what to check after the update.

## Upgrade notes

- **No configuration change is needed** in either build. Scheduled reads, monthly history and the existing sensors work as before. The new reads stay off until you add them (see [Optional read-only reads](#optional-read-only-reads)).
- **A frequency scan's result now ends with its wake-up count.** The final scan message in the ESPHome `status` sensor and the MQTT `status_message` topic gains a suffix with the count, so `Deep scan failed - no meter response` becomes `Deep scan failed - no meter response (211 wake-ups sent)`. An automation that compares the whole text no longer matches: check how the text starts instead.
- **MQTT: entity IDs on Home Assistant 2026.4 or later** ([#277](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/277)). Earlier firmware suggested each entity's ID in a form that Home Assistant 2026.4 stopped reading. Entities it created on 2026.4 or later got IDs made from the device and entity names instead, for example `sensor.everblu_meter_1234567_reading_total`. They keep those IDs after the update, because Home Assistant only uses the suggested ID when it first creates an entity. To use the IDs in `docs/METER_PREFIX_CONFIGURATION.md`, rename the entities in Home Assistant (**Settings > Devices & services > Entities**, then the entity's settings). Renaming keeps their history. Entities created on an earlier Home Assistant are not affected and new entities get the documented IDs.
- **ESPHome: buttons act on the next pass of the main loop.** The read, scan, frequency reset, optional read and Diagnostic Report buttons no longer run inside the press itself. From Home Assistant you will not notice. A `logger.on_message` or `on_value` automation that presses one of them no longer starts it in the middle of another radio exchange. Stop Reading still acts at once.

## Highlights

- **Optional read-only reads** ([#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188), [#166](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/166), [#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)): buttons that read the meter's listening hours and weekdays, a raw flow value and the full stored consumption archive, plus an experimental read for modules that do not answer the normal read ([#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156)). Off unless you add them. They never run on their own.
- **Replies are received to their own length** ([#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)) instead of a fixed 124 bytes. A normal reading is received exactly as before.
- **Frequency scans say how many times they woke the meter** and wake it less ([#249](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/249)). The Diagnostic Report shows the last scan.
- **MQTT: new entities get the documented IDs** on Home Assistant 2025.10 and later ([#277](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/277)).
- **MQTT: the Wi-Fi serial monitor shows every log line** ([#278](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/278)).
- **Documentation brought up to date** after the protocol work ([#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199)), with a new inventory of every field the meter's replies carry ([#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188)).

## Optional read-only reads

Four reads that the firmware has not sent before are now available as buttons. Each one is a read request: it does not change the meter's clock, settings or stored frequency offset. The send guard added in v3.8.0 still checks every request against a list of exact read requests before the radio is used. These reads never run at boot, on the reading schedule, as a retry or as part of a scan.

| Read | What you get |
| --- | --- |
| Wake profile | The meter's opening and closing hours in meter time and the weekdays it listens. This is separate from the reader's own reading schedule |
| Current flow | A raw flow value. Its units and scaling are not confirmed yet, so it has no unit |
| Full FDR | The meter's full stored consumption archive (180 bytes, in Base64) and the settings needed to decode it. It is raw: the reader does not date the intervals or turn them into statistics |
| Frame 1 (experimental) | One attempt at a different read for modules that ignore the normal one ([#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156)). Its result is kept apart from the normal volume and history |

Each press wakes the meter once (Full FDR up to twice) and adds one to its read counter for each request it hears. Use them sparingly while the meter is awake. A failed read leaves the last good result unchanged and there are no retries. An optional status entity reports the last attempt.

The wake profile, current flow, full FDR and frame 1 reads were tested on one of the maintainer's meters with ESPHome. In the MQTT build the shared read and formatting code has host tests and CI builds the firmware with the reads on, but its command topic and buttons have not been tried on a device. Frame 1 has not yet been tried on a module that ignores the normal read. Thanks to mnbf9rca for the full FDR frame layout and storage order work in [PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165).

**ESPHome**: add the button and its result entities to the meter's `everblu_meter:` entry. For example:

```yaml
everblu_meter:
  meter_code: "21-1234567-180"
  # ...your existing settings
  read_wake_profile_button:
    name: "Read Meter Wake Profile"
  wake_profile:
    name: "Meter Wake Profile"
  extra_read_status:
    name: "Optional Read Status"
```

The other pairs are `read_current_flow_button` with `current_flow_raw`, `read_full_fdr_button` with `fdr_archive` and `fdr_archive_metadata` and `try_frame1_button` with `frame1_reading`. A button without its result entities, or the other way round, fails validation. Use the native API or local automations. If your device has `web_server:`, these buttons need ESPHome 2026.11.0 or later, `internal: true` on each button and `include_internal` left off; otherwise the configuration fails validation, so that the web page cannot press them. The component never publishes these buttons over ESPHome's `mqtt:` component, because a retained command could repeat a read; their results are published as usual.

**MQTT**: add `#define ENABLE_OPTIONAL_READS 1` to `include/private.h` and rebuild. It costs about 1.2 KB of RAM on an ESP8266. With Home Assistant discovery on, the buttons appear on the device. They publish to `<base>/extra_read`, so your MQTT user needs publish and subscribe access to that topic. Never send these commands with the retain flag; the firmware clears a retained one before it subscribes. The results are retained topics: `wake_profile`, `current_flow_raw`, `fdr_archive` (samples and settings in one message) and `frame1_reading`, plus `extra_read_status`. `docs/MQTT_TOPICS.md` describes each one.

## Replies received to their own length

The receiver now reads a reply's length byte as the reply arrives and keeps exactly that many bytes, up to 139, instead of always capturing 124. The normal 124-byte reply and the 18-byte acknowledgement are received exactly as before, so a normal reading does not change. Other effects:

- A reply without its optional history part (52 bytes) is no longer followed by radio noise that could be read as history.
- A one-byte reply is logged with its code and counted as a failed read.
- When the acknowledgement arrives late, in the time meant for the data, it is recognised and the firmware listens once more for the data instead of failing the read.
- With `debug_cc1101: true` (ESPHome) or `DEBUG_CC1101 1` (MQTT) the acknowledgement's bytes are logged after the data, with whether it is a valid acknowledgement from the meter.

## Frequency scans and their cost

Every step of a frequency scan is a full reading. Each one the meter hears adds one to its read counter and uses some of its battery.

- **Scans report their wake-ups.** When a scan ends, the log, the ESPHome `status` sensor and the MQTT `status_message` topic give the number of requests it sent. This covers Deep Scan, Frequency Scan, the automatic scan after failed reads and the scan at first start. A failed scan at the default 433.82 MHz sends 211 requests (Deep Scan) or 244 (recovery scan). Requests that were never sent are not counted.
- **Fewer requests after the first answer** ([#283](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/283)). Once the meter answers, a scan usually sends 15 to 18 more requests to fine-tune and check the frequency, down from 21 to 24. It still checks the chosen frequency before saving it.
- **The Diagnostic Report** has a new `Last frequency scan:` line with the last scan's result and wake-up count, or `none since start-up`. With several meters in ESPHome each meter's report shows its own scan.
- The beginner frequency page, the FAQ and the troubleshooting page explain the cost and say not to run scans often.

## MQTT fixes

- **Entity IDs** ([#277](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/277)). Discovery messages now also send `def_ent_id`, which Home Assistant 2025.10 and later read, so new entities get the IDs in the documentation again and `ENABLE_METER_PREFIX_IN_ENTITY_IDS 0` gives unprefixed IDs. The older `obj_id` is still sent for earlier Home Assistant versions. Unique IDs are unchanged. See the upgrade notes for entities created on Home Assistant 2026.4 or later.
- **Wi-Fi serial monitor** ([#278](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/278)). With `WIFI_SERIAL_MONITOR_ENABLED 1`, frequency scans, the monthly history printout and the schedule, storage and NTP messages now reach the monitor as well as the USB port. Each line still reaches the USB port once.

ESPHome is not affected by either.

## Documentation

- The frequency pages now say the radio listens through a 58 kHz filter and corrects about 14.5 kHz by itself, not 270 kHz and 67.7 kHz. The history, frame validation and protocol pages describe the current code ([#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199)).
- Four out-of-date pages moved to `docs/archive/`: the API documentation, GDO2 FIFO management, SPI reliability guide and ESPHome build notes. The GDO2 section of `docs/HARDWARE.md` now explains the start-up self-test and the "GDO2 still HIGH" warning. The build and validation errors point to it.
- `docs/protocol/RADIAN_FIELD_INVENTORY.md` maps every field in the replies the firmware reads to its evidence and its parser ([#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188)). It sets out the evidence that an older Cyble RF's daily window can be programmed. Changing the weekdays or schedule on the modules we have is not proven.

## What's Changed

- Capture replies to their own length (#198 step 1: variable receive length) by @genestealer in [#269](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/269)
- Build and allow 0x70 frames 1, 7, 8 and 0x6A blocks 3, 36 (#198 step 2: read requests, not sent yet) by @genestealer in [#270](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/270)
- Report the wake-ups each frequency scan sends (#249 items 1 and 2) by @genestealer in [#271](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/271)
- Meter reads: add opt-in diagnostics and full FDR (#198 step 3) by @genestealer in [#272](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/272)
- Show the last frequency scan in the Diagnostic Report (#249 follow-up) by @genestealer in [#273](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/273)
- Test that a failed restore after a frequency scan shows Error (#273 review follow-up) by @genestealer in [#275](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/275)
- Docs: bring the pages up to date after the protocol refactor (#199) by @genestealer in [#276](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/276)
- Docs: archive four out-of-date pages and point GDO2 messages to HARDWARE.md (#199) by @genestealer in [#279](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/279)
- MQTT: send def_ent_id so new entities get the documented IDs (#277) by @genestealer in [#280](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/280)
- MQTT: send every log line to the Wi-Fi serial monitor (#278) by @genestealer in [#281](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/281)
- Docs: inventory meter replies and listening schedule by @genestealer in [#282](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/282)
- Frequency: reduce scan confirmation reads by @genestealer in [#283](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/283)
- Fix two review findings: defer ESPHome radio buttons (#272) and unsent scan wake-ups (#271) by @genestealer in [#285](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/285)
- Tests and docs: follow-ups to the 31 Dec and 1 Jan reviews and Codecov lines by @genestealer in [#286](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/286)
- CI: upload only gcovr's merged coverage report to Codecov by @genestealer in [#287](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/287)
- Fix the v4.0.0 release review findings by @genestealer in [#290](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/290)

## Issues closed

- [#166](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/166) Retrieve full FDR data
- [#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188) Read meter weekdays and additional RF data; investigate listening-schedule configuration
- [#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198) Protocol refactor: variable receive length and new reads
- [#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199) Protocol refactor: documentation clean-up
- [#249](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/249) Frequency scans use the meter's read counter and battery
- [#277](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/277) MQTT: Home Assistant discovery sends obj_id, which Home Assistant 2026.4 dropped; use default_entity_id
- [#278](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/278) MQTT: the Wi-Fi serial monitor misses log lines from frequency scans, history and other services

[#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156) (AnyQuest Cyble Basic: no response) stays open until someone with such a module can try the frame 1 read.

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.8.0...v4.0.0>
