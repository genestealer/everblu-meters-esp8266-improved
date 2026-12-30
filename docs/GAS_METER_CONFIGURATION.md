# Gas Meter Configuration Guide

This document provides comprehensive information about configuring and using this firmware with EverBlu Cyble **gas meters**.

## Table of Contents

- [Overview](#overview)
- [Configuration](#configuration)
- [Understanding the Volume Divisor](#understanding-the-volume-divisor)
- [Real-World Example](#real-world-example)
- [Troubleshooting](#troubleshooting)

---

## Overview

The EverBlu Cyble Enhanced RF module is used on both water and gas meters. This firmware supports both types seamlessly through the `METER_TYPE` configuration option.

**Key Differences:**

- **Water Meters:** Readings in liters (L)
- **Gas Meters:** Readings in cubic meters (m³)

The RADIAN protocol transmits the meter's index: a 4-byte count of pulses. Each reading also carries the module's **pulse value** (byte 46 of the frame), which says how many litres one pulse is. The firmware uses it to publish litres for a water meter and cubic metres (m³) for a gas meter.

---

## Configuration

### Step 1: Set Meter Type

In `include/private.h`, set:

```cpp
#define METER_TYPE "gas"
```

This configures Home Assistant device class, icons, and unit symbols appropriately for a gas meter.

### Step 2: Leave the Volume Divisor Unset

Leave `GAS_VOLUME_DIVISOR` out of `include/private.h` (it is commented out in `private.example.h`). The firmware then works out m³ from the pulse value of each reading.

Set it only to override the meter, for example if the published volume does not match the meter's register:

```cpp
#define GAS_VOLUME_DIVISOR 100
```

The volume in m³ is then the index divided by this number. If the divisor differs from the meter's pulse value, a warning is logged once after the first reading. In ESPHome the same override is the `gas_volume_divisor` option.

---

## Understanding the Volume Divisor

### How It Works

With no divisor set:

```
volume_m³ = index × litres_per_pulse / 1000
```

With `GAS_VOLUME_DIVISOR` set:

```
volume_m³ = index / GAS_VOLUME_DIVISOR
```

If a reading carries no pulse value, or one the protocol does not define, the firmware falls back to a divisor of 100, as earlier versions did.

### Pulse Value and Divisor

**Pulse weight** is the amount of gas measured per one unit increment in the meter's counter. The pulse value codes are defined in [protocol/RADIAN_READ_PROTOCOL.md](protocol/RADIAN_READ_PROTOCOL.md#64-field-dictionary) (section 6.4):

| Pulse value code | Pulse weight | Divisor it implies | Example |
|---|---|---|---|
| 0 or 11 | 0.0001 L | 10000000 | counter=81415 → 0.008 m³ |
| 1 or 12 | 0.001 L | 1000000 | counter=81415 → 0.081 m³ |
| 2 or 13 | 0.01 L | 100000 | counter=81415 → 0.814 m³ |
| 3 or 14 | 0.1 L | 10000 | counter=81415 → 8.142 m³ |
| 4 or 15 | 1 L (0.001 m³) | 1000 | counter=81415 → 81.415 m³ |
| 5 or 16 | 10 L (0.01 m³) | 100 | counter=81415 → 814.15 m³ |
| 6 or 17 | 100 L (0.1 m³) | 10 | counter=81415 → 8141.5 m³ |
| 7 or 18 | 1000 L (1 m³) | 1 | counter=81415 → 81415 m³ |

The pulse value is shown in the log as `Pulse value (code)` with each reading. The history JSON stays in the meter's own units (pulses): divide it by the divisor in the table.

---

## Real-World Example

This discovery of the correct divisor was determined through empirical testing with an actual EverBlu Cyble gas meter. The same frame carries pulse value 5 (10 L per pulse), so with no divisor set the firmware now arrives at the same divisor of 100 on its own.

### Observed Data

| Metric | Value |
|--------|-------|
| Physical meter register | 825,292 m³ |
| RADIAN raw counter | 0x00013E07 = 81,415 units |
| Date of observation | January 6, 2026 |

### Testing Different Divisors

**Using divisor 1000 (incorrect):**

- Calculation: 81,415 / 1000 = 81.415 m³
- Comparison to register: Off by ~744 m³ (implausible)
- Conclusion: Wrong configuration

**Using divisor 100 (correct):**

- Calculation: 81,415 / 100 = 814.15 m³
- Comparison to register: Off by ~11 m³ (reasonable)
- Conclusion: Correct configuration

### Discovery Notes

Through empirical testing with actual EverBlu Cyble gas meters, we discovered that many gas modules are configured with a pulse weight of **0.01 m³ per unit**, not the 0.001 m³ that might be expected from a naive "liters to m³" conversion.

In the observed case presented above:

- Physical meter register: 825,292 m³
- RADIAN data (raw): 0x00013E07 = 81,415 units
- Using divisor 1000: 81.415 m³ (incorrect, off by ~744 m³)
- Using divisor 100: 814.15 m³ (reasonable, ~11 m³ gap from register)

The 0.01 m³/unit configuration proved more plausible through trial and error comparison with the actual mechanical meter register.

### Why the 11 m³ Gap?

The ~11 m³ gap between the RADIAN reading (814.15 m³) and the physical register (825.292 m³) is consistent with the assumption that **the EverBlu module was installed after the meter had already accumulated significant consumption**.

**Example timeline:**

- Day 1: Meter installed on customer premises (initial reading: 0 m³)
- Day N: Meter accumulates 825,292 m³ of consumption
- Day N+X: EverBlu module retrofitted (starts recording from 814.15 m³ baseline)

Without access to the meter's installation records or multiple data points, we cannot definitively confirm the exact pulse weight; however, this scenario is consistent with the observed data.

This means the firmware is reading absolute consumption correctly; the difference represents consumption that occurred before the EverBlu was installed.

---

## Troubleshooting

### Symptom: Readings are exactly 10x too high or too low

**Cause:** A `GAS_VOLUME_DIVISOR` that does not match the meter, or a module whose pulse value does not match its meter

**Solution:**

1. Check the log for the `Pulse value (code)` line and for a warning that the divisor differs from the meter's pulse value
2. If you set `GAS_VOLUME_DIVISOR`, try removing it so the pulse value is used
3. If the pulse value itself is wrong for your meter, set `GAS_VOLUME_DIVISOR`:
   - If readings are 10x too high: increase the divisor
   - If readings are 10x too low: decrease the divisor
4. Rebuild and upload the firmware
5. Verify against the physical meter display

### Symptom: Readings seem approximately correct but don't match the meter register exactly

**Possible causes:**

1. **EverBlu module was installed after initial consumption**
   - Compare the RADIAN value trend to meter register changes
   - Difference should remain constant if module is working correctly

2. **Unit mismatch in verification**
   - Ensure you're comparing m³ to m³ (not L to m³)
   - Check meter label for unit symbols

3. **Historical data available for offset calibration**
   - The firmware publishes monthly historical readings
   - Use these to establish a baseline and verify consistency over time

### Symptom: Cannot determine correct divisor from meter label

**Procedure:**

1. **Record initial RADIAN reading** (e.g., counter = 81,415 units)
2. **Document physical meter display** (e.g., 825,292 m³)
3. **Wait 7-30 days for measurable consumption**
4. **Record both values again** and calculate the delta
5. **Compare:**
   - RADIAN delta (units) to meter register delta (m³)
   - Ratio should match pulse weight:
     - If meter advanced 100 m³ and RADIAN advanced 10,000 units → divisor = 100
     - If meter advanced 100 m³ and RADIAN advanced 100,000 units → divisor = 1000

---

## Advanced: Adapting for Non-Standard Configurations

The pulse value already covers every pulse weight the protocol defines, from 0.0001 L to 1000 L. Only if the pulse value is wrong for your meter (the volume does not follow the register), calculate a divisor to override it:

```
GAS_VOLUME_DIVISOR = (RADIAN_counter_units / actual_volume_m³)
```

**Example:** a meter that is really at 0.1 m³ per unit:

- RADIAN counter: 81,415 units
- Actual volume: 8,141.5 m³
- Divisor: 81,415 / 8,141.5 ≈ 10

Then set: `#define GAS_VOLUME_DIVISOR 10`

---

## Summary

| Task | Action |
|------|--------|
| Initial setup | Set `METER_TYPE "gas"` and leave `GAS_VOLUME_DIVISOR` unset |
| Verify readings | Compare first RADIAN reading to meter register |
| If readings are wrong | Check the pulse value in the log and the meter label, set the divisor only as an override |
| Monitor over time | Verify monthly consumption trends match physical meter |
