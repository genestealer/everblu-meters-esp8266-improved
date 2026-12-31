# Documentation

Start here. Pages are grouped by what you want to do. New to the project? Begin with the first section.

## Get started

These pages are written for beginners and cover both builds.

| Page | Contents |
| --- | --- |
| [Will it work with my meter?](getting-started/meters.md) | Supported meter modules and where to find the meter code |
| [ESPHome or MQTT?](getting-started/choose.md) | Which build to choose |
| [What to buy](getting-started/parts.md) | Parts list, CC1101 modules and antennas |
| [Wiring](getting-started/wiring.md) | Diagrams for the ESP32 DevKit and the Wemos D1 Mini |
| [Get started with ESPHome](getting-started/esphome.md) | Step by step, with the ESPHome Device Builder in Home Assistant |
| [Get started with MQTT](getting-started/mqtt.md) | Step by step, with VS Code and PlatformIO |
| [When the meter answers](getting-started/wake-hours.md) | Wake hours, the daily reading, UTC and the time zone setting |
| [Frequency calibration in plain words](getting-started/frequency.md) | When to scan and what not to change |
| [FAQ](getting-started/faq.md) | Short answers to common questions |

## Set up and use

| Page | Contents |
| --- | --- |
| [HARDWARE.md](HARDWARE.md) | Pin reference for every board, CC1101 pinouts, placement |
| [ESPHome README](../ESPHOME/README.md) | ESPHome options, sensors, buttons and several-meter setups |
| [Upgrading the ESPHome component](../ESPHOME/docs/UPGRADING.md) | What to check when you update the ESPHome component |
| [ESPHome and Home Assistant](../ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md) | Using the ESPHome sensors and history in Home Assistant |
| [MQTT_FIRMWARE.md](MQTT_FIRMWARE.md) | Standalone firmware reference: build, flash, OTA, every setting |
| [MQTT_TOPICS.md](MQTT_TOPICS.md) | MQTT topics, command topics and the diagnostic report |
| [METER_PREFIX_CONFIGURATION.md](METER_PREFIX_CONFIGURATION.md) | Optional meter serial prefix in MQTT and Home Assistant entity names |
| [GAS_METER_CONFIGURATION.md](GAS_METER_CONFIGURATION.md) | Gas units and the volume divisor |
| [HOME_ASSISTANT.md](HOME_ASSISTANT.md) | Energy dashboard, utility meter helper, history, automations |
| [WIFI_SERIAL_MONITOR.md](WIFI_SERIAL_MONITOR.md) | Reading the log over the network |
| [LEGAL_NOTICE.md](LEGAL_NOTICE.md) | Radio licensing and interception law (UK/EU) |

## Fix a problem

| Page | Contents |
| --- | --- |
| [TROUBLESHOOTING.md](TROUBLESHOOTING.md) | Common failures and fixes |
| [SPI_RELIABILITY_GUIDE.md](SPI_RELIABILITY_GUIDE.md) | Why some ESP8266 boards corrupted SPI data (issue #20) and the fixes |
| [GDO2_FIFO_MANAGEMENT.md](GDO2_FIFO_MANAGEMENT.md) | GDO2 as the CC1101 FIFO threshold signal |

## How it works

| Page | Contents |
| --- | --- |
| [RADIAN read protocol](protocol/RADIAN_READ_PROTOCOL.md) | Addressing, read commands, frame layouts and field meanings |
| [Firmware differences](protocol/FIRMWARE_DIFFERENCES.md) | Where the firmware differs from the read protocol and which issue plans each fix |
| [FRAME_VALIDATION.md](FRAME_VALIDATION.md) | How each radio frame is checked before publishing |
| [HISTORICAL_DATA.md](HISTORICAL_DATA.md) | Format of the 13-month history |
| [FREQUENCY_CALIBRATION_SYSTEM.md](FREQUENCY_CALIBRATION_SYSTEM.md) | Frequency scans and calibration |
| [LOGGING_SYSTEM.md](LOGGING_SYSTEM.md) | The shared logging layer for MQTT and ESPHome builds |
| [API_DOCUMENTATION.md](API_DOCUMENTATION.md) | Functions and types in `src/` |

## Develop and test

| Page | Contents |
| --- | --- |
| [Contributing](../CONTRIBUTING.md) | How to set up, test and open a pull request |
| [ESPHome developer guide](../ESPHOME/docs/DEVELOPER_GUIDE.md) | Architecture of the ESPHome component |
| [ESPHome build notes](../ESPHOME/docs/ESPHOME_BUILD_NOTES.md) | Preparing the ESPHome release component |
| [ESPHOME_TESTING_CHECKLIST.md](ESPHOME_TESTING_CHECKLIST.md) | Checks that the ESPHome integration works across different setups |
| [METER_CAPTURE_AND_CI_TESTING.md](METER_CAPTURE_AND_CI_TESTING.md) | Capturing meter frames and replaying them in CI |
| [Host tests](../test/README.md) | The PlatformIO native unit tests |

## Reference material

[datasheets/](datasheets/README.md) holds the CC1101 datasheet, Itron product sheets, the Radian Association's old web pages and the La Maison Simon wiki, each with a Markdown copy beside the original.

## Research

[research/](../research/README.md) holds notes on how the meters and the RADIAN radio protocol work, with a source for every statement.

## Archive

[archive/](archive/README.md) keeps old reviews, reports and superseded guides as a record. They do not describe the current code.
