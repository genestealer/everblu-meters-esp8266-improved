# Release Notes - v3.6.0

A calibration and scheduling release. Frequency calibration is now per meter, scans find meters that earlier `develop` builds missed, new sensors show when the meter is really awake in local time, and several ways a daily read could be silently skipped are fixed. One breaking change affects ESPHome users with a Home Assistant template that reads the `history` array.

## Highlights

- **Per-meter frequency calibration.** Each `everblu_meter:` entry keeps its own base frequency, saved offset, sensors and scan buttons. The offset v3.5.x saved is carried over, so no scan is needed after upgrading. Multi-meter YAML needs updating; see the upgrade notes.
- **Scans that verify where the meter last answered** ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)). Some meters stay silent when asked about 9.5 kHz below the last frequency they answered on, which made earlier test builds miss readings.
- **Wake window in local time** ([#185](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/185)). New diagnostic sensors correct the meter's wake and sleep hours for its clock error, and auto-align uses them.
- **`Frequency Scan` and `Stop Frequency Scan` on the MQTT build**, and scans step from the main loop so Wi-Fi and MQTT stay up for the duration.
- **Scheduled reads are no longer lost** to a one-second timing window, an unset clock at boot, an in-progress scan or a configured day of week that was never applied.
- **New opt-in to turn automatic daily reads off** on both targets ([#159](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/159)).
- **Breaking:** the cumulative `history` array is out of the ESPHome history JSON, which fixes the sensor showing as `unknown` ([#67](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/67)).

## Breaking change: the ESPHome history payload

Home Assistant rejects an entity state longer than 255 characters and renders the entity as `unknown`. Thirteen seven-digit cumulative readings put the history document well past that limit, which is the root cause of [#67](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/67).

Before:

```json
{"history": [667441, ..., 792364], "monthly_usage": [16773, ...], "current_month_usage": 7276, "months_available": 13}
```

After:

```json
{"monthly_usage": [16773, ...], "current_month_usage": 7276, "months_available": 13}
```

The `monthly_usage` deltas are small enough to always fit. The sensor also publishes a valid empty document at boot, and on a read that decoded no history, instead of going `unavailable`, so a template parsing the JSON never sees `unknown`. History is published on every successful read, so a read without history clears the sensor rather than leaving the previous payload in place.

The MQTT build publishes history as an attribute, which has no length limit, and still carries the full cumulative series. It is unaffected.

## Per-meter calibration

Calibration was previously one offset shared by every meter on the device, which is wrong on two counts: the drift being corrected is in each meter's crystal, and a scan started for one meter could be reset or cancelled from another meter's buttons.

It was worse than shared, in fact. `FrequencyManager::begin()` ran once per `everblu_meter:` entry against a single global base frequency, so whichever entry initialised last decided the frequency for all of them and a scan always swept around that value rather than the triggering meter's. That was documented as a limitation in v3.4.0 and carried a warning in `example-multi-meter.yaml`. Each meter now keeps its own base frequency, so a per-entry `frequency:` finally means what it says.

Each entry now has its own base frequency, saved offset and `frequency_estimate` sensor, plus its own Scan, Deep Scan, Reset and Stop buttons. A read reapplies that meter's tuning before transmitting. On first boot after upgrading, each meter adopts the single offset v3.5.x saved for the radio, and Reset Frequency Offset removes that old value too, so a reset still sticks after a reboot. Pressing Stop on a meter that did not start the running scan now reports `Scan belongs to meter NN-NNNNNN - use that meter's Stop button` to that meter's Last Error sensor, instead of appearing to do nothing.

The practical consequence for multi-meter users is a YAML change: the calibration entities used to be radio-global and the example told you to declare them on the first meter only. They belong on every meter now. See the upgrade notes below.

## Scans

Scans run in stages on both targets: wide acquisition in nominal 10 kHz jumps, one nominal 2.5 kHz fallback pass if that finds nothing, then a short refinement window around the first response. Candidates are ranked on decode reliability before FREQEST is consulted, and the winner is verified before it is saved. Among equally good candidates the latest one sampled wins, so verification reads close to the last frequency that answered. Test builds verified at the first response instead, about 9.5 kHz lower, and some meters (rommess's among them) stay silent that far below: every scan failed, put the old tuning back and the readings were missed ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)). A local recovery scan, and the Frequency Scan button, start at the saved tuning, step outward and widen only if nothing answers.

Two things make a scan cost less than it used to:

- **Cost after the first response is fixed.** The scanner used to walk outwards from the first decode until five consecutive misses closed each edge, then sweep everything in between at 793 Hz. That treats a missed reply as evidence the tuning is wrong. It is not: the meter decodes over a span far wider than the scan can resolve, and a miss usually means the meter was not transmitting just then. One field log has the same setting reading nothing at 18:31:55 and reading the meter at full strength ninety seconds later. The scan mapped a 171 kHz band out of that, queued a 25 minute sweep, and drew its upper edge below the frequency the meter was known to answer on. It now samples nine settings spanning ±9.5 kHz around the first response, twice each, and goes to verification: about 20 reads rather than 400. A response that cannot be reproduced no longer ends the scan either; the sweep carries on from where it left off, up to twice per scan.
- **A successful scan takes the reading straight away.** A scan only reaches a verified result by decoding frames, so the meter is provably awake at that moment. The reader used to publish the new offset and go idle, leaving a recovery scan to sit out the full `retry_cooldown` on a calibration it had just proven. It now takes one confirmation read, reported on ESPHome as `Confirming new calibration`. It is a single attempt: a miss ends the failure streak rather than starting a fresh retry cycle.

Cancelled or unsuccessful scans restore the previous tuning, a radio fault aborts the scan, first-time calibration requires verification, and stored offsets are accepted up to ±200 kHz, as in v3.5.3. Frequency-word conversion rounds to the nearest register value, and FREQEST is sampled at data-frame sync rather than after decoding and logging.

The frequency offset is no longer adjusted from FREQEST after each read. Read at frame sync it shows -1 or 0 at any tuning, so it cannot follow drift; v3.5.x read it after the frame, where it sat near its limit and moved the offset about 7 kHz per read. `adaptive_threshold` and `ADAPTIVE_THRESHOLD` now have no effect, and the Frequency Estimate sensor is still published.

`debug_cc1101: true` no longer floods a scan log with frame hex dumps. The dumper wrote to the log directly and escaped the suppression the scan sets up for itself; frame dumps were 35% of one reported scan log.

## Wake window in local time

The meter reports its wake and sleep hours on its own clock, which is often wrong: it drifts, ignores summer time or is set to another zone. Each read now compares the meter's clock with the device's time and publishes five diagnostic entities on both builds: Wake Time (Local), Sleep Time (Local), Next Wake, Next Sleep and Meter Clock Offset (minutes). On ESPHome the keys are `wake_time_local`, `sleep_time_local`, `next_wake_time`, `next_sleep_time` and `meter_clock_offset`; on MQTT the topics are `wake_time_local`, `sleep_time_local`, `next_wake`, `next_sleep` and `meter_clock_offset`.

Auto-align now moves the read time into that corrected window, to the minute. On ESPHome, `auto_align_time` was accepted but never applied; it now works, and it defaults to `true`, so your read time may move after the first scheduled read.

## Turning off automatic readings

Set `DISABLE_SCHEDULED_READINGS` to `1` in `include/private.h`, or `disable_scheduled_readings: true` in the ESPHome YAML, and the daily read is skipped. Manual and on-demand reads still work, so the meter is read only when you ask for it. This matters where the utility's own read counter is checked against their scheduled read count, and for anyone who wants to sample a meter occasionally rather than daily.

## Scheduling fixes

Five separate ways a day's reading could disappear:

- **ESPHome without `api:` never took a scheduled reading.** Scheduled reads wait for Home Assistant. Only an API connection opened that gate, so a device without `api:` read only when asked. This affected v3.5.2 and v3.5.3.
- **The configured day of week was ignored on the MQTT build.** `main.cpp` never applied `DEFAULT_READING_SCHEDULE` to the schedule manager, so a weekdays-only setting appeared in the logs and in Home Assistant discovery while the reading day came from the default. ESPHome was unaffected.
- **The read fired only on the exact `:00` second.** A blocking read, a scan or a reconnect spanning that one-second window lost the day's reading. It now fires anywhere inside the scheduled minute, latched to one occurrence per day.
- **The 1970 clock at boot could satisfy a 00:00 schedule** and consume the day's read before NTP had synced. The scheduler now waits for a plausible epoch.
- **A scheduled read during a frequency scan was dropped**, not deferred, and lost until the next day. The occurrence is now remembered and taken once the radio is free, which matters because a staged scan, or the cooldown after a failed read, can easily run past the scheduled minute.

The once-per-day latch is also keyed on the full date rather than the day of year, which restarted at 0 each January and would have suppressed the next year's occurrence of the same day.

## Also in this release

- **Readings are kept when the meter's read counter wraps through 255 and 0, or when battery life is reported as 0xFF** ([#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170)). Both were discarded as invalid frames. An unreported battery shows as unknown on ESPHome; on MQTT the `battery` topic is skipped and the JSON payload carries -1.
- **The README is now a short onboarding guide**, from the meter label to the Energy dashboard, with the reference material moved into `docs/`.
- **NTP sync no longer stalls the MQTT connect callback.** It spun in a `delay()` loop for up to 10 seconds on every reconnect, holding up `mqtt.loop()` and `ArduinoOTA.handle()`.
- **The standalone build stopped re-scanning on every boot.** It inferred "no calibration stored" from an offset of exactly 0.0 kHz, so a device whose crystal is on spec never recognised its own saved calibration and spent about two minutes scanning before every MQTT connection.
- **A very weak signal was reported as "too strong".** The dBm conversion returned `int8_t` and the weakest readings map below -128 dBm, which wrapped to a positive number and satisfied the near-field saturation heuristic.
- **The ESPHome manual-read and deep-scan buttons are guarded like the others**, so a deep scan can no longer be launched on an unconfigured or busy radio. On the MQTT build, `Reset Frequency Offset`, `Deep Frequency Scan` and `Diagnostic Report` are likewise ignored during a scan or a retry sequence.
- **An unrecognised reading schedule now says so.** It used to match no day at all, so the device simply never read and gave no reason.
- **`example-advanced.yaml` compiles again**: the `Status` text sensor was missing the `id` its own automation refers to.
- **The release workflow no longer interpolates its dispatch input into a shell command.**
- **The radio read is now covered by host tests.** The simulated CC1101 models the FIFOs, so a full read - wake-up burst, both receive stages, decode, CRC and parse - replays real captured frames on every CI run, in the default, `debug_cc1101` and `DISABLE_GDO2_FIFO_MANAGEMENT` builds.
- Documentation for the frequency override ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)) and LilyGO T-Embed wiring ([#136](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/136)).

## Upgrade notes

- **No frequency scan is needed after upgrading.** Each meter adopts the offset v3.5.x saved for the radio on first boot. With several meters each one starts from that same value; run a scan on any meter that reads poorly.
- **ESPHome read times may move.** `auto_align_time` (default `true`) now works. Set it to `false` to keep your configured read time.
- **`adaptive_threshold` / `ADAPTIVE_THRESHOLD` no longer do anything.** You can leave them in your configuration.
- **Multi-meter setups: move the calibration entities onto every meter.** `frequency_offset`, `tuned_frequency`, `frequency_estimate`, `deep_scan_button` and `reset_frequency_button` were radio-global, and `example-multi-meter.yaml` told you to declare them on the first meter only. A YAML carried forward unchanged leaves meters 2 and up calibrating with no entities to show for it. The updated example shows the new layout.
- **The new per-meter `scan_button` is optional and additive**, as are the other per-meter buttons.
- **If you have a Home Assistant template reading `history.history[-1]`**, the newest cumulative snapshot is `volume - current_month_usage`, which is equal by definition. Updated templates are in `ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md`.
- **If you only use `monthly_usage`, `current_month_usage` or `months_available`**, no action is needed.
- **MQTT users are unaffected by the history change.** No topic, YAML key or wiring migration in this release; the new MQTT scan topics are additive.

## What's Changed

- Code review 2026-09: P1 fixes, NTP de-blocking, scheduler correctness by @genestealer in [#161](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/161)
- Fix open issues: disable scheduled readings (#159), history JSON (#67), schedule wiring; docs for #158/#136 by @genestealer in [#162](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/162)
- Add per-meter calibration, staged scans, and fix ESPHome history JSON by @genestealer in [#163](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/163)
- Bring v3.5.1 and v3.5.2 fixes forward to develop by @genestealer in [#177](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/177)
- docs: rewrite README as an onboarding guide by @genestealer in [#181](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/181)
- fix(#179): scan verification, v3.5.x offset carry-over, counter wrap and review findings by @genestealer in [#183](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/183)
- Port v3.5.3 offset range to develop by @genestealer in [#186](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/186)
- Add wake window sensors corrected for the meter clock by @genestealer in [#187](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/187)
- docs(readme): link the public project board by @genestealer in [#203](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/203)
- Fix Copilot review findings on #163 by @genestealer in [#204](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/204)
- Add code-review-and-quality skill for local PR reviews by @genestealer in [#205](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/205)
- Add review-pr skill for independent local PR reviews by @genestealer in [#206](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/206)
- Add an origin note to the code-review-and-quality skill by @genestealer in [#207](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/207)
- Fix the last review findings on #163 before v3.6.0 by @genestealer in [#209](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/209)
- Require a local review, tests and green CI before merging a PR by @genestealer in [#210](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/210)
- Fix the release review findings on #163 by @genestealer in [#211](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/211)
- Keep Last Month Total unavailable until history has a month by @genestealer in [#212](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/212)

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.5.3...v3.6.0>
