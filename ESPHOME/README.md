# ESPHome component for EverBlu Cyble meters

An ESPHome external component that reads Itron EverBlu Cyble Enhanced water and gas meters (RADIAN protocol, 433 MHz) with an ESP8266 or ESP32 and a CC1101 radio. It talks to Home Assistant through the ESPHome API, so no MQTT broker is needed. It shares its radio and protocol code with the standalone MQTT firmware.

> [!TIP]
> **New to this?** Follow [Get started with ESPHome](../docs/getting-started/esphome.md). It goes from the meter label to readings in Home Assistant, with wiring diagrams and about six lines of YAML. This page is the reference for every option and sensor.

<details>
<summary>Table of Contents</summary>

<!-- START doctoc generated TOC please keep comment here to allow auto update -->
<!-- DON'T EDIT THIS SECTION, INSTEAD RE-RUN doctoc TO UPDATE -->
**Table of Contents**

- [Documentation](#documentation)
- [Quick start](#quick-start)
  - [The packages](#the-packages)
  - [Change a package setting](#change-a-package-setting)
  - [Another board with the packages](#another-board-with-the-packages)
  - [Stay on one version](#stay-on-one-version)
- [Example configurations](#example-configurations)
- [Requirements](#requirements)
- [Wiring](#wiring)
- [Board-specific configuration](#board-specific-configuration)
  - [Arduino Nano ESP32 (ESP32-S3)](#arduino-nano-esp32-esp32-s3)
  - [Other ESP32 boards](#other-esp32-boards)
  - [Boards with a built-in CC1101 and a shared SPI bus](#boards-with-a-built-in-cc1101-and-a-shared-spi-bus)
- [ESPHome Device Builder](#esphome-device-builder)
- [Configuration reference](#configuration-reference)
  - [Key parameters](#key-parameters)
  - [Schedule options](#schedule-options)
  - [Custom schedule example](#custom-schedule-example)
  - [Timezone adjustment](#timezone-adjustment)
  - [Radio frequency](#radio-frequency)
  - [Logging](#logging)
- [Available sensors](#available-sensors)
  - [Numeric sensors](#numeric-sensors)
  - [Text sensors](#text-sensors)
  - [Binary sensors](#binary-sensors)
  - [Alarms, leak, backflow and meter details](#alarms-leak-backflow-and-meter-details)
  - [Monthly history](#monthly-history)
  - [Control buttons](#control-buttons)
  - [Optional read-only diagnostics](#optional-read-only-diagnostics)
  - [Sensor options](#sensor-options)
- [Several meters on one board](#several-meters-on-one-board)
  - [Frequency scans in multi-meter setups](#frequency-scans-in-multi-meter-setups)
- [Home Assistant](#home-assistant)
- [Troubleshooting](#troubleshooting)
- [Licence](#licence)
- [Credits](#credits)
- [Links](#links)

<!-- END doctoc generated TOC please keep comment here to allow auto update -->

</details>

## Documentation

| Page | What it covers |
| --- | --- |
| [Get started with ESPHome](../docs/getting-started/esphome.md) | Parts, wiring, Device Builder and the first reading, step by step |
| This page | Every option, sensor and button, the packages and the examples |
| [ESPHome and Home Assistant](docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md) | Templates for the meter's history, utility meters and dashboards |
| [Upgrading](docs/UPGRADING.md) | Changes to check when you update from an older version |
| [Troubleshooting](../docs/TROUBLESHOOTING.md) | What to do when the meter does not answer or readings look wrong |
| [Developer guide](docs/DEVELOPER_GUIDE.md) | How the component is built, how `ESPHOME-release/` is prepared, its code style and linting |

## Quick start

There are two ways to set up a meter:

1. **With the packages** (recommended). Your device YAML keeps what the ESPHome Device Builder wrote and loads ready-made settings from this repository. [Get started with ESPHome](../docs/getting-started/esphome.md) shows each step.
2. **With a complete YAML file** that you write and change yourself. Start from one of the [example configurations](#example-configurations).

Both fetch the component from this repository's `main` branch each time ESPHome builds the firmware, at most once a day (`refresh: 1d`). To build from a local copy of the repository instead, set `type: local` and `path:` to its `ESPHOME-release` folder in `external_components:` (see [Component structure](docs/DEVELOPER_GUIDE.md#component-structure) for how that folder is made).

### The packages

The files are in [packages/](packages/). Load one board file and one meter file:

| File | What it sets |
| --- | --- |
| [esp32-devkit.yaml](packages/esp32-devkit.yaml) | The SPI bus (`everblu_spi`) and CC1101 pins for an ESP32 DevKit (`board: esp32dev`): SCK 18, MISO 19, MOSI 23, CSN 25, GDO0 4, GDO2 27 |
| [d1-mini.yaml](packages/d1-mini.yaml) | The same for a Wemos D1 Mini (`board: d1_mini`): SCK 14, MISO 12, MOSI 13, CSN 15, GDO0 5, GDO2 4. Also right for a NodeMCU or Feather HUZZAH |
| [water-meter.yaml](packages/water-meter.yaml) | The component, a Home Assistant time source (`everblu_time`) and a water meter with id `water_meter`, its buttons and sensors |
| [gas-meter.yaml](packages/gas-meter.yaml) | The same for a gas meter, with id `gas_meter` |

Your own YAML sets the meter code with `substitutions:` and lists the two files:

```yaml
substitutions:
  meter_code: "21-1234567-180"

packages:
  everblu:
    url: https://github.com/genestealer/everblu-meters-esp8266-improved
    files:
      - ESPHOME/packages/esp32-devkit.yaml
      - ESPHOME/packages/water-meter.yaml
```

On an ESP32 your own `esp32:` block must use `framework: type: arduino`. The component does not build with ESP-IDF, which the Device Builder picks for new ESP32 devices.

The meter files add these sensors: volume, read counter, battery, RSSI, LQI, status, last reading time, history, reading active, last error, CC1101 state, CC1101 connected, GDO2 timeouts, firmware version, the read statistics, the frequency sensors, the meter's serial, year, clock, ID and clock offset, the wake and sleep times and the reading schedule. The buttons are Read Meter Now, Stop Reading, Frequency Scan, Deep Frequency Scan, Reset Frequency Offset and Diagnostic Report. Each is described under [Available sensors](#available-sensors).

### Change a package setting

Add a block that extends the meter from the package. Use `water_meter` or `gas_meter`:

```yaml
everblu_meter:
  - id: !extend water_meter
    read_hour: 11
    leak:
      name: "Leak"
```

The same works for any option in the [configuration reference](#configuration-reference) and any sensor under [Available sensors](#available-sensors). To remove a sensor from a package, use `!remove`:

```yaml
everblu_meter:
  - id: !extend water_meter
    lqi: !remove
```

### Another board with the packages

Leave out the board file and give the pins yourself. The SPI bus must have the id `everblu_spi`. This is for an ESP32-C3 DevKitM-1:

```yaml
substitutions:
  meter_code: "21-1234567-180"
  everblu_cs_pin: GPIO10
  everblu_gdo0_pin: GPIO4
  everblu_gdo2_pin: GPIO3

spi:
  - id: everblu_spi
    clk_pin: GPIO6
    miso_pin: GPIO5
    mosi_pin: GPIO7

packages:
  everblu:
    url: https://github.com/genestealer/everblu-meters-esp8266-improved
    files:
      - ESPHOME/packages/water-meter.yaml
```

### Stay on one version

By default the packages and the component both come from `main`, so a rebuild picks up the latest release. To stay on one release, give its tag in both places:

```yaml
substitutions:
  meter_code: "21-1234567-180"
  everblu_ref: v4.0.0          # the component

packages:
  everblu:
    url: https://github.com/genestealer/everblu-meters-esp8266-improved
    ref: v4.0.0                # the package files
    files:
      - ESPHOME/packages/esp32-devkit.yaml
      - ESPHOME/packages/water-meter.yaml
```

## Example configurations

Complete files, for when you want to write the whole configuration yourself. Each is in two parts. Part 1 is the device: board, Wi-Fi, API and updates. Part 2 is the meter. If the Device Builder made your device, keep its own lines, make the change the file's header names (`type: arduino` on an ESP32, `board: d1_mini` on a D1 Mini, plus the `substitutions:` and `devices:` blocks for two meters) and copy Part 2. Otherwise copy the whole file and put `wifi_ssid`, `wifi_password`, `ap_password` and `api_encryption_key` in your `secrets.yaml`.

1. **[Water meter](example-water-meter.yaml)**: every sensor, on a Wemos D1 Mini.
2. **[Gas meter](example-gas-meter-minimal.yaml)**: a smaller set of sensors, on an ESP32 DevKit.
3. **[Advanced](example-advanced.yaml)**: a custom schedule, more retries, a web server and debug logging, on an ESP32 DevKit.
4. **[Two meters](example-multi-meter.yaml)**: two meters on one board and one radio, each its own device in Home Assistant.
5. **[Arduino Nano ESP32](example-nano-esp32.yaml)**: the build options and pins for that board.

## Requirements

- An ESP8266 or ESP32 board, wired to a 433 MHz CC1101 radio. Parts and wiring: [Get started with ESPHome](../docs/getting-started/esphome.md#2-get-the-parts) and the [pin reference](../docs/HARDWARE.md).
- An Itron EverBlu Cyble Enhanced radio module on a water or gas meter.
- ESPHome 2026.1.0 or later. The component's config validation checks this, so an older ESPHome stops with a clear message. The examples are written for 2026.9 or later and the two-meter example for 2026.11 or later.
- On ESP32, the Arduino framework (`framework: type: arduino`).

## Wiring

The CC1101 needs 3.3 V, the board's SPI pins (SCK, MISO, MOSI and CSN) and two signal pins, GDO0 and GDO2. Diagrams for the ESP32 DevKit and the Wemos D1 Mini are in [Get started with ESPHome](../docs/getting-started/esphome.md#3-wire-it-up). Every board, CC1101 module pin orders and the GDO2 details are in the [pin reference](../docs/HARDWARE.md). If you cannot wire GDO2, set `disable_gdo2_fifo_management: true` instead of `gdo2_pin`.

## Board-specific configuration

### Arduino Nano ESP32 (ESP32-S3)

The Arduino Nano ESP32 may need these `platformio_options`, depending on your ESPHome and PlatformIO versions. They select the board's USB mode at build time.

```yaml
esphome:
  name: everblu-nano-esp32
  platformio_options:
    build_unflags:
      - -DARDUINO_USB_CDC_ON_BOOT=0
      - -DARDUINO_USB_CDC_ON_BOOT=1
      - -DARDUINO_USB_MODE=0
      - -DARDUINO_USB_MODE=1
    build_flags:
      - -DARDUINO_USB_CDC_ON_BOOT=1
      - -DARDUINO_USB_MODE=1

esp32:
  board: arduino_nano_esp32
  framework:
    type: arduino
```

See [example-nano-esp32.yaml](example-nano-esp32.yaml) for a complete configuration with pins.

### Other ESP32 boards

Other ESP32 boards, such as the ESP32 DevKit (`esp32dev`) and the ESP32-C3, need no `platformio_options`. Use the Arduino framework:

```yaml
esp32:
  board: esp32dev
  framework:
    type: arduino
```

### Boards with a built-in CC1101 and a shared SPI bus

On boards where the CC1101 shares the SPI bus with a display or an SD card (for example the LilyGO T-Embed CC1101 Plus), every other device's chip-select pin must be held high (inactive) so it does not fight the radio for MISO. A floating display or SD chip-select makes MISO read a stuck value (often `0x0F`), which looks like "the radio received data that decodes to nothing". Also check that `gdo0_pin` is the pin the board actually wires to GDO0: on some T-Embed variants it is GPIO 3. The firmware runs an SPI self-test at boot and logs `CC1101 SPI self-test FAILED ... MISO is stuck` when it sees this.

## ESPHome Device Builder

The component works in the Device Builder's YAML editor: it validates, compiles, installs and updates over the air like any other configuration. It does not appear in the Device Builder's visual catalogue of components, which only lists ESPHome's built-in components. That is true of every external component.

## Configuration reference

The snippets on this page use `!extend water_meter`, so you can add them to a configuration made with the packages. In a configuration you wrote yourself, put the options in your own `everblu_meter:` block instead.

### Key parameters

<!-- markdownlint-disable MD060 -->
| Parameter | Type | Default | Required | Description |
| --- | --- | --- | --- | --- |
| `meter_code` | string | - | Yes | The code under the barcode on the meter's label, with dashes: `YY-SSSSSSS-NNN`. The last three digits are optional. If they do not match the year and serial, validation and the boot log warn so a typing mistake can be spotted; the meter is still read |
| `meter_type` | enum | `water` | No | `water` or `gas` |
| `spi_id` | id | - | Yes | The id of your `spi:` bus |
| `cs_pin` | pin | - | Yes | The CC1101's CSN (chip select) pin |
| `gdo0_pin` | pin | - | Yes | The CC1101's GDO0 pin |
| `gdo2_pin` | pin | - | Yes\* | The CC1101's GDO2 pin. The firmware uses it to know when the radio's buffer needs filling or emptying. \*Not needed if `disable_gdo2_fifo_management: true` |
| `disable_gdo2_fifo_management` | bool | `false` | No | Use the older method that checks the radio's buffer over SPI instead of watching GDO2. With `true`, `gdo2_pin` is not needed and GDO2 need not be wired |
| `time_id` | id | - | Yes | The id of your `time:` component |
| `frequency` | float | `433.82` | No | Base radio frequency in MHz. A saved offset from a scan is added on top. See [Radio frequency](#radio-frequency) before changing it |
| `auto_scan` | bool | `false` | No | Run a Deep Scan once after time is set, if this meter has no saved offset yet |
| `auto_scan_on_failure` | bool | `true` | No | Run a Scan once when reads keep failing and the component goes into cooldown, to follow a meter whose frequency has drifted |
| `reading_schedule` | string | `Monday-Friday` | No | Days to read on. See [Schedule options](#schedule-options) |
| `read_hour` | int | `10` | No | Hour of the daily reading, 0 to 23, in UTC. With `auto_align_time` on, this is the time of the first daily reading after a restart; see [Schedule options](#schedule-options) |
| `read_minute` | int | `0` | No | Minute of the daily reading, 0 to 59 |
| `timezone_offset` | int | `0` | No | Your local time's offset from UTC in **minutes**. Used for the schedule's days, auto-align and the wake-time sensors. See [Timezone adjustment](#timezone-adjustment) |
| `auto_align_time` | bool | `true` | No | After a scheduled reading, move the reading time into the meter's wake hours, corrected for the meter's clock error |
| `auto_align_midpoint` | bool | `true` | No | When moving the reading time, aim for the middle of the wake hours instead of their start |
| `disable_scheduled_readings` | bool | `false` | No | No daily reading. The buttons still work |
| `initial_read_on_boot` | bool | `false` | No | Read as soon as time is set after a restart |
| `max_retries` | int | `5` | No | Attempts before cooldown, 1 to 50. Attempts are 5 seconds apart |
| `retry_cooldown` | duration | `1h` | No | Wait after `max_retries` failed attempts |
| `gas_volume_divisor` | int | unset | No | Gas only. Overrides the meter's pulse value: m³ = index / divisor. Leave unset to use the pulse value |
| `debug_cc1101` | bool | `false` | No | Write the raw frames to the log as hex, for reporting wrong readings |
| `rx_attenuation` | int | `0` | No | Lower the radio's input gain by `6`, `12` or `18` dB, for a board that must sit very close to the meter. Use it only when the log shows `*** NEAR-FIELD SATURATION DETECTED ***` |
| `wakeup_duration` | duration | `2s` | No | Length of the wake-up signal before each request: `2s`, `2.5s` or `3s`. Try a longer one only for a meter that never answers |
| `tx_stop_bits` | int | `3` | No | Stop bits between the bytes of the request: `3` or `2`. Try `2` only for a meter that never answers |
<!-- markdownlint-enable MD060 -->

`adaptive_threshold` is still accepted so older configurations validate, but it does nothing. See [Upgrading](docs/UPGRADING.md).

### Schedule options

`reading_schedule` takes one of:

- `Monday-Friday`: weekdays (the default)
- `Monday-Saturday`: Monday to Saturday
- `Monday-Sunday`: every day
- `Monday`, `Tuesday`, `Wednesday`, `Thursday`, `Friday`, `Saturday` or `Sunday`: that day only

Many meters only answer on weekdays during working hours, so a weekend schedule may never get a reading.

With `auto_align_time` on (the default), `read_hour` and `read_minute` set the first daily reading after a restart. After a successful daily reading the time moves into the meter's wake hours (their middle, with `auto_align_midpoint`). It is worked out again after each successful daily reading and goes back to `read_hour` on a restart. `read_minute` is added to the aligned time, adjusted for the meter's clock error, so several meters with different minutes stay apart. A reading from the button does not move the time. Set `auto_align_time: false` to keep exactly the time you give.

### Custom schedule example

```yaml
everblu_meter:
  - id: !extend water_meter
    # Tuesday only, early morning
    reading_schedule: Tuesday
    read_hour: 6
    read_minute: 30

    # More attempts, shorter cooldown
    max_retries: 15
    retry_cooldown: 30min
```

### Timezone adjustment

The daily reading time (`read_hour`, `read_minute`) is always in UTC. `timezone_offset` tells the component your local time, as an offset from UTC in minutes. Meters keep local time, so the component uses it to:

- decide which day it is for `reading_schedule`;
- turn the meter's wake hours into UTC when auto-align moves the reading time;
- show the wake and sleep times in local time.

Examples: `60` for UTC+1, `-300` for UTC-5, `330` for UTC+5:30. It does not follow summer time: change it when the clocks change, or pick one value for the whole year. ESPHome's own `timezone:` setting on the `time:` component is not used for this.

With auto-align aiming for the middle of the wake hours (the default), an offset that is an hour or two out still puts the reading inside them. So you can leave it at `0` unless you live far from UTC. With `0`, though, **Wake Time (Local)** and **Sleep Time (Local)** show UTC and **Meter Clock Offset** includes your difference from UTC.

```yaml
everblu_meter:
  - id: !extend water_meter
    timezone_offset: 60   # UTC+1, for example the UK in summer
```

### Radio frequency

Most meters answer at the default 433.82 MHz and need no change.

- **Scans.** Frequency Scan and Deep Frequency Scan search for the meter and save an offset from `frequency` for that meter. The offset survives restarts and is added to `frequency` on every reading. After a scan finds the meter, leave `frequency` as it is.
- **When to change `frequency`.** Only when the meter transmits so far from 433.82 MHz that the scans cannot reach it: they search up to 200 kHz either side. Set `frequency` near the meter, press **Reset Frequency Offset** so the old offset is not added on top, then run a scan.
- **Automatic scans.** `auto_scan_on_failure` (on by default) runs a Scan once when reads keep failing. `auto_scan` (off by default) runs a Deep Scan once at start-up for a meter with no saved offset.
- The `-D FREQUENCY` build flag of the MQTT firmware has no effect in ESPHome.

How the scans work, with one meter or several, is under [Frequency scans in multi-meter setups](#frequency-scans-in-multi-meter-setups).

### Logging

Replace the `logger:` line in your file with:

```yaml
logger:
  level: VERBOSE            # The most detail any component may log at
  logs:
    everblu_meter: VERBOSE  # Maximum detail from the meter reader
    sensor: WARN            # Fewer sensor messages
```

## Available sensors

All are optional: leave one out and it is not created. The packages include most of them (see [The packages](#the-packages)).

### Numeric sensors

| Key | Unit | What it shows |
| --- | --- | --- |
| `volume` | L (water) or m³ (gas) | The meter's reading |
| `counter` | - | The meter's read counter. It goes up by one each time the meter is read and wraps from 255 to 0 |
| `battery` | months | Battery life left, as the meter estimates it |
| `rssi` | dBm | Signal strength of the meter's reply. -60 to -85 dBm is typical |
| `rssi_percentage` | % | RSSI shown as 0 to 100% (-120 to -40 dBm), for a signal bar. Judge the link from the dBm value |
| `lqi` | - | Link quality, 0 to 127. Lower is better |
| `lqi_percentage` | % | LQI shown as 0 to 100%. Higher is better |
| `total_attempts` | - | Read attempts since restart |
| `successful_reads` | - | Successful readings since restart |
| `failed_reads` | - | Failed attempts since restart |
| `gdo2_timeouts` | - | GDO2 faults since restart. A count that keeps growing points at GDO2 wiring, not at the radio link |
| `frequency_offset` | kHz | This meter's saved offset from `frequency` |
| `tuned_frequency` | MHz | `frequency` plus the saved offset: the frequency this meter is read on |
| `frequency_estimate` | kHz | The radio's estimate of how far off tune the last reply was. Helps to watch drift |
| `meter_clock_offset` | min | How far the meter's clock is ahead (+) or behind (-) local time. Shown after a reading once ESPHome has the time |

`frequency_offset`, `tuned_frequency` and `frequency_estimate` belong to each meter. With several meters, add them to each `everblu_meter:` entry.

### Text sensors

| Key | What it shows |
| --- | --- |
| `status` | What the component is doing: `Ready`, `Reading successful`, `Retry scheduled`, `Failed after max retries`, `Reading stopped`, `Confirming new calibration`, `Auto frequency scan after failed reads`, scan progress messages, the result of a frequency scan with the number of wake-ups it sent or `Error` |
| `error` | The last error, or `None` after a successful reading |
| `radio_state` | The CC1101: `Idle`, `Reading`, `Frequency Scanning` or `unavailable`. `Error` means a scan ended with a radio or storage fault |
| `timestamp` | Time of the last successful reading |
| `history_json` | The meter's monthly history. See [Monthly history](#monthly-history) |
| `firmware_version` | Version of this component |
| `meter_serial_sensor` | The serial number from `meter_code` |
| `meter_year_sensor` | The year from `meter_code` |
| `meter_clock_sensor` | The meter's own clock (`YYYY-MM-DD HH:MM:SS`) |
| `meter_model_sensor` | The meter's ID, for example `99XX123456` |
| `time_start` / `time_end` | The meter's wake and sleep hours, on the meter's own clock (`HH:MM`) |
| `wake_time_local` / `sleep_time_local` | The same, corrected for the meter's clock error, in local time (`HH:MM`) |
| `next_wake_time` / `next_sleep_time` | When the meter next starts and stops answering |
| `reading_schedule_sensor` | The days readings are taken |
| `reading_time_utc_sensor` | The reading time in use, in UTC. It moves when auto-align puts it inside the meter's wake hours |

If the send guard ever refuses a request, `status` and `error` both show `Request blocked by send guard: firmware bug, report it` and the read is not retried. Please report it.

The meter ID on `meter_model_sensor` is not published if it holds a byte above `0x7E` or a control character other than padding. Keep the sensor's `name:` as it is: ESPHome builds the Home Assistant entity ID from the name, so renaming it creates a new entity.

### Binary sensors

| Key | What it shows |
| --- | --- |
| `active_reading` | On while a reading is in progress |
| `radio_connected` | On when the board can talk to the CC1101 |

### Alarms, leak, backflow and meter details

These come from the reply the meter already sends on every reading. All are optional. If you use none of them, the firmware is built without them. They update after each successful reading.

The evidence for each is in [RADIAN_READ_PROTOCOL.md](../docs/protocol/RADIAN_READ_PROTOCOL.md) (sections 6.1, 6.4 and 10). "Verified" means two independent sources agree, or one plus our own captures. "App-only" means only the study of Itron's apps supports it; no capture confirms the meaning.

| Key | Type | What it shows | Evidence |
| --- | --- | --- | --- |
| `pulse_value` | sensor, L | Litres per pulse (0.0001 to 1000). Not published when the meter sends a code the protocol does not define | verified (codes 4 and 5) |
| `leak_threshold` | sensor | The meter's leak threshold, in L/h (water) or m³/h (gas). 0 means leak detection is off. How the meter uses it to count a leak day is not known | layout verified; meaning app-only |
| `leak_days` | sensor, d | Days with a leak so far this month. Only sent by meters that include monthly history | verified |
| `backflow_volume` | sensor | The meter's backflow index, in the volume's units. Only sent by meters that include monthly history | app-only |
| `battery_past_life` | binary | On when the battery byte is `0xFF`, which Itron's configuration tool shows as past its expected life. `battery` then shows 0 months | app-only |
| `leak` | binary | The meter's daily leak flag | app-only |
| `backflow` | binary | The meter's daily backflow flag | app-only |
| `battery_alarm` | binary | The meter's battery alarm. What sets it is not known | app-only |
| `magnetic_tamper_alarm` | binary | The meter's magnetic tamper alarm | app-only |
| `removal_alarm` | binary | The meter's current removal alarm | app-only |
| `stored_removal_alarm` | binary | The meter's stored removal alarm | app-only |
| `detection_alarm` | binary | The meter's "detection" alarm. Its exact cause is not described | app-only |
| `memory_alarm` | binary | The meter's memory alarm | app-only |
| `radio_wakeup_alarm` | binary | The meter's radio wake-up alarm. Its exact cause is not described | app-only |

`leak`, `backflow`, `leak_days` and `backflow_volume` show on the device page; the rest are diagnostic entities. The binary sensors use the `problem` device class (Home Assistant shows Problem or OK), except the tamper and removal alarms (`tamper`) and `battery_past_life` (`battery`, shown as Low or Normal). Every one of them is off on the three water meters we have captured.

The other flags in the same field (module state, an option flag, fixed-network support and mode, daylight saving and two medium flags) are not published: they describe how the module is set up or their meanings are not known. They are written to the log after each reading as `Diagnostic word`. The "neither cold nor hot water" flag does not mean a gas meter.

`pulse_value` has 4 decimals so the smallest pulse value shows. Set `accuracy_decimals: 0` if your meter is at 1 L per pulse or more.

```yaml
everblu_meter:
  - id: !extend water_meter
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

### Monthly history

`history_json` holds up to 13 months of readings stored in the meter itself, as JSON:

```json
{
  "monthly_usage": [16773, 16703, 11803, 8829, 7287, 8121, 8002, 7067, 7533, 10606, 9624, 12575],
  "current_month_usage": 7276,
  "months_available": 13
}
```

- `monthly_usage`: use in each past month, oldest first.
- `current_month_usage`: use so far this month.
- `months_available`: how many months the meter holds (usually 13).

The values are in pulses. On a meter at 1 L per pulse they are litres. It updates when the meter is read. Templates that turn it into Home Assistant sensors are in [ESPHome and Home Assistant](docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md#accessing-historical-data).

### Control buttons

| Key | What it does |
| --- | --- |
| `request_reading_button` | Read the meter now |
| `stop_reading_button` | Stop the current reading and its retries. Also asks a running Deep Scan to stop at its next step |
| `scan_button` | Search within 20 kHz either side of this meter's saved frequency, then run a Deep Scan if nothing answers |
| `deep_scan_button` | Search 200 kHz either side of this meter's `frequency`, then fine-tune around the first answer |
| `reset_frequency_button` | Clear this meter's saved offset |
| `diagnostic_report_button` | Write one block to the log with the pins, an SPI self-test, the key CC1101 settings, the GDO0 and GDO2 levels and this meter's last frequency scan with the number of wake-ups it sent. It works even when the radio never started. Press it first when reporting a problem |

### Optional read-only diagnostics

Add only the button and result keys you need to the `everblu_meter:` entry for that meter. For example:

```yaml
read_wake_profile_button:
  name: "Read Meter Wake Profile"
wake_profile:
  name: "Meter Wake Profile"
extra_read_status:
  name: "Optional Read Status"
```

| Button key | Required result keys | What the button reads |
| --- | --- | --- |
| `read_wake_profile_button` | `wake_profile` | Opening and closing hours in meter time, weekday mask and weekday names. This is separate from the reader's `reading_schedule` |
| `read_current_flow_button` | `current_flow_raw` | The raw unsigned flow value as text. Its units and scaling are not confirmed |
| `read_full_fdr_button` | `fdr_archive` and `fdr_archive_metadata` | The full stored consumption archive and its encoding settings. See the [archive format](../docs/MQTT_TOPICS.md#full-fdr-archive) |
| `try_frame1_button` | `frame1_reading` | One experimental `0x70` frame 1 read for a module that does not answer `0x40`. The result is separate from the normal volume and history sensors |

The optional `extra_read_status` text sensor reports the last button attempt. Errors are also logged. A failed read leaves the last good result unchanged. A module may not support one of the reads or may refuse it with the access field set to zero.

These buttons do not change the meter's clock, configuration or stored frequency offset. They do not run at boot or alongside scheduled reads. Use them sparingly while the meter is awake: each press costs one wake-up, or up to two for Full FDR. There are no retries or scans.

Use the native API or local automations. The component never publishes these buttons over ESPHome's `mqtt:` component, because a retained command could repeat a read; their results are published as usual.
With `web_server:` enabled, optional read buttons require ESPHome 2026.11.0 or later. Set them to `internal: true` for local automations and leave `include_internal` off.

### Sensor options

Each sensor takes ESPHome's usual sensor options:

```yaml
everblu_meter:
  - id: !extend water_meter
    volume:
      name: "Water Volume"
      accuracy_decimals: 1
      icon: "mdi:water"
      filters:
        - delta: 0.1
```

## Several meters on one board

One board and one CC1101 can read several meters. List one `everblu_meter:` entry per meter, each with its own `id`, `meter_code` and entity names. All entries share the radio, so declare the shared pins with `allow_other_uses: true` on `cs_pin`, `gdo0_pin` and `gdo2_pin` in every entry. [example-multi-meter.yaml](example-multi-meter.yaml) shows two meters, each as its own device in Home Assistant.

Give each meter its own `read_minute` so their daily readings start at different times, as the example does.

### Frequency scans in multi-meter setups

Each `everblu_meter:` entry has its own base `frequency` and saved offset.
Entries can use different base frequencies. Before
each read, the reader applies that meter's tuning to the shared CC1101.

Declare `scan_button`, `deep_scan_button`, `reset_frequency_button`,
`stop_reading_button`, `frequency_offset`, `tuned_frequency` and
`frequency_estimate` on each meter, as shown in
[example-multi-meter.yaml](example-multi-meter.yaml). Use the meter's `device_id`
to put these entities on its Home Assistant sub-device. `tuned_frequency`
reports that meter's saved setting, not an instantaneous read of radio registers.
CC1101 connectivity, radio state and firmware version remain device-level entities.

One scan owns the radio until it finishes. Other reads pause, and another scan
or reset request is rejected while it is busy. A meter's Stop button cancels
only its own scan or retries. A cancelled or unsuccessful scan restores the
previous setting; a hardware fault may prevent the restore and is reported.

Deep Scan follows the same policy in ESPHome and standalone MQTT:

1. Search ±200 kHz at nominal 10 kHz intervals: the whole range a saved offset can take.
2. If the complete pass finds nothing, repeat once at nominal 2.5 kHz intervals.
3. From a successful hit, sample nine settings spanning ±9.5 kHz around it at
  approximately 2.380 kHz intervals, once each. Repeat up to three decoded settings:
  the last to answer and the two best remaining by absolute FREQEST.
4. Rank by successful decodes, then average absolute FREQEST. Break ties towards the
  latest sample. Require at least two of three confirmation reads before saving;
  if confirmation fails, check the last refinement answer if it is different.
  Compare against three reads at an existing calibration before replacing it.

The scan deliberately does not map the edges of the band the meter answers over. Field
logs show the meter decoding across a span far wider than the tuning resolution, and a
missed reply usually means the meter was not transmitting rather than that the setting
is wrong. Refinement only has to escape a marginal corner of that band. A response that
cannot be reproduced is treated as a false start and the search carries on, up to twice
per scan.

The scanner uses integer CC1101 register steps: approximately 9.918 kHz for
coarse acquisition and 2.380 kHz for the fallback pass and refinement.
These are tuning resolutions, not guarantees of carrier-estimation accuracy.
Each read takes several seconds, so a scan that has to search the full range still
takes minutes. After the first answer, the scan usually sends 15 to 18 more
`0x40` requests for refinement and verification. A failed candidate can add three
requests to check the last refinement answer; false starts and a later confirmation
reading add more. The meter may hear a different number. Stop is handled
between complete radio transactions. The phase and meter identity appear in the log.

`auto_scan_on_failure` uses the Scan policy at most once per failure streak, re-armed by
the next successful read or scheduled reading or, with scheduled readings disabled, each manual read. `auto_scan`
starts a Deep Scan once after time synchronises when that meter has no saved
calibration. A stored zero offset is a valid calibration, not a request to scan again.

Offsets are saved under a key made from the meter's year and serial, so each meter
keeps its own and they survive a restart. Reset and scan again after changing a
meter's base `frequency`. How offsets saved by older versions are carried over is
in [Upgrading](docs/UPGRADING.md).

FREQEST comes from the data-frame sync measurement. Compare each meter's tuned
frequency and residual estimate; do not assume that nearby meters require the
same tuning or that RSSI alone identifies a usable setting.

## Home Assistant

- Add the volume sensor to the **Energy dashboard** as a water or gas source.
- A **Utility Meter helper** on top of the volume sensor keeps dashboards and automations working if you later change hardware or switch to the MQTT firmware.
- To move old history onto a new sensor, see [moving history to a new sensor](../docs/HOME_ASSISTANT.md#moving-history-to-a-new-sensor).

Steps and examples: [Using the readings in Home Assistant](../docs/HOME_ASSISTANT.md) and [ESPHome and Home Assistant](docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md).

## Troubleshooting

Press **Diagnostic Report** first and read the block it writes to the log. Then:

- **CC1101 State is `unavailable` or CC1101 Connected is off.** The board cannot talk to the radio. Check the 3.3 V supply and the SPI wiring.
- **"No meter response".** Check `meter_code`, try again on a weekday during working hours (many meters answer only between about 08:00 and 16:00, Monday to Friday) and put the board 1 to 5 m from the meter. After one good reading, `wake_time_local` and `sleep_time_local` show your meter's hours.
- **"Corrupted frame received".** The signal is weak or slightly off tune. Move the board. If it keeps happening, press **Frequency Scan**.
- **Every frame fails its check with a very strong signal** (RSSI above -50 dBm). The board is too close to the meter and the radio is overloaded; the log shows `*** NEAR-FIELD SATURATION DETECTED ***`. Move it 1 to 2 m away. If it must stay close, add `rx_attenuation: 6` (or `12` or `18`).
- **The volume is 0, tiny, negative or jumps.** Add `debug_cc1101: true`, take a reading and follow [readings are wrong](../docs/TROUBLESHOOTING.md#volume-readings-are-wrong).
- **A gas reading is out by a factor of 10 or 100.** Check the meter's pulse value; set `gas_volume_divisor` only if it is wrong.
- **"requires ESP32 Arduino framework".** Change `type: esp-idf` to `type: arduino` in your `esp32:` block.

More: [Troubleshooting](../docs/TROUBLESHOOTING.md).

## Licence

MIT, see [LICENSE.md](../LICENSE.md). Parts of the radio code derive from radian_trx and are not covered by the MIT licence: see [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## Credits

Based on the EverBlu Meters ESP8266 project with architectural improvements for reusability and ESPHome integration.

## Links

- **Main project**: [README](../README.md)
- **GitHub repository**: <https://github.com/genestealer/everblu-meters-esp8266-improved>
- **ESPHome documentation**: <https://esphome.io/>
- **Home Assistant**: <https://www.home-assistant.io/>
