# Standalone MQTT firmware guide

How to build, flash and configure the PlatformIO firmware that publishes meter readings over MQTT. This page is the reference for every setting. New to VS Code and PlatformIO? Follow [Get started with MQTT](getting-started/mqtt.md) instead, step by step. If you use ESPHome, see [Get started with ESPHome](getting-started/esphome.md).

Related pages: [wiring](getting-started/wiring.md), [hardware reference](HARDWARE.md), [MQTT topics](MQTT_TOPICS.md), [troubleshooting](TROUBLESHOOTING.md).

## Requirements

- [Visual Studio Code](https://code.visualstudio.com/) with the [PlatformIO extension](https://platformio.org/install/ide?install=vscode).
- An MQTT broker. In Home Assistant this is usually the Mosquitto add-on together with the MQTT integration.
- A board and CC1101 wired as described in [Wiring](getting-started/wiring.md).

## 1. Create `include/private.h`

Copy `include/private.example.h` to `include/private.h`. The file is gitignored, so your credentials stay out of commits. The settings you must fill in are at the top of the file, in sections 1 to 4. Optional and advanced settings follow. The [configuration reference](#configuration-reference) below lists them all.

These settings have no usable default:

```cpp
#define SECRET_WIFI_SSID "my-network"
#define SECRET_WIFI_PASSWORD "my-password"

#define SECRET_MQTT_SERVER "192.168.1.10"
#define SECRET_MQTT_USERNAME "mqtt-user"        // NULL (no quotes) for both if your broker has no login
#define SECRET_MQTT_PASSWORD "mqtt-password"

#define METER_CODE "99-1234567-174"             // see "Meter code" below
#define METER_TYPE "water"                      // or "gas"

#define GDO0 5                                  // CC1101 GDO0 pin: 5 on ESP8266 boards, 4 on ESP32 DevKit
#define GDO2 4                                  // CC1101 GDO2 pin: 4 on ESP8266 boards, 27 on ESP32 DevKit
```

`SECRET_MQTT_CLIENT_ID` and `SECRET_NTP_SERVER` are required too, but the values in the example file work as they are.

### Meter code

Copy the code printed **under the barcode** on the meter label, keeping the dashes. Do not use the date printed further down the label (such as `11/2023`).

![Cyble meter label](images/meter_label.jpg)

- Label format: `YY-SSSSSSS-NNN`, for example `99-1234567-174`.
- `YY` is the production year and `SSSSSSS` the serial number. The serial is used in MQTT topics and entity IDs.
- The `-NNN` suffix is optional and is not sent to the meter. It is a check value over the year and serial: when it is given and does not match, the firmware logs a warning at boot so a mistyped code can be spotted. The meter is still read.
- Leading zeros in the serial are fine: `23-0123456-065` is valid. They are dropped after parsing, so topics use `123456`.

```cpp
#define METER_CODE "99-1234567-174"  // with suffix
#define METER_CODE "99-1234567"      // without suffix, also valid
```

### Gas meters

With `METER_TYPE "gas"` the reading is published in m³ with the `gas` device class. The firmware works out m³ from the meter's pulse value (litres per pulse), which comes with every reading. `GAS_VOLUME_DIVISOR` is only needed to override it: the index is then divided by that number. A warning is logged once if it differs from the meter. Water meters are scaled by the pulse value too, so a meter at 10 L per pulse is published in litres rather than pulses. [GAS_METER_CONFIGURATION.md](GAS_METER_CONFIGURATION.md) has the details.

| Meter type        | Unit              | Home Assistant device class |
| ----------------- | ----------------- | --------------------------- |
| `water` (default) | Litres (L)        | `water`                     |
| `gas`             | Cubic metres (m³) | `gas`                       |

## 2. Build and upload over USB

1. Open the repository folder in VS Code.
2. Pick your board's environment in the PlatformIO status bar. The default is `huzzah`.

   | Board                         | USB environment | OTA environment   |
   | ----------------------------- | --------------- | ----------------- |
   | Adafruit Feather HUZZAH       | `huzzah`        | `huzzah-ota`      |
   | WeMos D1 Mini                 | `d1_mini`       | `d1_mini-ota`     |
   | WeMos D1 Mini Pro             | `d1_mini_pro`   | `d1_mini_pro-ota` |
   | NodeMCU v2                    | `nodemcuv2`     | `nodemcuv2-ota`   |
   | ESP32 DevKit                  | `esp32dev`      | `esp32dev-ota`    |
   | ESP32-C3 DevKitM-1            | `esp32-c3-ard`  | none              |

3. Run **PlatformIO: Upload and Monitor**. From a terminal, the same thing is `pio run -e huzzah -t upload -t monitor`.
4. Watch the serial monitor (115200 baud). The device joins Wi-Fi, connects to the broker, syncs its clock over NTP and publishes Home Assistant discovery. The entities then appear under **Settings > Devices & services > MQTT**.

## 3. Take the first reading

Readings are scheduled (10:00 UTC, Monday to Friday, by default), so you do not have to wait for the schedule. In Home Assistant, open the new device and press **Request Reading Now**, or publish `update` to `everblu/cyble/<serial>/trigger_force`.

A successful read fills in the volume, battery, counter and signal sensors. If an attempt fails, the device tries again after 5 seconds, up to `MAX_RETRIES` attempts (default 5). After that it enters a one-hour cooldown: a scheduled read that falls inside the cooldown is taken when it ends, and **Request Reading Now** ignores the cooldown. See [troubleshooting](TROUBLESHOOTING.md) if reads keep failing.

The CC1101 corrects small frequency errors by itself during each reading, about 14.5 kHz either way. The filter it listens through is 58 kHz wide. Run a **Frequency Scan** only if reads keep failing with a good signal. See [frequency](#frequency).

## 4. Later updates over Wi-Fi (OTA)

1. In `platformio.ini`, set `upload_port` in your board's `-ota` environment to the device's IP address. The IP is printed at boot and published to `everblu/cyble/<serial>/wifi_ip`.
2. Select the `-ota` environment and run **Upload**.

The `-ota` environments also point the monitor at `socket://<ip>:23`. That only works with the [Wi-Fi serial monitor](WIFI_SERIAL_MONITOR.md) enabled (`WIFI_SERIAL_MONITOR_ENABLED 1`). It is off by default because it exposes all log output, including credentials, to your network.

## Configuration reference

All settings go in `include/private.h`. "Example value" is what `private.example.h` ships with. Where a setting is missing from your file, the firmware falls back to the value in the last column.

### Defaults that differ

Two settings behave differently depending on where the value comes from. The example file's values are the ones most MQTT users run with. The boot scan is off everywhere since v3.8.0. Before that, a `private.h` without the `AUTO_SCAN_ENABLED` line got it.

| What it does | MQTT `private.example.h` | MQTT, line removed | ESPHome default |
| --- | --- | --- | --- |
| Auto-align the read time to the middle of the wake window, not its start | `AUTO_ALIGN_USE_MIDPOINT 0` (start) | middle | `auto_align_midpoint: true` (middle) |
| One scan after a read fails every retry | `AUTO_SCAN_ON_FAILURE_ENABLED 0` (off) | off | `auto_scan_on_failure: true` (on) |

To make the MQTT build behave like ESPHome, set `AUTO_ALIGN_USE_MIDPOINT 1` and `AUTO_SCAN_ON_FAILURE_ENABLED 1`. The example file leaves the failure scan off because a scan keeps the radio busy for several minutes: reads and most buttons are refused until it ends.

### Network and MQTT

| Setting                             | Example value     | If omitted | Purpose                                                                                                                                                           |
| ----------------------------------- | ----------------- | ---------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `SECRET_WIFI_SSID`                  | -                 | required   | Wi-Fi network name.                                                                                                                                               |
| `SECRET_WIFI_PASSWORD`              | -                 | required   | Wi-Fi password.                                                                                                                                                   |
| `ENABLE_WIFI_PHY_MODE_11G`          | `0`               | `0`        | `1` forces 802.11g.                                                                                                                                               |
| `SECRET_MQTT_SERVER`                | -                 | required   | Broker IP or host name.                                                                                                                                           |
| `SECRET_MQTT_CLIENT_ID`             | `"everbluMeters"` | required   | Client ID. The meter serial is appended, so `everbluMeters` becomes `everbluMeters-1234567` and several devices can share one broker.                             |
| `SECRET_MQTT_USERNAME` / `PASSWORD` | -                 | required   | Broker login. Set both to `NULL` (no quotation marks) if your broker has no login.                                                                                |
| `ENABLE_MQTT_DEBUGGING`             | `0`               | `0`        | `1` logs MQTT client activity.                                                                                                                                    |
| `ENABLE_HA_DISCOVERY`               | `1`               | `1`        | `0` stops publishing `homeassistant/...` discovery topics. Data and command topics still work. Retained discovery topics stay on the broker until you clear them. |
| `ENABLE_OPTIONAL_READS`             | `0`               | `0`        | `1` adds the [optional read-only commands](MQTT_TOPICS.md#optional-read-only-commands). Upgrades leave scheduled reads unchanged and do not require this setting. Costs about 1.2 KB of RAM on an ESP8266. |
| `ENABLE_METER_PREFIX_IN_ENTITY_IDS` | `1`               | `1`        | `0` drops the serial from topics and entity IDs. Single-meter setups only. See [METER_PREFIX_CONFIGURATION.md](METER_PREFIX_CONFIGURATION.md).                    |
| `WIFI_SERIAL_MONITOR_ENABLED`       | `0`               | `0`        | `1` serves the log over Telnet on port 23. See [WIFI_SERIAL_MONITOR.md](WIFI_SERIAL_MONITOR.md).                                                                  |

### Meter

| Setting              | Example value      | If omitted | Purpose                                              |
| -------------------- | ------------------ | ---------- | ---------------------------------------------------- |
| `METER_CODE`         | `"xx-xxxxxxx-xxx"` | required   | Code under the barcode, with dashes.                 |
| `METER_TYPE`         | `"water"`          | `"water"`  | `"water"` (litres) or `"gas"` (m³).                  |
| `GAS_VOLUME_DIVISOR` | commented out      | from meter | Gas only. Overrides the pulse value: index per m³.   |

### Schedule and time

| Setting                      | Example value     | If omitted        | Purpose                                                                                                |
| ---------------------------- | ----------------- | ----------------- | ------------------------------------------------------------------------------------------------------ |
| `SECRET_NTP_SERVER`          | `"pool.ntp.org"`  | required          | Time server.                                                                                           |
| `TIMEZONE_OFFSET_MINUTES`    | `0`               | `0`               | Your offset from UTC in minutes, for example `60` or `-300`. Fixed, so it does not follow summer time. |
| `DEFAULT_READING_SCHEDULE`   | `"Monday-Friday"` | `"Monday-Friday"` | `"Monday-Friday"`, `"Monday-Saturday"`, `"Monday-Sunday"`, or one day such as `"Wednesday"`.           |
| `DEFAULT_READING_HOUR_UTC`   | `10`              | `10`              | Daily read hour, in UTC.                                                                               |
| `DEFAULT_READING_MINUTE_UTC` | `0`               | `0`               | Daily read minute.                                                                                     |
| `AUTO_ALIGN_READING_TIME`    | `1`               | `1`               | Move the read time into the meter's wake window once it is known.                                      |
| `AUTO_ALIGN_USE_MIDPOINT`    | `0`               | `1`               | `0` aligns to the start of the wake window, `1` to its midpoint.                                       |
| `DISABLE_SCHEDULED_READINGS` | `0`               | `0`               | `1` turns off scheduled reads. **Request Reading Now** still works.                                    |

The firmware keeps its clock in UTC. The resolved read time is published to `everblu/cyble/<serial>/reading_time`, and the boot log prints the UTC time, your offset and the resulting local time.

The meter reports its wake window on its own clock, which is often out by minutes or hours. Auto-align corrects for that using the meter clock decoded from each reading, so the read lands inside the window in your local time. The corrected window is published as diagnostic sensors; see [Meter clock and the local wake window](MQTT_TOPICS.md#meter-clock-and-the-local-wake-window).

### Radio and frequency

| Setting                        | Example value | If omitted | Purpose                                                                                                                                                                       |
| ------------------------------ | ------------- | ---------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GDO0`                         | `5`           | required   | CC1101 GDO0 pin.                                                                                                                                                              |
| `GDO2`                         | `4`           | see notes  | CC1101 GDO2 pin. Either this or `DISABLE_GDO2_FIFO_MANAGEMENT` must be defined. See [HARDWARE.md](HARDWARE.md#gdo2).                                                          |
| `DISABLE_GDO2_FIFO_MANAGEMENT` | not defined   | -          | Define it to skip GDO2 and use SPI polling.                                                                                                                                   |
| `CC1101_CS`                    | commented out | see notes  | ESP32 only. Chip-select pin. If not set: GPIO 25 on the classic ESP32, the core's `SS` (GPIO 7) on the ESP32-C3. Set `5` to keep a board wired for v3.7.0 or earlier.         |
| `FREQUENCY`                    | commented out | `433.82`   | Base frequency in MHz. Leave it alone unless you have measured the meter.                                                                                                     |
| `AUTO_SCAN_ENABLED`            | `0`           | `0`        | `1` runs a Deep scan at boot when no calibration is stored. Before v3.8.0 the firmware used `1` when the line was missing.                                                    |
| `AUTO_SCAN_ON_FAILURE_ENABLED` | `0`           | `0`        | `1` runs one scan when a read sequence fails `MAX_RETRIES` times. Re-armed by the next good read or scheduled reading or, with scheduled readings disabled, each manual read. |
| `CLEAR_EEPROM_ON_BOOT`         | `0`           | `0`        | ESP8266 only. `1` erases the stored calibration at boot. Set it back to `0` after one boot. On ESP32 use **Reset Frequency Offset**.                                          |
| `ADAPTIVE_THRESHOLD`           | `1`           | `1`        | Has no effect. Adaptive FREQEST tracking is turned off (#179). Kept so existing `private.h` files still build.                                                                |
| `RX_ATTENUATION_DB`            | `0`           | `0`        | `6`, `12` or `18` reduces receiver gain when mounted very close to the meter.                                                                                                 |
| `WAKEUP_DURATION_MS`           | `2000`        | `2000`     | Wake-up burst before each request: `2000`, `2500` or `3000`. Try a longer one only if the meter never answers.                                                                |
| `TX_STOP_BITS`                 | `3`           | `3`        | Stop bits between the bytes of the request: `3` or `2`. Try `2` only if the meter never answers.                                                                              |
| `DEBUG_CC1101`                 | `0`           | `0`        | `1` logs verbose radio output and hex dumps.                                                                                                                                  |
| `MAX_RETRIES`                  | `5`           | `5`        | Attempts per read, 5 seconds apart, before the one-hour cooldown.                                                                                                             |

## Frequency

The meter transmits around 433.82 MHz, but cheap CC1101 modules have crystal errors that shift the actual frequency. The firmware handles this in two ways:

- **Frequency offset compensation** in the CC1101 absorbs small errors on every read. The frequency estimate is published after each good read but no longer changes the stored offset.
- **Scans** search for the meter when it cannot be heard at all:
  - **Frequency Scan** searches near the saved tuning first and widens if nothing answers.
  - **Deep Frequency Scan** starts with a coarse sweep across ±200 kHz.
  - **Stop Frequency Scan** cancels at the next transaction boundary and restores the previous tuning.

  Both scan types refine the window that answered and verify it before saving. Each step is a full radio transaction of a few seconds, so a scan can take several minutes. The `CC1101 State` entity shows `Frequency Scanning` until it ends. The progress text goes to the `status_message` topic, which has no Home Assistant entity.

The stored offset is kept in EEPROM (ESP8266) or Preferences (ESP32). Clear it with **Reset Frequency Offset** after replacing the CC1101 or changing the meter. On ESP8266 `CLEAR_EEPROM_ON_BOOT 1` for one boot does the same.

If you have an RTL-SDR, you can also measure the meter's frequency directly while it is answering a read, and set `FREQUENCY` to match. A saved offset is added on top of `FREQUENCY`, so clear it at the same time (**Reset Frequency Offset**, or on ESP8266 `CLEAR_EEPROM_ON_BOOT 1` for one boot). Never copy the `Tuned Frequency` value into `FREQUENCY` while an offset is saved: the offset would then count twice. The startup log prints the frequency in use, for example `Frequency (effective): 433.820000 MHz`.

In plain words: [Frequency calibration](getting-started/frequency.md). More detail: [FREQUENCY_CALIBRATION_SYSTEM.md](FREQUENCY_CALIBRATION_SYSTEM.md).
