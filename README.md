# EverBlu Cyble meter reader for Home Assistant

[![ESP8266 build](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp8266.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp8266.yml)
[![ESP32 build](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp32.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp32.yml)
[![ESPHome component](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/esphome-external-component.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/esphome-external-component.yml)
[![codecov](https://codecov.io/gh/genestealer/everblu-meters-esp8266-improved/branch/main/graph/badge.svg)](https://codecov.io/gh/genestealer/everblu-meters-esp8266-improved)
[![Release](https://img.shields.io/github/v/release/genestealer/everblu-meters-esp8266-improved?sort=semver)](https://github.com/genestealer/everblu-meters-esp8266-improved/releases)
[![Licence: MIT](https://img.shields.io/badge/licence-MIT-yellow.svg)](LICENSE.md)
[![Project board](https://img.shields.io/badge/project-board-0f6fa3.svg)](https://github.com/users/genestealer/projects/1)

Read Itron EverBlu Cyble Enhanced water and gas meters over 433 MHz with an ESP8266 or ESP32 and a CC1101 radio module, and get the readings into Home Assistant. Two ways to run it, built from the same radio and protocol code:

- an **ESPHome external component**, for people who already use ESPHome (no MQTT broker needed)
- **standalone firmware** built with PlatformIO, which publishes over MQTT with Home Assistant discovery

| ESPHome                                                      | MQTT                                                         |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| ![ESPHome device in Home Assistant](docs/images/esphome.jpg) | ![MQTT device in Home Assistant](docs/images/MQTT_HASS2.jpg) |

> [!NOTE]
> The repository name says `esp8266` for historical reasons. ESP8266, ESP32 and ESP32-C3 are all supported and built in CI.

To see what is planned, in progress and recently done, look at the [project board](https://github.com/users/genestealer/projects/1).

<details>
<summary>Contents</summary>

<!-- START doctoc generated TOC please keep comment here to allow auto update -->
<!-- DON'T EDIT THIS SECTION, INSTEAD RE-RUN doctoc TO UPDATE -->
**Table of Contents**

- [What you get](#what-you-get)
- [Before you start](#before-you-start)
- [Getting started](#getting-started)
  - [1. Identify your meter](#1-identify-your-meter)
  - [2. Get the hardware](#2-get-the-hardware)
  - [3. Wire the CC1101](#3-wire-the-cc1101)
  - [4. Choose ESPHome or MQTT](#4-choose-esphome-or-mqtt)
  - [5a. Install with ESPHome](#5a-install-with-esphome)
  - [5b. Install the standalone MQTT firmware](#5b-install-the-standalone-mqtt-firmware)
  - [6. Take the first reading](#6-take-the-first-reading)
  - [7. Use the readings in Home Assistant](#7-use-the-readings-in-home-assistant)
- [Troubleshooting](#troubleshooting)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [Credits](#credits)
- [Licence](#licence)
- [Legal notice](#legal-notice)

<!-- END doctoc generated TOC please keep comment here to allow auto update -->

</details>

## What you get

- Total water use in litres, or gas in m³, ready for the Home Assistant Energy dashboard.
- Battery life left (in months), the meter's read counter, its internal clock and the hours its radio is awake.
- Up to 13 months of monthly history stored in the meter.
- Signal diagnostics (RSSI, LQI, frequency offset) and a **Diagnostic Report** button that checks the wiring and radio in one go.
- A daily read on the days you choose, moved automatically into the meter's wake window.
- CRC-16/KERMIT and plausibility checks on every frame, so corrupt readings are dropped before they reach Home Assistant. See [how frames are validated](docs/FRAME_VALIDATION.md).
- Frequency tracking that corrects for CC1101 crystal drift, with scan buttons for when the meter cannot be found.
- Over-the-air updates.

## Before you start

**Supported meters.** Developed and tested on the [Itron EverBlu Cyble Enhanced](https://multipartirtaanugra.com/wp-content/uploads/2020/09/09.-Cyble-RF.pdf) (RADIAN protocol, 433 MHz), on both water and gas meters. Seen working on modules from 2014 and 2020; modules from 2011 onwards should behave the same. Older modules are untested: the official handheld sends them an extra acknowledgement after the data frame that this firmware does not (see the [protocol description](docs/protocol/RADIAN_READ_PROTOCOL.md#3-radio-layer-summary)). Going by the regulatory paperwork, the AnyQuest Cyble Enhanced, EverBlu Cyble and AnyQuest Cyble Basic probably work too, but nobody has confirmed it yet. If you try one, please report back in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions).

![Itron EverBlu Cyble Enhanced](docs/images/meter.jpg)

> [!IMPORTANT]
> **The meter counts every read.** When your utility reads the meter wirelessly, its equipment may expect that counter to match its own records, and reading the meter daily pushes it higher. Most utilities never notice. If yours queries it, they can read the mechanical register by eye instead, or you can make extra reads until the counter wraps (it goes from 255 to 0) to the value they expect. Note your counter value on the first day so you have it.

**Legal.** Only use this on a meter you are responsible for, at your own risk. In the UK, section 48 of the Wireless Telegraphy Act 2006 can make it an offence to intercept radio transmissions not intended for you, and the meter's transmissions are addressed to the utility. See [LEGAL_NOTICE.md](docs/LEGAL_NOTICE.md) before you start.

## Getting started

The whole process, from meter label to Energy dashboard:

```mermaid
flowchart TD
    A["1. Find the code under the barcode on the meter"] --> B["2. Get an ESP8266 or ESP32 and a 433 MHz CC1101"]
    B --> C["3. Wire the CC1101, including GDO0 and GDO2"]
    C --> D{"4. Already using ESPHome?"}
    D -- Yes --> E["5a. Add the everblu_meter component to your YAML"]
    D -- No --> F["5b. Fill in private.h and flash with PlatformIO"]
    E --> G["6. Put the device 1-5 m from the meter and request a reading during working hours"]
    F --> G
    G --> H{"Reading arrived?"}
    H -- Yes --> I["7. Add the volume sensor to the Energy dashboard"]
    H -- No --> J["Press Diagnostic Report and see Troubleshooting"]
    J --> G
```

### 1. Identify your meter

Find the code printed **under the barcode** on the meter's label. You need it to address the meter.

![Cyble meter label](docs/images/meter_label.jpg)

- The format is `YY-SSSSSSS-NNN`, for example `23-1875247-234`: two-digit year, serial number, then an optional suffix.
- Keep the dashes when you enter it. The suffix can be left off.
- Do not use the four-digit date printed below the barcode.

Also note whether it is a water or a gas meter.

### 2. Get the hardware

- An ESP8266 or ESP32 board. Ready-made configurations exist for the Wemos D1 Mini, D1 Mini Pro, Adafruit Feather HUZZAH ESP8266, NodeMCU v2, ESP32 DevKit, ESP32-C3 DevKitM-1 and (with ESPHome) Arduino Nano ESP32.
- A CC1101 module for **433 MHz**.
- Jumper wires and a USB cable.

### 3. Wire the CC1101

The CC1101 runs on **3.3V only**; 5V will damage it. Wire it to the board's hardware SPI pins plus two interrupt pins:

| CC1101 | Wemos D1 Mini   | Feather HUZZAH | ESP32 DevKit                     |
| ------ | --------------- | -------------- | -------------------------------- |
| VCC    | 3V3             | 3V             | 3V3                              |
| GND    | G               | GND            | GND                              |
| SCK    | D5 (GPIO 14)    | #14            | GPIO 18                          |
| MISO   | D6 (GPIO 12)    | #12            | GPIO 19                          |
| MOSI   | D7 (GPIO 13)    | #13            | GPIO 23                          |
| CSN    | D8 (GPIO 15)    | #15            | GPIO 5 (MQTT), GPIO 25 (ESPHome) |
| GDO0   | D1 (GPIO 5)     | #5             | GPIO 4                           |
| GDO2   | D2 (GPIO 4)     | #4             | GPIO 27                          |

GDO2 has been required since v3.0.0. If you cannot wire it, you have to opt out explicitly in the configuration. [docs/HARDWARE.md](docs/HARDWARE.md) has the full pin reference, module pinouts, boot-pin cautions for the HUZZAH and ESP32, and placement advice.

### 4. Choose ESPHome or MQTT

|                    | ESPHome component                                         | Standalone MQTT firmware                             |
| ------------------ | --------------------------------------------------------- | ---------------------------------------------------- |
| Connects to HA via | ESPHome native API                                        | An MQTT broker, with Home Assistant discovery        |
| Configured in      | Your device YAML                                          | `include/private.h`                                  |
| Built with         | ESPHome 2026.1.0 or later                                 | PlatformIO in VS Code                                |
| Meters per device  | One or more ([example](ESPHOME/example-multi-meter.yaml)) | One                                                  |
| Choose it if       | You already run ESPHome                                   | You already use MQTT, or want to change the firmware |

Both give the same sensors and use the same radio code. You can switch later; see [moving history to a new sensor](docs/HOME_ASSISTANT.md#moving-history-to-a-new-sensor).

### 5a. Install with ESPHome

Add the component to a device configuration. This minimal example is for an ESP8266 wired as above:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/genestealer/everblu-meters-esp8266-improved
      ref: main
      path: ESPHOME-release
    components: [everblu_meter]
    refresh: 1d

time:
  - platform: homeassistant
    id: ha_time

spi:
  id: main_bus
  clk_pin: GPIO14
  mosi_pin: GPIO13
  miso_pin: GPIO12

everblu_meter:
  spi_id: main_bus
  cs_pin: GPIO15
  gdo0_pin: GPIO5
  gdo2_pin: GPIO4
  meter_code: "23-1875247-234"   # your code from step 1
  meter_type: water              # or gas
  time_id: ha_time
  volume:
    name: "Water volume"
  request_reading_button:
    name: "Read meter now"
  diagnostic_report_button:
    name: "Diagnostic report"
```

On ESP32, use `framework: type: arduino` (ESP-IDF is not supported) and change the SPI pins to GPIO 18/23/19. Complete configurations: [water](ESPHOME/example-water-meter.yaml), [gas](ESPHOME/example-gas-meter-minimal.yaml), [advanced](ESPHOME/example-advanced.yaml), [several meters](ESPHOME/example-multi-meter.yaml), [Nano ESP32](ESPHOME/example-nano-esp32.yaml).

All options and sensors are listed in [ESPHOME/README.md](ESPHOME/README.md), and [the ESPHome integration guide](ESPHOME/docs/ESPHOME_INTEGRATION_GUIDE.md) goes through the install step by step.

### 5b. Install the standalone MQTT firmware

1. Install [VS Code](https://code.visualstudio.com/) with the [PlatformIO extension](https://platformio.org/install/ide?install=vscode), and clone this repository.
2. Copy `include/private.example.h` to `include/private.h` and fill in:
   - Wi-Fi: `SECRET_WIFI_SSID`, `SECRET_WIFI_PASSWORD`
   - MQTT: `SECRET_MQTT_SERVER`, plus `SECRET_MQTT_USERNAME` and `SECRET_MQTT_PASSWORD` if your broker needs them
   - Meter: `METER_CODE` (from step 1) and `METER_TYPE` (`"water"` or `"gas"`)
   - Pins: `GDO0` and `GDO2`, if you did not use the defaults
3. Pick your board's environment in the PlatformIO status bar (`huzzah`, `d1_mini`, `d1_mini_pro`, `nodemcuv2`, `esp32dev` or `esp32-c3-ard`).
4. Run **PlatformIO: Upload and Monitor**.

The device appears in Home Assistant under **Settings > Devices & services > MQTT**. Every setting, OTA updates and frequency options are covered in [docs/MQTT_FIRMWARE.md](docs/MQTT_FIRMWARE.md), and the topics in [docs/MQTT_TOPICS.md](docs/MQTT_TOPICS.md).

### 6. Take the first reading

1. Put the device **1 to 5 m from the meter**. Much further and the signal is weak. Right next to it (under about 0.5 m), the receiver overloads.
2. Wait for working hours. Many meters only answer between about 08:00 and 16:00, Monday to Friday, to save battery.
3. Press **Request Reading Now** (MQTT) or your `request_reading_button` (ESPHome) and watch the log. A read takes a few seconds; failed attempts are retried automatically.

A good reading fills in the volume, battery, counter and signal sensors, with RSSI typically between -60 and -85 dBm. Check the volume against the meter's register.

There is normally no need to scan for the frequency. The CC1101 locks on at the default 433.82 MHz in most cases. If reads fail, press **Diagnostic Report** and go to [troubleshooting](#troubleshooting).

### 7. Use the readings in Home Assistant

From now on the meter is read once a day: at 10:00 UTC, Monday to Friday, by default. Once the meter's wake window is known, the read moves into it. You can change the days and time; see the [MQTT configuration](docs/MQTT_FIRMWARE.md#schedule-and-time) or [ESPHome configuration](ESPHOME/README.md#schedule-options).

- Add the volume sensor to the **Energy dashboard** as a water or gas source.
- Create a **Utility Meter helper** on top of it, so dashboards survive a switch between MQTT and ESPHome or a hardware change.
- Use the monthly history and the failed-read counters in your own automations.

Steps and examples: [docs/HOME_ASSISTANT.md](docs/HOME_ASSISTANT.md).

## Troubleshooting

Press **Diagnostic Report** first. It shows the pins, an SPI self-test and key radio registers, which separates wiring faults from radio problems. Include its output in any issue.

| Symptom                                                   | Usual fix                                                                             |
| --------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Radio State `unavailable`                                 | Check power (3.3V) and the SPI wiring.                                                |
| "No ACK frame received" / "No data frame received"        | Check `METER_CODE`, try during working hours, move closer, then try a Frequency Scan. |
| Every frame fails CRC, RSSI above -50 dBm                 | Too close to the meter. Move it 1-2 m away, or set RX attenuation.                    |
| Volume is 0, tiny or jumps around                         | Turn on `DEBUG_CC1101` / `debug_cc1101` and follow the corrupted readings guide.      |
| Gas reading out by a factor of 10 or 100                  | Adjust the gas volume divisor.                                                        |
| Build or validation error mentioning GDO2                 | Configure `GDO2` / `gdo2_pin`, or opt out.                                            |

Details for each: [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).

## Documentation

| Page                                                                         | Contents                                                       |
| ---------------------------------------------------------------------------- | -------------------------------------------------------------- |
| [docs/README.md](docs/README.md)                                             | Index of every guide, the reference datasheets and the archive |
| [ESPHOME/README.md](ESPHOME/README.md)                                       | ESPHome options, sensors, buttons and several-meter setups     |
| [ESPHome integration guide](ESPHOME/docs/ESPHOME_INTEGRATION_GUIDE.md)       | ESPHome installation, step by step                             |
| [MQTT_FIRMWARE.md](docs/MQTT_FIRMWARE.md)                                    | Standalone firmware: build, flash, OTA, every setting          |
| [MQTT_TOPICS.md](docs/MQTT_TOPICS.md)                                        | MQTT topics, command topics and the diagnostic report          |
| [HARDWARE.md](docs/HARDWARE.md)                                              | Wiring for each board, CC1101 pinouts, placement               |
| [HOME_ASSISTANT.md](docs/HOME_ASSISTANT.md)                                  | Energy dashboard, utility meter helper, history, automations   |
| [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)                                | Common failures and fixes                                      |
| [GAS_METER_CONFIGURATION.md](docs/GAS_METER_CONFIGURATION.md)                | Gas units and the volume divisor                               |
| [HISTORICAL_DATA.md](docs/HISTORICAL_DATA.md)                                | Format of the 13-month history                                 |
| [FRAME_VALIDATION.md](docs/FRAME_VALIDATION.md)                              | How each radio frame is checked before publishing              |
| [FREQUENCY_CALIBRATION_SYSTEM.md](docs/FREQUENCY_CALIBRATION_SYSTEM.md)      | Frequency scans and calibration                                |
| [WIFI_SERIAL_MONITOR.md](docs/WIFI_SERIAL_MONITOR.md)                        | Reading the log over the network                               |
| [LEGAL_NOTICE.md](docs/LEGAL_NOTICE.md)                                      | Radio licensing and interception law (UK/EU)                   |
| [CHANGELOG.md](CHANGELOG.md)                                                 | Changes in each release                                        |

## Contributing

Bug reports, meter compatibility reports and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) first. In short:

- Run `./scripts/run-tests.ps1 -Build` before opening a PR. The host tests, ESPHome config tests and both firmware builds run without hardware.
- Change the ESPHome component in `ESPHOME/components/everblu_meter/`, never in `ESPHOME-release/`, which is generated by `ESPHOME/prepare-component-release.ps1` (or `.sh`).
- Code must keep building for ESP8266 as well as ESP32.

## Credits

This project builds on reverse engineering of the RADIAN protocol by:

- La Maison Simon, whose wiki first documented it. The site is offline; an [archived copy](docs/datasheets/maison-simon/SOURCE.md) is kept in this repository.
- [@neutrinus](https://github.com/neutrinus), who published the code as [everblu-meters](https://github.com/neutrinus/everblu-meters).
- [@psykokwak](https://github.com/psykokwak-com), whose [ESP8266 port](https://github.com/psykokwak-com/everblu-meters-esp8266) this repository was forked from.

Those earlier projects have no open-source licence. If you reuse code that came from them, check their repositories for any stated conditions.

## Licence

[MIT](LICENSE.md) for this project's own code. [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists what it does not cover, including the radian_trx-derived parts of `src/core/`. See [Credits](#credits) for the earlier projects this one builds on, which have no licence of their own.

## Legal notice

The 433 MHz ISM band is licence-exempt in the UK and EU for low-power use (under 10 mW, ETSI EN 300 220). Most EverBlu Cyble Enhanced meters transmit unencrypted RADIAN data, which is what makes this project possible. That does not make it legal everywhere to receive it: see [Before you start](#before-you-start) and [LEGAL_NOTICE.md](docs/LEGAL_NOTICE.md). This project is for personal use on your own property. Never use it on meters you are not responsible for.
