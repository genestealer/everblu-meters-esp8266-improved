# Frequency calibration system: design reference

*Covers the receive filter and the CC1101's own frequency-offset compensation, the saved offset, the deep frequency scan, FREQEST (turned off, #179) and the removal of Fast Scan.*

---

## 1. The problem

The EverBlu Cyble Enhanced transmits at a nominal **433.82 MHz** carrier (RADIAN protocol, 2-FSK, ±5.157 kHz deviation, 2.4 kbps). The firmware reads the meter by transmitting a 2-second wake-up burst and then listening for an ACK and a data frame.

The CC1101 radio module takes its frequency reference from a cheap **26 MHz crystal**, which is often off-spec. A ~154 ppm error (67 kHz at 433 MHz) was seen on the development module: nearly 4× the CC1101's own ±40 ppm crystal specification. Every frequency the CC1101 tunes to is shifted by the same proportion.

> **The meter is not the problem.** The meter transmits at its design frequency. The reference crystal in the CC1101 radio *module* connected to the ESP is the source of the error.

$$\Delta f_{error} = f_{nominal} \times \frac{\text{crystal error (ppm)}}{10^6}$$

At 154 ppm and 433 MHz: $433 \times 0.000154 \approx 67 \text{ kHz}$.

---

## 2. Receive filter and automatic correction

| Register | Value while listening | Meaning |
|---|---|---|
| `MDMCFG4` | `0xF6` (finding the frame, 2.4 kbps), then `0xF8` (reading it, 9.6 kbps with 4x oversampling) | Receive filter bandwidth **58 kHz** in both stages |
| `FOCCFG` | `0x1E` | Frequency-offset compensation (FOC) limit **±BW/4**, about **±14.5 kHz** with the 58 kHz filter |

Both receive stages in `src/core/cc1101.cpp` write `MDMCFG4` before they listen. `cc1101_configureRF_0()` sets `MDMCFG4` to `0x66` (270 kHz) at start-up, but that value never applies while a reply is received.

The RADIAN signal occupies about 13 kHz (Carson's rule: 2 × (5.157 + 1.2) ≈ 12.7 kHz), so the 58 kHz filter leaves some room either side. Scan captures in [test/fixtures/scan_curves/](../test/fixtures/scan_curves/README.md) show meters decoding over bands from 36 kHz to more than 57 kHz wide. A module whose crystal error moves the meter outside that band needs a saved offset, found by a scan.

**History.** In July 2026 (`0ae5c4c`) the start-up value of `MDMCFG4` changed from `0xF6` to `0x66` (270 kHz) and `FOCCFG` from `0x1D` (±BW/8) to `0x1E` (±BW/4). The aim was ±67.7 kHz of automatic correction, so that the radio would lock onto the meter at 433.82 MHz with no scan. The receive stages already wrote their own 58 kHz values and still do, so the wider filter never took effect while receiving. Some code comments in `cc1101.cpp` still describe the 270 kHz plan.

---

## 3. Frequency calibration layers

There are two layers, applied in sequence:

```
Layer 1: saved offset (coarse, survives reboots)
  ↓  applied via cc1101_init(baseFreq + savedOffset)

Layer 2: CC1101 FOC (about ±14.5 kHz in hardware, during each receive)
  ↓  automatic, no firmware involvement
```

Adaptive FREQEST tracking used to be a third layer. It is turned off (#179): FREQEST
read at frame sync shows -1 or 0 at any tuning, so it cannot follow drift.
`ADAPTIVE_THRESHOLD` and `adaptive_threshold` have no effect. FREQEST is still published.

### Where the offset lives

The CC1101 has **no non-volatile memory**. Its FREQ registers are volatile and reprogrammed from scratch on every `cc1101_init()` call. The firmware stores the offset in the ESP's **flash** through the `StorageAbstraction` layer: emulated EEPROM on ESP8266, Preferences on ESP32 and ESPHome's preferences in the ESPHome build. It persists across power cuts, reboots and OTA updates.

### FREQEST resolution

$$\Delta f_\text{LSB} = \frac{F_{xosc}}{2^{14}} = \frac{26{,}000{,}000}{16{,}384} \approx 1{,}587 \text{ Hz} \approx 1.59 \text{ kHz/LSB}$$

FREQEST is used only to rank scan candidates. It does not guarantee sub-kilohertz accuracy.

---

## 4. Deep frequency scan (fallback)

Both targets use staged acquisition, a bounded local refinement and repeated
verification. ESPHome calibration profiles are independent per meter.

### Entry points

| Trigger | Range | Step | Duration |
|---|---|---|---|
| Deep Scan or startup | ±200 kHz around meter base | Nominal 10 kHz, then 2.5 kHz if empty | Variable; fixed cost once a response is found |
| Scan or failed-read recovery | ±20 kHz around saved tuning, then Deep Scan if empty | Nominal 1 kHz locally | Variable |

The scanner uses integer frequency words and a bounded finer acquisition fallback.
See the [current scan policy](../ESPHOME/README.md#frequency-scans-in-multi-meter-setups).

Every acquisition, refinement and verification read is a full wake-up and `0x40`
request, so each one the meter hears advances its read counter and uses some of its
battery. In the #230 capture sweeps, requests the meter did not answer left the counter
unchanged. At 433.82 MHz a Deep Scan that never hears the meter sends 211 requests and
a recovery scan 244 (33 local, then the full Deep Scan). A scan that hears the meter but
cannot confirm a frequency adds a refinement for each response it heard, with candidate
reads if that refinement decoded anything, and gives up after the third such response.
A scan that finds the meter
sends the acquisition steps up to the first response plus usually 15 to 18 more: up to
12 refinement reads, three candidate reads and, when a calibration is already saved,
three at that. If the candidate fails verification and differs from the last refinement
answer, three more reads check that last answer before resuming acquisition. Clipped
windows and fewer decoded samples reduce the refinement count.
Each false start adds another refinement and the acquisition steps to the
next response, plus three candidate reads if that refinement decoded anything.
The final log line and status message give the number sent (#249). A subsequent
confirmation reading is separate.

### Phase 1: Acquisition (coarse pass)

```
search the full range in coarse steps until a valid reading is found
if empty: repeat once with smaller steps
if still empty: restore previous tuning and finish
```

`reads_counter` is the meter's counter, not a byte count or quality score.

Each attempt actively sends a wake-up burst and interrogation. No fixed
probability of an on-frequency timing miss has been established.

### Phase 2: Refinement

```
sample four steps either side of the first response, clipped in whole steps
read each setting once
repeat up to three decoded settings: the last to answer and the two best remaining by absolute FREQEST
walk the repeated settings upwards so the last answer remains close to verification (#179)
rank successful decodes, then average absolute FREQEST
break ties towards the latest sample, nearest where the meter last answered (#179)
require at least two successes in three candidate verification reads
if that fails, verify the last refinement answer if it was not already the candidate
compare with three reads at an existing calibration before replacing it
resume the sweep if nothing here can be reproduced, at most twice per scan
```

An empty refinement or failed verification restores previous tuning. No unverified
candidate is saved, including on first boot.

The refinement does not stop at the first successful decode, and it does not try to
map where the meter stops answering. Field logs show the meter decoding over a band far
wider than the tuning resolution, and a missed reply usually means the meter was not
transmitting. A scan that walked outwards until the replies stopped therefore measured
when the meter was answering, not where. A response that refinement cannot reproduce is
treated as a false start: the sweep resumes from where it left off, at most twice per
scan so a meter that answers once cannot restart the search indefinitely.

FREQEST comes from data-frame sync, before decoding/logging delays. Tuning resolution
does not guarantee equal measurement accuracy.

### CC1101 minimum frequency step (hardware limit)

$$\Delta f_\text{min} = \frac{F_{xosc}}{2^{16}} = \frac{26{,}000{,}000}{65{,}536} \approx 396.7 \text{ Hz}$$

The correct MHz expression is `26.0 / 65536.0`, without division by 1,000.
Coarse acquisition uses 25 register steps (9.918 kHz); the fallback pass and
refinement use 6 (2.380 kHz).

### Save and reinit

```
offset = bestFreq - baseFrequency
saveFrequencyOffset(offset)     ← writes to ESP flash (EEPROM)
cc1101_init(baseFreq + offset)  ← reprograms CC1101 FREQ registers
```

The offset is not adjusted again until the next scan.

---

## 5. Fast scan removal

The old Fast Scan API was removed. Coarse acquisition now forms the first stage
of Deep Scan, with one finer fallback so a coarse miss is not terminal.


**Earlier API removals:**
- `FrequencyManager::performFastFrequencyScan()` (shared service)
- `MeterReader::performFrequencyScan(bool deep)` → simplified to `performFrequencyScan()` (always deep)
- `performFastFrequencyScan()` in `main.cpp` (MQTT standalone)
- MQTT `fast_scan` command + Home Assistant "Fast Scan" button
- ESPHome `fast_scan_button` config option, `EverbluMeterTriggerButton::is_fast_scan_` flag, `request_fast_scan()`
- `fast_scan_button` from all YAML examples, CI config, and README

**Current controls:** use `scan_button` or `deep_scan_button`; MQTT offers
`scan`, `deep_scan` and `stop_scan` topics.

---

## 6. AGC: known limitation (separate issue)

`AGCCTRL2 = 0xC7` locks the receiver near maximum gain. At close range this saturates the front-end: RSSI reads a flat −31 dBm plateau across ~40 kHz, frames are received but every CRC fails — classic overload, not a frequency problem.

Tracked as [GitHub issue #109](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/109). Independent of the bandwidth work; to be addressed separately.

---

## 7. Historical changes

| File | Change |
|---|---|
| `src/core/cc1101.cpp` | Start-up `MDMCFG4 0xF6→0x66` (270 kHz BW), `FOCCFG 0x1D→0x1E` (±BW/4 FOC). Shared by both builds. The receive stages kept 58 kHz (section 2). |
| `src/services/frequency_manager.cpp/.h` | Removed `performFastFrequencyScan()`. Added `scanRangeMHz`/`scanStepMHz` params to `performDeepFrequencyScan()`. Two-phase scan algorithm. Zoom step clamped to hardware minimum. |
| `src/services/meter_reader.cpp/.h` | `performFrequencyScan(bool)` → `performFrequencyScan()`. Auto-scan-on-failure uses narrow `(0.020f, 0.001f)` call. |
| `src/main.cpp` | Removed `performFastFrequencyScan()`, `fast_scan` MQTT handler, HA "Fast Scan" button discovery. `performDeepFrequencyScan()` parameterised. |
| `ESPHOME/components/everblu_meter/everblu_meter.cpp/.h` | Removed `request_fast_scan()`, `is_fast_scan_` flag. |
| `ESPHOME/components/everblu_meter/__init__.py` | Removed `CONF_FAST_SCAN_BUTTON`. Updated all button codegen blocks. |
| `ESPHOME/example-*.yaml` | Removed `fast_scan_button` entries. |
| `.ci/esphome/everblu_meter/common-full.yaml` | Removed `fast_scan_button` CI entry. |
| `include/private.example.h` | Updated `FREQUENCY` comment: new default-is-sufficient guidance. |
| `ESPHOME/README.md` | Removed `fast_scan_button` entry from control-buttons table. |

---

## 8. Commits (develop branch)

| Hash | Description |
|---|---|
| `f5d905b` | feat: two-phase deep frequency scan with window mapping and zoom |
| `13d0fbd` | fix: clamp zoom step to CC1101 minimum frequency resolution (~397 Hz) |
| `0ae5c4c` | feat: widen CC1101 RX bandwidth to 270 kHz + remove Fast scan |
