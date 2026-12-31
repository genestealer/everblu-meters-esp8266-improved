# ESPHome or MQTT?

There are two ways to build the device. Both use the same radio code and give the same readings in Home Assistant. They differ in how you set them up.

## The short answer

- **You use Home Assistant: choose ESPHome.** Home Assistant builds and installs the firmware for you. You type your settings into a short text file in the ESPHome Device Builder, which runs inside Home Assistant. [Get started with ESPHome](esphome.md).
- **You do not use ESPHome, or you are happy with VS Code: choose MQTT.** You build the firmware yourself on your computer and the device sends readings to an MQTT broker. Home Assistant picks them up from the broker on its own. Other home automation systems that read MQTT can use them too. [Get started with MQTT](mqtt.md).

## Side by side

| | ESPHome | MQTT |
| --- | --- | --- |
| You need | Home Assistant with the ESPHome Device Builder app | An MQTT broker (in Home Assistant, the Mosquitto broker app) |
| Where you build it | In Home Assistant | On your computer, in VS Code with the PlatformIO extension |
| Where your settings go | A YAML file in the Device Builder | A C header file, `include/private.h` |
| Updates over Wi-Fi | From the Device Builder: Install, then Wirelessly | Set the device's IP address in `platformio.ini` once, then upload |
| Meters per device | One or more | One |
| Ready-made firmware to download | No: Home Assistant builds it | No: you build it |

Terms used above:

- **ESPHome** is a system for making firmware for ESP boards from a short settings file.
- **MQTT** is a simple message system. A **broker** is the program that passes the messages between devices.
- **Firmware** is the program that runs on the ESP board.

## Can I change my mind later?

Yes. Your history in Home Assistant can move to the new sensor: see [moving history to a new sensor](../HOME_ASSISTANT.md#moving-history-to-a-new-sensor).

On an ESP8266 board (such as the Wemos D1 Mini) both builds use the same pins. On an ESP32 DevKit one wire differs: the radio's chip select (CSN) goes to GPIO 5 for MQTT and to GPIO 25 in the ESPHome examples. See [Wiring](wiring.md).
