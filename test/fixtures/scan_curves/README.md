# Scan curves

Each CSV here records one frequency scan on a real meter: where the scan asked, in order, and what came back. The host tests turn every file into a simulated meter (`test/simulated_meter.h`) and run the firmware's deep and recovery scans against it (`test/test_native_meter_reader/test_simulated_meter.cpp`). Adding a file adds it to every scenario.

## Making one

Turn on `debug_cc1101` only if you also want raw frames; the scan steps are logged at the normal level. Run a deep scan (the **Deep Frequency Scan** button over MQTT, or `deep_scan_button` in ESPHome), save the log, then:

```powershell
python scripts/extract-meter-fixture.py --input scan.log --scan-output test/fixtures/scan_curves --name-prefix <who>_<yyyy-mm-dd>_<what>
```

Then edit the comment lines at the top of the new file: who the meter belongs to (a GitHub handle or "maintainer", never a serial or address), where the log was posted, the firmware version and anything unusual about the scan.

If the log also holds decoded frames (with `debug_cc1101` on, every ordinary read prints one), the extractor reports them but does not write them. Add `--append` to add them to `test/fixtures/meter_frames/`; without it they could overwrite the committed lists.

Before committing a log from someone else, check that it was posted publicly or that they agreed, and that the CSV holds no serial numbers. The extractor writes only the time, frequency, RSSI, FREQEST and whether each step decoded, plus comment lines for you to fill in. It does not copy the log's file name.

## Format

```text
# free-text comment lines
# silent_below_last_khz: 8
seq,time_s,frequency_mhz,answered,rssi_dbm,freqest
1,0.000,433.800018,0,-102,0
```

| Column | Meaning |
| --- | --- |
| `seq` | Order of the step in the scan |
| `time_s` | Seconds since the first step. Empty when the line has no time of day (MQTT before NTP sync) |
| `frequency_mhz` | Where the radio was tuned |
| `answered` | 1 when a frame decoded. Taken from the logged read counter, so a reply whose counter has just wrapped to 0 shows as 0 (1 read in 256) |
| `rssi_dbm` | RSSI after the attempt. Near the noise floor means the meter did not transmit; near the answered steps means it did and the frame was lost |
| `freqest` | The CC1101 frequency offset estimate |

Optional keys, written as comment lines, describe behaviour that the rows alone cannot show:

| Key | Meaning |
| --- | --- |
| `silent_below_last_khz` | The meter does not answer a request more than this far below the last frequency it answered on |
| `silent_above_last_khz` | The same, above |

## What the model takes from a curve

The band runs from the lowest to the highest frequency that answered. Inside it, the decode rate is the answered steps divided by the answered steps plus those heard but not decoded. RSSI and FREQEST come from the nearest answered step. Misses are drawn from a seeded PRNG, and each scenario runs over several seeds.

## Files

| File | Meter | Notes |
| --- | --- | --- |
| `rommess_2026-09-22_deep_scan.csv` | rommess (#158), water | Band of at least 36.5 kHz, FREQEST always -1, silent more than about 8 kHz below the last answer |
