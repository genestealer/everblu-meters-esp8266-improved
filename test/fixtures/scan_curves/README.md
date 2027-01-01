# Scan curves

Each CSV here records one frequency scan on a real meter: where the scan asked, in order, and what came back. The host tests turn every file into a simulated meter (`test/simulated_meter.h`) and run the firmware's deep and recovery scans against it (`test/test_native_meter_reader/test_simulated_meter.cpp`). Adding a file adds it to every scenario.

## Making one

Turn on `debug_cc1101` only if you also want raw frames; the scan steps are logged at the normal level. Run a deep scan (the **Deep Frequency Scan** button over MQTT, or `deep_scan_button` in ESPHome). The maintainer's two sweeps below came from a temporary capture-sweep build for #230, no longer kept, which stepped evenly across the band in both directions and logged what each read got. Save the log, then:

```powershell
python scripts/extract-meter-fixture.py --input scan.log --scan-output test/fixtures/scan_curves --name-prefix <who>_<yyyy-mm-dd>_<what>
```

Then edit the comment lines at the top of the new file: who the meter belongs to (a GitHub handle or "maintainer", never a serial or address), where the log was posted, the firmware version and anything unusual about the scan.

If the log also holds decoded frames (with `debug_cc1101` on, every ordinary read prints one), the extractor reports them but does not write them. Add `--append` to add them to `test/fixtures/meter_frames/`; without it they could overwrite the committed lists.

Before committing a log from someone else, check that it was posted publicly or that they agreed, and that the CSV holds no serial numbers. The extractor writes only the time, frequency, RSSI, FREQEST and outcome of each step, plus comment lines for you to fill in (and `# outcomes: recorded` when the log gave each read's outcome). It does not copy the log's file name.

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
| `answered` | 1 when a frame decoded, otherwise 0. Taken from the logged read counter, so a reply whose counter has just wrapped to 0 shows as 0 (1 read in 256). Logs from the capture sweep build also say what each read got, and then 2 marks a frame that arrived but failed the CRC or the parser |
| `rssi_dbm` | RSSI after the attempt. Near the noise floor (about -100 dBm here) when the meter stayed silent, 10 dB or more higher when a frame arrived. It cannot tell a decoded frame from a lost one |
| `freqest` | The CC1101 frequency offset estimate |

Optional keys, written as comment lines, describe behaviour that the rows alone cannot show:

| Key | Meaning |
| --- | --- |
| `silent_below_last_khz` | The meter does not answer a request more than this far below the last frequency it answered on |
| `silent_above_last_khz` | The same, above |
| `last_answered_before_mhz` | Where the meter last answered before the first step, so the silence keys apply from the start of the replay. Without it a meter that was asked far from its last answer at the start looks as if it missed those requests |
| `outcomes` | `recorded` when the log said what each read got (the capture sweep build), so `answered` = 2 marks every lost frame. The model then uses that record instead of guessing from RSSI |

## What the model takes from a curve

The band runs from the lowest to the highest frequency where a frame arrived. Replaying the curve in order, a silent step inside the band that the silence keys do not explain is a request the meter missed; that gives the chance of a reply. Of the replies, the decode rate is the decoded steps divided by the decoded steps plus those heard but not decoded (`answered` = 2, or for curves without recorded outcomes an RSSI nearer the answered steps than the noise floor). RSSI and FREQEST come from the nearest answered step. Misses are drawn from a seeded PRNG, and each scenario runs over several seeds.

A test replays every curve through the model: the model must transmit wherever the meter did, and unexplained in-band silences may be no more than one in ten of the in-band steps.

## Files

| File | Meter | Notes |
| --- | --- | --- |
| `rommess_2026-09-22_deep_scan.csv` | rommess (#158), water | Band of at least 36.5 kHz, FREQEST always -1, silent more than about 8 kHz below the last answer |
| `maintainer_2026-12-28_m1_sweep.csv` | maintainer M1, water | Capture sweep. Answers from below -28.6 kHz to +14.3 kHz of its tuning and never above; 9 frames lost after arriving |
| `maintainer_2026-12-28_m3_sweep.csv` | maintainer M3, water | Capture sweep. Answers across the whole +/- 28.6 kHz, but not more than about 16 kHz above where it last answered |
