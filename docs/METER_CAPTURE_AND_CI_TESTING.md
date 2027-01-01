# Meter Capture and CI Fixture Testing

This guide lets you capture real meter frames on hardware and replay them in GitHub Actions without RF hardware.

## 1) Enable frame dump logs

Enable CC1101 debug logs in your local firmware config.

**MQTT standalone** - add to `include/private.h`:

```c
#define DEBUG_CC1101 1
```

**ESPHome** - add to your device YAML:

```yaml
everblu_meter:
  - id: !extend water_meter   # your meter's id; in your own YAML, add the key to that meter
    debug_cc1101: true
```

Build and run firmware as usual, then capture logs to a file while at least one successful read occurs.

Capture commands:

```powershell
# MQTT standalone
pio device monitor --baud 115200 | Tee-Object -FilePath meter-capture.log

# ESPHome (requires ESPHome CLI)
esphome logs your-device.yaml | Tee-Object -FilePath meter-capture.log
```

The extractor handles both log formats automatically:

- MQTT: `[CC1101] Full hex dump of decoded frame (...)`
- ESPHome: `[I][everblu_meter:123]: [CC1101] Full hex dump of decoded frame (...)`

## 2) Convert logs into test fixtures

Run:

```powershell
python scripts/extract-meter-fixture.py --input meter-capture.log --append --name-prefix home
```

This appends fixtures to:

- test/fixtures/meter_frames/fixtures.lst

Each fixture line format:

```text
fixture_name|decoded_hex|volume|battery|counter|time_start|time_end|history_available|crc_valid
```

### Raw pre-decode captures (decoder coverage)

When the log was captured with `debug_cc1101` enabled, it also contains the raw
oversampled RX buffer printed *before* software decode:

```text
[CC1101] Raw pre-decode RX buffer (748 oversampled bytes):
```

748 bytes is the size for a full `0x40` reply. Since the receiver follows each reply's length byte, other replies give other sizes.

The extractor detects these and also writes a second file:

- test/fixtures/meter_frames/raw_frames.lst

These fixtures are replayed through the real decoder
(`radian_decode_4bitpbit()`), so the decode path itself is covered offline, not
just the parser. This is what lets the 4x-oversampled bit-recovery code be
refactored with confidence while the meter is asleep. The raw file uses the same
field layout, with the second column holding the raw oversampled bytes instead
of the decoded frame:

```text
fixture_name|raw_oversampled_hex|volume|battery|counter|time_start|time_end|history_available|crc_valid
```

## 3) Run replay tests locally

```powershell
pio test -e native -v
```

The replay tests validate each captured frame for:

- CRC result expectation
- Parsed volume
- Parsed battery/counter
- Parsed wake window
- History presence flag

`test_replay_meter_fixtures` starts from decoded bytes; `test_replay_raw_meter_fixtures`
starts from the raw oversampled buffer and runs decode + CRC + parse.

`test_mutation.cpp` then corrupts every capture thousands of times (bit errors,
bursts, sample slips, truncation, noise). Errors CRC-16 is guaranteed to catch
must all be caught and heavier damage may only pass at the CRC's chance rate.
Each new capture widens that net too.

### Scan curves (frequency behaviour)

A deep scan logs one line per step, with or without `debug_cc1101`:

```text
Scan 433.898407 MHz: reads=158 RSSI=-59 FREQEST=-1
```

Add `--scan-output` to turn those into a scan-curve CSV:

```powershell
python scripts/extract-meter-fixture.py --input scan.log --scan-output test/fixtures/scan_curves --name-prefix home_2026-12-28_deep_scan
```

The host tests build a simulated meter from every curve in that folder and run
the firmware's deep and recovery scans against it, including a meter that has
drifted up to 95 kHz since its last read and one whose calibration was lost
while it sat near the edge of the storable range (#233). A band that drifts
beyond the wide sweep (base +/- 200 kHz, the whole range an offset can be
saved in) is not found; the test checks the scan then says so and
keeps the old tuning. If the log also holds decoded frames, the extractor only
adds them with `--append`. See
[test/fixtures/scan_curves/README.md](../test/fixtures/scan_curves/README.md).

## 4) Automatic GitHub testing

Workflow:

- .github/workflows/coverage.yml

This runs on push, pull_request, and manual dispatch, using:

```bash
pio test -e native -v
pio test -e native_esphome -v
pio test -e native_cc1101 -v
```

(plus the `native_cc1101_debug`, `native_cc1101_esp32` and `native_cc1101_legacy` variants, for coverage).

A second job in the same workflow runs `pio test -e native_asan -v`: the
`native` suites under AddressSanitizer and UBSan. The extractor's own tests
(`tests/scripts/`) run in `.github/workflows/ci-scripts.yml`.

## Notes

- No meter hardware is required in CI.
- Add more captures over time to protect against parser regressions.
- Keep only non-sensitive data in committed logs/fixtures.

## Capture campaign

The fixtures come from three meters on good days, so the most useful new
captures are the ones that look different. Raw frames and scan curves are
physical-layer data: they stay valid through rewrites of the parser and
decoder, which is when they matter most.

What to capture, roughly in order of value:

1. **Deep scans** on any meter, as scan curves. Each one shows a real band, how
   often frames are lost inside it and how the meter reacts to the scan's
   order of requests.
2. **Reads at the edge of the band**: tune a few kHz inside each end of the
   band a scan found and read with `debug_cc1101` on. These give real marginal
   frames, the kind the decoder and CRC most need testing against.
   The maintainer's sweeps in `test/fixtures/scan_curves/` did both at once
   with a temporary capture-sweep build (#230, no longer kept): it read evenly
   across +/- 28.6 kHz in both directions and logged the raw frame and the
   outcome of every read.
3. **Other meters**: gas meters, Cyble Basic, older firmware, meters that read
   only intermittently.
4. **Ordinary reads at other times of day** and in other weather, from your own
   meters.

Every read wakes the meter and uses some of its battery, so keep captures to
the scans and reads you need, inside the meter's wake window.

Before committing a capture from someone else:

- Check that they posted the log publicly or agreed to its use. Credit them
  by GitHub handle in the fixture's comment.
- Remove serial numbers, addresses and anything else that identifies the meter
  or its owner from the comments you add. Scan curves hold no identity. Raw and
  decoded frames are the meter's own reply and can carry its identity, so
  commit them only with the owner's agreement.
- Note the firmware version and anything unusual about the log.
