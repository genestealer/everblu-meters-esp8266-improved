# ESPHome Integration Guide

This guide explains how to use the EverBlu Cyble Enhanced meter reader with ESPHome and Home Assistant.

> **📖 Quick Navigation**:
>
>
> - [Main Documentation](../README.md) - Overview and links to all docs
> - [Configuration Reference](../README.md#configuration-reference) - Quick lookup for common tasks
> - [Home Assistant Integration](ESPHOME_HOME_ASSISTANT_INTEGRATION.md) - Accessing meter data in Home Assistant
> - [Developer Guide](DEVELOPER_GUIDE.md) - Technical architecture details

## Table of Contents

- [Overview](#overview)
- [Requirements](#requirements)
- [Installation](#installation)
- [Configuration](#configuration)
- [Sensors](#sensors)
- [Examples](#examples)
- [Troubleshooting](#troubleshooting)

## Overview

The ESPHome integration reads EverBlu Cyble Enhanced water and gas meters directly within ESPHome:

- **Native ESPHome Component**: Works within ESPHome's sensor framework
- **Automatic Discovery**: Sensors appear in Home Assistant without extra configuration
- **Scheduled Readings**: Configure when and how often to read the meter
- **Signal and Battery Monitoring**: Tracks signal quality, battery life, and reading statistics
- **Multiple Meter Types**: Works with both water and gas meters

## Requirements

### Hardware

- **ESP8266** or **ESP32** board (ESP8266 D1 Mini recommended)
- **CC1101 RF transceiver** module (433 MHz version)
- **EverBlu Cyble Enhanced** meter with RF module installed

### Wiring

Connect the CC1101 to your ESP board:

| CC1101 Pin | ESP8266 (D1 Mini) | ESP32  |
| ---------- | ----------------- | ------ |
| GND        | GND               | GND    |
| VCC        | 3.3V              | 3.3V   |
| SCK        | D5 (GPIO14)       | GPIO18 |
| MISO       | D6 (GPIO12)       | GPIO19 |
| MOSI       | D7 (GPIO13)       | GPIO23 |
| CSN        | D8 (GPIO15)       | GPIO25 |
| GDO0       | D1 (GPIO5)        | GPIO4  |
| GDO2       | D2 (GPIO4)        | GPIO27 |

⚠️ **Important**: The CC1101 requires 3.3V power. Do not connect to 5V!

> [!NOTE]
> **Integrated boards with a shared SPI bus (e.g. LilyGO T-Embed CC1101 Plus).**
> On boards where the CC1101 shares the SPI bus with a display and/or SD card,
> every other device's chip-select (CS) line must be driven **high (inactive)** so
> it does not contend for MISO. A floating display/SD CS pin makes MISO read a
> stuck value (commonly `0x0F`), which looks like "the radio received data that
> decodes to nothing". Also confirm `gdo0_pin` maps to the pin actually routed to
> the CC1101 GDO0 on your board (on some T-Embed variants GDO0 is on GPIO3, not the
> IR-receiver pin). The firmware runs an SPI link self-test at boot and logs
> `CC1101 SPI self-test FAILED ... MISO is stuck` when it detects this, so check the
> boot log first if reads return no/garbage data on an integrated board.

### Software

- ESPHome 2026.1.0 or later
- Home Assistant (optional, but recommended)

## Installation

### Step 1: Use External Components (Recommended)

The component is ready to use directly from the `ESPHOME-release` folder. Use ESPHome's `external_components` feature in your YAML configuration:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/genestealer/everblu-meters-esp8266-improved
      ref: main
      path: ESPHOME-release
    components: [ everblu_meter ]
    refresh: 1d
```

Alternatively, for local development:

```yaml
external_components:
  - source:
      type: local
      path: /path/to/everblu-meters-esp8266-improved/ESPHOME-release
    components: [ everblu_meter ]
```

### Step 2 Alternative: Local Path

If you prefer to use a local copy:

```bash
# Clone repository
git clone https://github.com/genestealer/everblu-meters-esp8266-improved
cd everblu-meters-esp8266-improved
```

Then use the local path in your YAML:

```yaml
external_components:
  - source:
      type: local
      path: /path/to/everblu-meters-esp8266-improved/ESPHOME-release
    components: [ everblu_meter ]
```

### Step 3: Create Your Configuration

Copy one of the example configurations:

```bash
cp ESPHOME/example-water-meter.yaml my-water-meter.yaml
```

Edit the configuration file to match your setup (see Configuration section).

### Step 4: Compile and Upload

```bash
esphome run my-water-meter.yaml
```

## Configuration

### Basic Configuration

The minimal configuration requires:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/genestealer/everblu-meters-esp8266-improved
      ref: main
      path: ESPHOME-release
    components: [ everblu_meter ]
    refresh: 1d

time:
  - platform: homeassistant
    id: ha_time

everblu_meter:
  meter_code: "21-1234567-180" # Code under barcode with dashes; suffix optional
  gdo0_pin: 4                 # GPIO connected to CC1101 GDO0 (D2 on D1 mini)
  meter_type: water           # 'water' or 'gas'
  time_id: ha_time

  volume:
    name: "Water Volume"
```

### Required Parameters

| Parameter    | Type   | Description                                                                                | Example                          |
| ------------ | ------ | ------------------------------------------------------------------------------------------ | -------------------------------- |
| `meter_code` | string | Code under barcode with dashes; 3-digit suffix optional (`YY-SSSSSSS` or `YY-SSSSSSS-NNN`) | `21-1234567-180` or `21-1234567` |
| `meter_type` | string | Type of meter: `water` or `gas`                                                            | `water`                          |

### Optional Parameters

#### Radio Configuration

| Parameter              | Type     | Default  | Description                                                                                                                                            |
| ---------------------- | -------- | -------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `frequency`            | float    | `433.82` | RF frequency in MHz (433.0-434.8)                                                                                                                      |
| `auto_scan`            | bool     | `false`  | Automatically scan for optimal frequency                                                                                                               |
| `auto_scan_on_failure` | bool     | `true`   | Automatically run a frequency scan (once) when reads keep failing and the component enters cooldown, to recover from carrier-frequency (crystal) drift |
| `wakeup_duration`      | duration | `2s`     | Wake-up burst sent before each request: `2s`, `2.5s` or `3s`. Set per meter. Try a longer burst only for a meter that never answers                    |
| `tx_stop_bits`         | int      | `3`      | Stop bits between the bytes of the request: `3` or `2`. Set per meter. Try `2` only for a meter that never answers                                     |

#### Schedule Configuration

| Parameter                    | Type   | Default         | Description                                                                                                               |
| ---------------------------- | ------ | --------------- | ------------------------------------------------------------------------------------------------------------------------- |
| `reading_schedule`           | string | `Monday-Friday` | When to read: `Monday-Friday`, `Monday-Saturday`, `Monday-Sunday`, or a single day (`Monday`..`Sunday`)                   |
| `read_hour`                  | int    | `10`            | Hour to perform reading (0-23, in UTC)                                                                                    |
| `read_minute`                | int    | `0`             | Minute to perform reading (0-59)                                                                                          |
| `timezone_offset`            | int    | `0`             | **Minutes** offset from UTC (-720 to +720). Example: `660` for UTC+11, `-300` for UTC-5                                   |
| `disable_scheduled_readings` | bool   | `false`         | Set `true` to suppress automatic scheduled reads entirely. Manual/on-demand reads (the read button / service) still work. |

**Important: Timezone Configuration**

⚠️ **Known Limitation**: The `timezone_offset` parameter is currently **required** for scheduling in your local timezone. The ESPHome time component's `timezone` setting (e.g., `timezone: Australia/Melbourne`) is **not automatically used** by the everblu_meter component.

This is a design limitation inherited from the MQTT/standalone version:

- **MQTT/Standalone mode**: Uses NTP which only provides UTC time, so manual offset is necessary
- **ESPHome mode**: Could use ESPHome's timezone-aware time (which handles DST automatically), but currently doesn't

**Current Workaround:**

- You must manually specify `timezone_offset` in **minutes** (not hours)
- The offset is added to UTC to get your local time
- Positive values for east of UTC, negative for west

- This is a **static offset** and does not adjust automatically for Daylight Saving Time

Common timezone examples:

```yaml
# Examples (timezone_offset in minutes):
timezone_offset: 660   # Melbourne/Sydney AEDT (UTC+11) - Summer
timezone_offset: 600   # Melbourne/Sydney AEST (UTC+10) - Winter
timezone_offset: 60    # Central Europe CET (UTC+1) - Winter
timezone_offset: 120   # Central Europe CEST (UTC+2) - Summer
timezone_offset: -300  # US Eastern EST (UTC-5) - Winter
timezone_offset: -240  # US Eastern EDT (UTC-4) - Summer
timezone_offset: -480  # US Pacific PST (UTC-8) - Winter
timezone_offset: -420  # US Pacific PDT (UTC-7) - Summer
```

**Note on DST**: If your region observes Daylight Saving Time, you'll need to manually update `timezone_offset` when DST changes. Alternatively, you can choose a single offset (e.g., standard time year-round), but the meter will be read at different local clock times depending on DST.

**Future Enhancement**: A future version could use ESPHome's `timezone` setting directly, removing the need for a manual offset and handling DST automatically.

#### Time Alignment

| Parameter             | Type | Default | Description                                                                         |
| --------------------- | ---- | ------- | ----------------------------------------------------------------------------------- |
| `auto_align_time`     | bool | `true`  | Move the read time into the meter's wake window, corrected for the meter's clock    |
| `auto_align_midpoint` | bool | `true`  | Aim for the middle of the wake window instead of its start                          |

#### Retry Configuration

| Parameter        | Type     | Default | Description                     |
| ---------------- | -------- | ------- | ------------------------------- |
| `max_retries`    | int      | `5`     | Maximum number of read attempts |
| `retry_cooldown` | duration | `1h`    | Cooldown between retry sessions |

#### Gas Meter Specific

| Parameter            | Type | Default | Description                                 |
| -------------------- | ---- | ------- | ------------------------------------------- |
| `gas_volume_divisor` | int  | unset   | Gas override; unset uses the pulse value    |

### Finding Your Meter Information

#### Meter Code

Look for the full code printed under the barcode on your meter label.

Example label format: `YY-SSSSSSS-NNN`

- Configure `meter_code` exactly as printed, with dashes - the 3-digit suffix is **optional**
- Accepted: `YY-SSSSSSS` (no suffix) or `YY-SSSSSSS-NNN` (with suffix)
- First 2 digits (`YY`) are parsed as year
- Middle digits (`SSSSSSS`) are parsed as serial
- Last 3 digits (`NNN`), if present, are a check value over the year and serial. They are not sent to the meter. When they do not match, validation and the boot log show a warning so a mistyped code can be spotted; the meter is still read

#### Frequency

The default frequency (433.82 MHz) works for most European meters. If you experience reading issues:

1. Set `auto_scan: true` (it is `false` by default, so the startup scan is opt-in)
2. Check logs for detected frequency
3. Set `frequency` to the detected value
4. Set `auto_scan: false` again for faster readings

**Overriding the base frequency.** The `frequency:` key sets the base (centre)
frequency the radio tunes to and is the ESPHome equivalent of the `-D FREQUENCY`
build flag used by the standalone/`.ino` build. That build flag has **no effect**
in ESPHome, so set `frequency:` in the `everblu_meter:` block instead:

```yaml
everblu_meter:
  # ...
  frequency: 433.90   # MHz, base/centre frequency
```

If your meter consistently transmits well off 433.82 MHz (for example some
AnyQuest Cyble variants), you must **recentre** with `frequency:` before scanning.
The scan window is clamped to ±200 kHz around the base frequency (the largest offset
that can be saved), so a carrier outside that range is never swept and `auto_scan`
will not find it however long it runs. Move the base frequency towards the meter
first, then scan: the remaining offset is then both discoverable and small enough to
persist.

## Sensors

The component exposes sensors for monitoring your meter:

### Numeric Sensors

| Sensor               | Unit    | Description                                                     | State Class        |
| -------------------- | ------- | --------------------------------------------------------------- | ------------------ |
| `volume`             | L or m³ | Current volume reading                                          | `total_increasing` |
| `counter`            | -       | Meter's read counter (wraps from 255 to 0)                      | `total_increasing` |
| `battery`            | months  | Estimated battery life remaining                                | `measurement`      |
| `rssi`               | dBm     | Radio signal strength                                           | `measurement`      |
| `rssi_percentage`    | %       | Signal strength as percentage (0-100)                           | `measurement`      |
| `lqi`                | -       | Link quality indicator (0-127, lower is better)                 | `measurement`      |
| `lqi_percentage`     | %       | Link quality as percentage (0-100)                              | `measurement`      |
| `total_attempts`     | -       | Total read attempts                                             | `total_increasing` |
| `successful_reads`   | -       | Number of successful reads                                      | `total_increasing` |
| `failed_reads`       | -       | Number of failed reads                                          | `total_increasing` |
| `meter_clock_offset` | min     | Minutes the meter's clock is ahead (+) or behind (-) local time | `measurement`      |

### Text Sensors

| Sensor                                 | Description                                | Values                                                                                                                                                         |
| -------------------------------------- | ------------------------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `status`                               | Current meter status                       | `Ready`, `Reading successful`, `Retry scheduled`, `Failed after max retries`, `Reading stopped`, `Confirming new calibration`, scan progress messages, `Error` |
| `error`                                | Last error message                         | Error description, or `None` after a successful read                                                                                                           |
| `radio_state`                          | Current radio state                        | `Idle`, `Reading`, `Frequency Scanning`, `Error`, `unavailable`                                                                                                |
| `timestamp`                            | Last successful reading timestamp          | ISO 8601 format                                                                                                                                                |
| `time_start` / `time_end`              | Wake/sleep hour on the meter's own clock   | `HH:MM`                                                                                                                                                        |
| `wake_time_local` / `sleep_time_local` | Wake/sleep time corrected to local time    | `HH:MM`                                                                                                                                                        |
| `next_wake_time` / `next_sleep_time`   | Next time the meter starts/stops answering | ISO 8601 format                                                                                                                                                |

If the send guard ever refuses a request (a firmware bug, please report it), `status` and `error` both show `Request blocked by send guard: firmware bug, report it` and the read is not retried.

### Binary Sensors

| Sensor           | Description                      | Device Class |
| ---------------- | -------------------------------- | ------------ |
| `active_reading` | Whether a reading is in progress | `running`    |

### Alarms, Leak, Backflow and Meter Details

These come from the reply the meter already sends on every read. All are optional: a sensor you leave out is not created. If you use none of them, the firmware is built without them. They update after each successful read.

The evidence for each field is from [RADIAN_READ_PROTOCOL.md](../../docs/protocol/RADIAN_READ_PROTOCOL.md) (sections 6.1, 6.4 and 10). "Verified" means two independent sources agree, or one plus our own captures. "App-only" means only the study of Itron's apps supports it; no capture confirms the meaning.

| Key                     | Type      | What it shows                                                                                                                                   | Evidence                          |
| ----------------------- | --------- | ----------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------- |
| `pulse_value`           | sensor, L | Litres per pulse (0.0001 to 1000). Not published when the meter sends a code the protocol does not define                                       | verified (codes 4 and 5)          |
| `leak_threshold`        | sensor    | The meter's leak threshold, in L/h (water) or m³/h (gas). 0 means leak detection is off. How the meter uses it to count a leak day is not known | layout verified; meaning app-only |
| `leak_days`             | sensor, d | Days with a leak so far this month. Only sent by meters that include monthly history                                                            | verified                          |
| `backflow_volume`       | sensor    | The meter's backflow index, in the volume's units. Only sent by meters that include monthly history                                             | app-only                          |
| `battery_past_life`     | binary    | On when the battery byte is `0xFF`, which Itron's configuration tool shows as past its expected life. `battery` then shows 0 months             | app-only                          |
| `leak`                  | binary    | The meter's daily leak flag                                                                                                                     | app-only                          |
| `backflow`              | binary    | The meter's daily backflow flag                                                                                                                 | app-only                          |
| `battery_alarm`         | binary    | The meter's battery alarm. What sets it is not known                                                                                            | app-only                          |
| `magnetic_tamper_alarm` | binary    | The meter's magnetic tamper alarm                                                                                                               | app-only                          |
| `removal_alarm`         | binary    | The meter's current removal alarm                                                                                                               | app-only                          |
| `stored_removal_alarm`  | binary    | The meter's stored removal alarm                                                                                                                | app-only                          |
| `detection_alarm`       | binary    | The meter's "detection" alarm. Its exact cause is not described                                                                                 | app-only                          |
| `memory_alarm`          | binary    | The meter's memory alarm                                                                                                                        | app-only                          |
| `radio_wakeup_alarm`    | binary    | The meter's radio wake-up alarm. Its exact cause is not described                                                                               | app-only                          |

`leak`, `backflow`, `leak_days` and `backflow_volume` show on the device page; the rest are diagnostic entities. The binary sensors use the `problem` device class (Home Assistant shows Problem or OK), except the tamper and removal alarms (`tamper`) and `battery_past_life` (`battery`, shown as Low or Normal). Every one of them is off on the three water meters we have captured.

The other flags in the same field (module state, an option flag, fixed-network support and mode, daylight saving and two medium flags) are not published: they describe how the module is set up or their meanings are not known. They are written to the log after each read as `Diagnostic word`. The "neither cold nor hot water" flag does not mean a gas meter.

`pulse_value` has 4 decimals so the smallest pulse value shows; set `accuracy_decimals: 0` if your meter is at 1 L per pulse or more.

The meter ID itself (for example `99XX123456`) is on the existing `meter_model_sensor` (named "Meter Type" in the examples). It has been read the right way round since v3.8.0; before that it showed the ID backwards (`654321XX99`), so its value changes once on upgrade. An ID holding a byte above `0x7E` or a control character other than NUL padding is not published. Keep the sensor's `name:` as it is: ESPHome builds the Home Assistant entity's ID from the name, so renaming it creates a new entity.

```yaml
everblu_meter:
  pulse_value:
    name: "Pulse Value"
  leak:
    name: "Leak"
  backflow:
    name: "Backflow"
  leak_days:
    name: "Leak Days This Month"
  battery_alarm:
    name: "Battery Alarm"
  battery_past_life:
    name: "Battery Past Expected Life"
  magnetic_tamper_alarm:
    name: "Magnetic Tamper"
```

### Sensor Configuration

Each sensor supports standard ESPHome sensor options:

```yaml
everblu_meter:
  volume:
    name: "Water Volume"
    unit_of_measurement: "L"
    device_class: water
    state_class: total_increasing
    accuracy_decimals: 1
    icon: "mdi:water"
    filters:
      - throttle: 10s
      - delta: 0.1
```

## Examples

### Example 1: Basic Water Meter

Simple configuration with essential sensors:

```yaml
everblu_meter:
  meter_code: "21-1234567-180"
  gdo0_pin: 4
  meter_type: water
  time_id: ha_time

  volume:
    name: "Water Volume"
    device_class: water
    state_class: total_increasing

  status:
    name: "Meter Status"
```

See [example-water-meter.yaml](../example-water-meter.yaml) for complete configuration.

### Example 2: Minimal Gas Meter

Minimal configuration for gas meter:

```yaml
everblu_meter:
  meter_code: "22-8765432-228"
  meter_type: gas
  # gas_volume_divisor: 100  # Optional: overrides the meter's pulse value
  time_id: ha_time

  volume:
    name: "Gas Volume"
    unit_of_measurement: "m³"
    device_class: gas
    state_class: total_increasing
```

See [example-gas-meter-minimal.yaml](../example-gas-meter-minimal.yaml) for complete configuration.

### Example 3: Advanced Monitoring

Full monitoring with all sensors and custom scheduling:

```yaml
everblu_meter:
  meter_code: "23-1234567-098"
  gdo0_pin: 4
  meter_type: water

  # Weekend readings only
  reading_schedule: Saturday
  read_hour: 6
  read_minute: 30

  # Fast retry strategy
  max_retries: 15
  retry_cooldown: 30min

  # All sensors enabled
  volume:
    name: "Water Volume"
  battery:
    name: "Meter Battery"
  rssi_percentage:
    name: "Signal Quality"
  successful_reads:
    name: "Successful Reads"
  status:
    name: "Status"
  # ... (more sensors)
```

See [example-advanced.yaml](../example-advanced.yaml) for complete configuration.

## Troubleshooting

### No Readings Received

**Symptoms**: Meter status stays "Idle" or shows errors

**Solutions**:

1. **Check wiring**: Verify all CC1101 connections
2. **Check frequency**: Set `auto_scan: true` (opt-in, off by default) and monitor logs
3. **Check distance**: Move ESP closer to meter (max ~10m)
4. **Check schedule**: Ensure current day/time matches configuration
5. **Check time sync**: Verify time component is synchronized

### Poor Signal Quality

**Symptoms**: Low RSSI/LQI values, frequent failed reads

**Solutions**:

1. **Reduce distance**: Move ESP closer to meter
2. **Improve antenna**: Use external antenna on CC1101
3. **Reduce interference**: Move away from other RF devices
4. **Adjust frequency**: Try nearby frequencies (±0.05 MHz)

### Inconsistent Readings

**Symptoms**: Volume jumps or doesn't update

**Solutions**:

1. **Check meter info**: Verify year and serial number are correct
2. **Check gas divisor**: Gas meters may use 100 or 1000
3. **Increase retries**: Set `max_retries: 15` or higher
4. **Check logs**: Look for error messages

### High Failed Read Rate

**Symptoms**: `failed_reads` increases faster than `successful_reads`

**Solutions**:

1. **Optimize schedule**: Read during quiet times (low water/gas usage)
2. **Increase cooldown**: Set `retry_cooldown: 2h` or longer
3. **Adjust timing**: Try different `read_hour` values
4. **Check battery**: Low meter battery affects RF transmission

### Time Not Synchronized

**Symptoms**: "Time not synchronized" errors in logs

**Solutions**:

1. **Check time component**: Ensure `time:` platform is configured
2. **Wait for sync**: Allow 1-2 minutes after boot
3. **Check network**: Verify WiFi connection to Home Assistant
4. **Manual timezone**: Set `timezone_offset` if time component unavailable

### Wrong Read Time / Timezone Issues

**Symptoms**: Logs show "Timezone Offset: 0" but you're not in UTC timezone, or readings happen at wrong time

**Problem**: The `timezone` setting in the ESPHome `time:` component (e.g., `timezone: Australia/Melbourne`) is **not automatically used** by the `everblu_meter` component. This is a known design limitation.

**Why**: The architecture was designed for both MQTT (which needs manual offset) and ESPHome modes using the same core logic. ESPHome's timezone-aware time API isn't used yet, even though it could handle DST automatically.

**Solution**: You must explicitly set `timezone_offset` in the `everblu_meter` configuration:

```yaml
everblu_meter:
  # ... other settings ...
  read_hour: 10          # Hour in UTC (0-23)

  read_minute: 0
  timezone_offset: 660   # Melbourne AEDT (UTC+11) - value in MINUTES, not hours!
```

**Common timezone values (in minutes)**:

- Melbourne/Sydney AEDT (UTC+11): `660` (Summer)
- Melbourne/Sydney AEST (UTC+10): `600` (Winter)
- Tokyo (UTC+9): `540`
- Central Europe CET (UTC+1): `60` (Winter)
- Central Europe CEST (UTC+2): `120` (Summer)
- UK GMT (UTC+0): `0` (Winter)
- UK BST (UTC+1): `60` (Summer)
- US Eastern EST (UTC-5): `-300` (Winter)
- US Eastern EDT (UTC-4): `-240` (Summer)
- US Pacific PST (UTC-8): `-480` (Winter)
- US Pacific PDT (UTC-7): `-420` (Summer)

**DST Handling**: Since this is a static offset, you'll need to manually update `timezone_offset` when daylight saving time changes. Or, use standard time year-round (e.g., always use `600` for Sydney) and accept that readings happen at different clock times in summer vs winter.

### Component Not Found

**Symptoms**: "Component everblu_meter not found" error

**Solutions**:

1. **Check path**: Verify `external_components` path is correct
2. **Check files**: Ensure all component files exist
3. **Rebuild**: Try `esphome clean my-config.yaml` then rebuild
4. **Update ESPHome**: Upgrade to latest version

## Advanced Topics

### Custom Reading Logic

You can add automations based on sensor values:

```yaml
everblu_meter:
  status:
    name: "Meter Status"
    on_value:
      then:
        - if:
            condition:
              text_sensor.state:
                id: status
                state: "Error"
            then:
              # Send notification
              - homeassistant.service:
                  service: notify.mobile_app
                  data:
                    message: "Meter reading failed"
```

### Consumption Calculation

Calculate daily consumption using template sensors:

```yaml
sensor:
  - platform: template
    name: "Daily Consumption"
    unit_of_measurement: "L"
    lambda: |-
      static float last = 0;
      float current = id(my_meter).volume_sensor->state;
      float consumption = current - last;
      last = current;
      return consumption;
```

### Multiple Meters

Define multiple meters as a YAML list under `everblu_meter`:

```yaml
everblu_meter:
  - id: water_meter
    meter_code: "21-1234567-180"
    cs_pin:
      number: GPIO15
      allow_other_uses: true
    gdo0_pin:
      number: GPIO4
      allow_other_uses: true
    meter_type: water
    volume:
      name: "Water Volume"

  - id: gas_meter
    meter_code: "22-8765432-228"
    cs_pin:
      number: GPIO15
      allow_other_uses: true
    gdo0_pin:
      number: GPIO4
      allow_other_uses: true
    meter_type: gas
    volume:
      name: "Gas Volume"
```

**Note**: Reading multiple meters requires careful scheduling to avoid conflicts.

Use unique `id` and entity `name` values per meter block. If both meters share one CC1101 module,
they should use the same SPI, CS, and GDO0 wiring settings.

**Shared pin note**: When multiple `everblu_meter` instances share the same CC1101 radio,
ESPHome requires shared pins to be declared with `allow_other_uses: true`. Apply this to both
`cs_pin` and `gdo0_pin` in every meter block that uses the shared radio.

## Developer Notes

### Architecture Overview

The ESPHome component uses **dependency injection** so the core meter reading logic stays platform-agnostic, shared between standalone MQTT and ESPHome modes (~95% code sharing).

#### Modular Components

The codebase is organized into three layers:

1. **Core Services** (`src/services/`)
   - `MeterReader`: Platform-agnostic meter reading orchestrator
   - `FrequencyManager`: Frequency calibration and optimization
   - `ScheduleManager`: Daily reading schedule logic
   - `StorageAbstraction`: Platform-independent persistent storage

2. **Adapter Interfaces** (`src/adapters/`)
   - `IConfigProvider`: Abstract configuration interface
   - `ITimeProvider`: Abstract time synchronization interface
   - `IDataPublisher`: Abstract data publishing interface

3. **ESPHome Adapters** (`src/adapters/implementations/`)
   - `ESPHomeConfigProvider`: Reads configuration from YAML
   - `ESPHomeTimeProvider`: Uses ESPHome's RealTimeClock
   - `ESPHomeDataPublisher`: Publishes directly to ESPHome sensors

#### Dependency Injection Pattern

The component wires up adapters in the `setup()` method:

```cpp
void EverbluMeterComponent::setup() {
    // Create adapters specific to ESPHome
    auto config = new ESPHomeConfigProvider();
    auto time = new ESPHomeTimeProvider(this->time_);
    auto publisher = new ESPHomeDataPublisher();

    // Configure adapters from YAML settings
    config->setMeterYear(this->meter_year_);
    config->setMeterSerial(this->meter_serial_);
    // ... more configuration ...

    // Link sensors to publisher
    publisher->set_volume_sensor(this->volume_sensor_);
    publisher->set_battery_sensor(this->battery_sensor_);
    // ... more sensors ...

    // Create meter reader with injected dependencies
    this->meter_reader_ = new MeterReader(config, time, publisher);
    this->meter_reader_->begin();
}
```

This pattern allows the same `MeterReader` code to work in both standalone MQTT and ESPHome environments without modification.

#### Component File Structure

```text
ESPHOME/components/everblu_meter/
├── __init__.py              # Python config schema
├── everblu_meter.h          # Component header
├── everblu_meter.cpp        # Component implementation
├── core/                    # Core functionality (from src/)
│   ├── cc1101.h/.cpp       # CC1101 radio driver
│   ├── utils.h/.cpp        # Utility functions
│   └── wifi_serial.h/.cpp  # WiFi serial (unused in ESPHome)
├── services/                # Business logic (from src/)
│   ├── meter_reader.h/.cpp
│   ├── frequency_manager.h/.cpp
│   ├── schedule_manager.h/.cpp
│   ├── meter_history.h/.cpp
│   └── storage_abstraction.h/.cpp
└── adapters/                # Adapter pattern (from src/)
    ├── config_provider.h
    ├── time_provider.h
    ├── data_publisher.h
    └── implementations/
        ├── esphome_config_provider.h
        ├── esphome_time_provider.h/.cpp
        └── esphome_data_publisher.h/.cpp
```

### Extending the Component

To add new features:

1. **Add Configuration**: Update `CONFIG_SCHEMA` in `__init__.py`
2. **Add Setter**: Add corresponding setter in `everblu_meter.h`
3. **Pass to Adapter**: Call setter in `to_code()` function
4. **Use in Core**: Access via adapter interface in `MeterReader`

Example - adding a new parameter:

```python
# In __init__.py
CONFIG_SCHEMA = cv.Schema({
    # ... existing config ...
    cv.Optional("my_new_setting", default=42): cv.int_range(min=0, max=100),
})

# In to_code()
async def to_code(config):
    # ... existing code ...
    cg.add(var.setMyNewSetting(config["my_new_setting"]))
```

```cpp
// In everblu_meter.h
void setMyNewSetting(int value) { my_new_setting_ = value; }

// In everblu_meter.cpp setup()
config_provider->setMyNewSetting(this->my_new_setting_);
```

## Support

For issues and questions:

- **GitHub Issues**: [Report bugs](https://github.com/yourusername/everblu-meters-esp8266-improved/issues)
- **Discussions**: [Ask questions](https://github.com/yourusername/everblu-meters-esp8266-improved/discussions)
- **Documentation**: [Read the docs](../docs/)

## License

This component is under the MIT licence, see [LICENSE.md](../../LICENSE.md), except parts of the radio code that derive from radian_trx: see [THIRD_PARTY_NOTICES.md](../../THIRD_PARTY_NOTICES.md).
