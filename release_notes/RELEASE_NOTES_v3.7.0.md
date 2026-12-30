# Release Notes - v3.7.0

New opt-in radio options for meters that do not answer, gas volumes in m³ on ESPHome, a round of fixes from the v3.6.0 review and a stronger test and CI setup. No breaking changes; ESPHome gas users see one jump in the Energy dashboard (see the upgrade notes).

v3.6.1 was planned as a patch release with the fixes alone. It is folded into this release, because the new radio options add configuration keys.

## Highlights

- **Wake-up length and stop-bit options** (`wakeup_duration`, `tx_stop_bits`; `WAKEUP_DURATION_MS`, `TX_STOP_BITS`) for meters that never answer ([#200](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/200), [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156)). Off by default: with neither set, the device sends the same bytes as v3.6.0.
- **ESPHome gas meters report m³** ([#189](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/189)). The volume sensor was 100 times too large.
- **ESPHome 2026.1 and 2026.2 compile again.** Every ESPHome release from now on is also tested against `main` and `develop` before you update.
- **Fixes from the v3.6.0 review** ([#208](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/208)) in the reader, the scheduler and both builds, including a held-up scheduled read that was taken twice. MQTT delayed calls also no longer stall after 49.7 days of uptime.
- **ESPHome Last Error clears after a good read.** It used to keep the last failure, even after a retry succeeded.

## Wake-up length and stop bits

Some meters, such as the AnyQuest Cyble Basic in [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156), never answer at all. Two things about the request are easy to vary and might matter to them:

- **The wake-up burst** before each request can be 2 s (default), 2.5 s or 3 s. The meter checks for a wake-up about every 2 s, so a longer burst gives it more chances to notice.
- **The stop bits after each request byte** can be 3 (default) or 2. The meter itself sends 2. With 2 the request is 36 bytes instead of 39.

On ESPHome they are set per meter, so meters sharing one radio can differ:

```yaml
everblu_meter:
  meter_code: "21-1234567-180"
  wakeup_duration: 3s   # 2s (default), 2.5s or 3s
  tx_stop_bits: 2       # 3 (default) or 2
```

On the MQTT build, add `#define WAKEUP_DURATION_MS 3000` and `#define TX_STOP_BITS 2` to `include/private.h`. Any other value stops the build with a message.

Neither change is known to help yet. Try them only on a meter that does not answer, one at a time. Go back to the defaults if nothing changes. Please report what you find on [#156](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/156). The transmit loop's time limit now follows the burst length; the old fixed limit would have cut a 3 s burst short.

## Gas volumes in m³ on ESPHome

ESPHome published the meter's raw gas index labelled m³, so 814.15 m³ showed as 81415 ([#189](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/189)). The volume sensor now divides by `gas_volume_divisor` (100 unless you set it) and shows 3 decimal places. Thanks to @RainGiving for the fix ([#192](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/192)).

The history JSON stays in the meter's own units. The gas section of `ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md` shows templates that divide it by the same divisor. MQTT already reported gas correctly.

## Fixes from the v3.6.0 review

- **A scheduled read held up by a scan is no longer taken twice.** The confirmation read after the scan now serves it; if that read misses, the scheduled read still runs after the cooldown.
- **MQTT delayed calls are safe across the `millis()` wrap.** Read retries, the scheduler's poll and the confirmation read used EspMQTTClient's delayed calls, which can stall for 49.7 days at the wrap: scheduled reads stopped, or scan and reset commands were refused. A wrap-safe queue now runs them.
- **The MQTT scheduler could skip a day** after a late read or an auto-align that moved the time earlier. It now checks every 500 ms, still reading once a day.
- **The recovery scan is re-armed when scheduled readings are off**, so one empty scan no longer turns recovery off for good.
- **Radio Connected goes off when a recovery scan finds the radio dead** (ESPHome).
- **Stop on one meter during another meter's scan** cancels that meter's own retries (ESPHome, several meters).
- **State on reconnect shows a scan or read already running** instead of Idle, on both builds.
- **Busy MQTT commands say so** with a `Busy: ...` status message instead of doing nothing.
- Smaller fixes: a failed confirmation read counted twice in Failed Reads, MQTT scan buttons without availability, clearer log messages.

## Also in this release

- **Testing**: mutation tests for the receive path, a sanitiser build of the host tests and simulated meters built from recorded scans, including sweeps of the maintainer's meters ([#230](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/230)). `scripts/run-tests.ps1` now also compiles the ESPHome test configs and runs the linters.
- **CI**: one `CI passed` check that waits for all the others, a watch that tests each new ESPHome release and beta, the release workflow waiting for green CI, GitHub Actions moved to their Node 24 versions and CI that works on forks ([#167](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/167)).
- **Docs**: `docs/README.md` indexes the guides, old reports moved to `docs/archive/`, reference material grouped by source with searchable Markdown copies, reviewed research notes in `research/`, `THIRD_PARTY_NOTICES.md` for the `radian_trx`-derived code and the line coding described correctly as NRZ.

## Upgrade notes

- **No configuration change is needed.** The new options are off by default.
- **ESPHome gas users:** the volume drops by your divisor (100 by default) at the first reading. Home Assistant treats it as a meter reset, so the Energy dashboard shows one large jump at that hour; correct it in Developer tools, Statistics. Remove any template or filter that already divided the reading. Water meters are unaffected.
- **MQTT users:** no topic or `private.h` change is needed. An older `private.h` without the new options keeps the current behaviour.

## What's Changed

- Fix CI and release tooling for forks and macOS by @mnbf9rca in [#164](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/164)
- Fix ESPHome 2026.1 and 2026.2 API compatibility by @mnbf9rca in [#168](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/168)
- docs: describe the RADIAN line coding as NRZ with 2 stop bits from the meter by @genestealer in [#190](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/190)
- Apply each gas meter's volume divisor in ESPHome by @RainGiving in [#192](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/192)
- Make run-tests.ps1 cover the merge checklist and drop the duplicate hook by @genestealer in [#213](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/213)
- Add a CI gate and an ESPHome release watch, tighten releases by @genestealer in [#214](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/214)
- Clear the remaining markdownlint issues and check Markdown on commit by @genestealer in [#215](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/215)
- Replace the TOC Generator workflow with a doctoc pre-commit hook by @genestealer in [#216](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/216)
- Divide gas history values in the Home Assistant guide by @genestealer in [#217](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/217)
- Point pre-commit.ci autoupdates at develop and bump markdownlint-cli2 by @genestealer in [#218](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/218)
- Test the gas volume decimals default and fix the counter description by @genestealer in [#219](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/219)
- Fix the v3.6.0 review findings (#208) by @genestealer in [#221](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/221)
- Make the MQTT build's delayed calls safe across the millis() wrap by @genestealer in [#222](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/222)
- Add parallel-agents claims, git-guard and worktree scripts by @genestealer in [#223](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/223)
- Archive old docs and reorganise the reference material by source by @genestealer in [#226](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/226)
- Track reviewed research in Git and add the clean-room legal section by @genestealer in [#227](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/227)
- Add opt-in wake-up length and stop-bit options (#200) by @genestealer in [#228](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/228)
- Update GitHub Actions to their current majors (#220) by @genestealer in [#229](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/229)
- Test harness: mutation tests, sanitisers and simulated meters (#230, part 1) by @genestealer in [#232](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/232)
- Clear the ESPHome Last Error sensor after a successful read by @genestealer in [#234](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/234)
- Capture sweeps of M1 and M3 as fixtures (#230, part 2) by @genestealer in [#237](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/237)
- Fix the docs findings from the v3.7.0 release review by @genestealer in [#239](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/239)

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.6.0...v3.7.0>
