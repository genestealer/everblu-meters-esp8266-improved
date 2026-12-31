# EverBlu Cyble meter reader for Home Assistant

[![ESP8266 build](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp8266.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp8266.yml)
[![ESP32 build](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp32.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/build-esp32.yml)
[![ESPHome component](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/esphome-external-component.yml/badge.svg?branch=main)](https://github.com/genestealer/everblu-meters-esp8266-improved/actions/workflows/esphome-external-component.yml)
[![codecov](https://codecov.io/gh/genestealer/everblu-meters-esp8266-improved/branch/main/graph/badge.svg)](https://codecov.io/gh/genestealer/everblu-meters-esp8266-improved)
[![Release](https://img.shields.io/github/v/release/genestealer/everblu-meters-esp8266-improved?sort=semver)](https://github.com/genestealer/everblu-meters-esp8266-improved/releases)
[![Licence: MIT](https://img.shields.io/badge/licence-MIT-yellow.svg)](LICENSE.md)
[![Project board](https://img.shields.io/badge/project-board-0f6fa3.svg)](https://github.com/users/genestealer/projects/1)

Read your Itron EverBlu Cyble water or gas meter by radio and see the readings in Home Assistant. You build a small device from two cheap boards: an ESP32 or ESP8266 Wi-Fi board and a CC1101 433 MHz radio. Once a day it asks the meter for its reading and passes it to Home Assistant, ready for the Energy dashboard.

**Documentation website:** the guides below are also at <https://genestealer.github.io/everblu-meters-esp8266-improved/>, with search.

![A finished device: an ESP board and a CC1101 radio module in a small case](docs/images/board2.jpg)

<!-- Photo needed: a finished device next to a meter, to show the size and where it sits. -->

<details>
<summary>Contents</summary>

<!-- START doctoc generated TOC please keep comment here to allow auto update -->
<!-- DON'T EDIT THIS SECTION, INSTEAD RE-RUN doctoc TO UPDATE -->
**Table of Contents**

- [What you get](#what-you-get)
- [Will it work with my meter?](#will-it-work-with-my-meter)
- [Which build should I choose?](#which-build-should-i-choose)
- [Before you start](#before-you-start)
- [Get started](#get-started)
- [Help](#help)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [Credits](#credits)
- [Licence](#licence)
- [Legal notice](#legal-notice)

<!-- END doctoc generated TOC please keep comment here to allow auto update -->

</details>

## What you get

- Total water use in litres, or gas in m³, for the Home Assistant Energy dashboard.
- How many months the meter's battery has left, the meter's wake hours and up to 13 months of history stored in the meter.
- Alarms the meter reports, such as leak and backflow.
- A daily reading on the days you choose, plus a button to read the meter whenever it is awake.
- A **Diagnostic Report** button that checks the wiring and the radio for you.
- Updates over Wi-Fi.

| ESPHome                                                      | MQTT                                                         |
| ------------------------------------------------------------ | ------------------------------------------------------------ |
| ![ESPHome device in Home Assistant](docs/images/esphome.jpg) | ![MQTT device in Home Assistant](docs/images/MQTT_HASS2.jpg) |

## Will it work with my meter?

It works with the **Itron EverBlu Cyble Enhanced** radio module, on water and gas meters. Some related Itron modules probably work too. The AnyQuest Cyble Basic often does not answer. Cyble 5 and wireless M-Bus modules use other radio systems.

Check your meter's label before you buy anything: [Will it work with my meter?](docs/getting-started/meters.md)

## Which build should I choose?

There are two ways to build the device. Both use the same radio code and give the same readings.

- **ESPHome (recommended for most Home Assistant users).** Home Assistant builds and installs the firmware for you from a short settings file.
- **MQTT.** You build the firmware yourself on your computer in VS Code with PlatformIO. It sends readings to an MQTT broker. Choose it if you are comfortable with those tools or do not use ESPHome.

Side by side: [ESPHome or MQTT?](docs/getting-started/choose.md)

## Before you start

**Check your meter first.** Make sure its radio module is supported before you buy anything: [Will it work with my meter?](docs/getting-started/meters.md)

> [!IMPORTANT]
> **The meter counts every reading.** Your water or gas company may compare that counter with its own records. Reading the meter daily pushes it higher. Most never notice. If yours asks, they can read the dial by eye instead, or you can make extra readings until the counter wraps from 255 to 0 and reaches the value they expect. Note the counter on the first day so you have it.

**Legal.** Only use this on a meter you are responsible for, at your own risk. In the UK, section 48 of the Wireless Telegraphy Act 2006 can make it an offence to intercept radio transmissions not intended for you. The meter's replies are addressed to the utility. See [LEGAL_NOTICE.md](docs/LEGAL_NOTICE.md) before you start.

## Get started

1. [Will it work with my meter?](docs/getting-started/meters.md) Check the module and write down its code.
2. [What to buy](docs/getting-started/parts.md)
3. [Wiring](docs/getting-started/wiring.md): ESP32 DevKit or Wemos D1 Mini.
4. Build and install it:
   - [Get started with ESPHome](docs/getting-started/esphome.md) (recommended), or
   - [Get started with MQTT](docs/getting-started/mqtt.md).
5. [When the meter answers](docs/getting-started/wake-hours.md): most meters only answer on weekdays during the day. Read this before your first test.

Then add the reading to the Energy dashboard: [Using the readings in Home Assistant](docs/HOME_ASSISTANT.md).

## Help

- [FAQ](docs/getting-started/faq.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md): press **Diagnostic Report** first and include its output in any question.
- [Frequency calibration in plain words](docs/getting-started/frequency.md), if the meter never answers.
- Questions and setup help: [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions). Bugs: [Issues](https://github.com/genestealer/everblu-meters-esp8266-improved/issues).
- What is planned and in progress: the [project board](https://github.com/users/genestealer/projects/1).

The repository name says `esp8266` for historical reasons. ESP8266, ESP32 and ESP32-C3 boards are all supported.

## Documentation

[docs/README.md](docs/README.md) lists every guide. The main references:

| Page | Contents |
| --- | --- |
| [ESPHOME/README.md](ESPHOME/README.md) | ESPHome options, sensors, buttons and several meters on one device |
| [Upgrading ESPHome](ESPHOME/docs/UPGRADING.md) | What to check when you update the ESPHome component |
| [MQTT_FIRMWARE.md](docs/MQTT_FIRMWARE.md) | Every MQTT setting, updates over Wi-Fi and frequency options |
| [MQTT_TOPICS.md](docs/MQTT_TOPICS.md) | MQTT topics, entities and the diagnostic report |
| [HARDWARE.md](docs/HARDWARE.md) | Pins for every board, CC1101 pinouts, placement |
| [HOME_ASSISTANT.md](docs/HOME_ASSISTANT.md) | Energy dashboard, utility meter helper, history, automations |
| [RADIAN read protocol](docs/protocol/RADIAN_READ_PROTOCOL.md) | How the meter is addressed and read |
| [CHANGELOG.md](CHANGELOG.md) | Changes in each release |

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
