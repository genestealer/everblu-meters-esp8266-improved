# Wiring

Eight wires join the radio (the CC1101 module) to the ESP board. This page shows the ESP32 DevKit first, then the Wemos D1 Mini.

Before you start:

- **Unplug the USB cable** while you connect wires.
- **3.3 V only.** Connect the radio's VCC to the board's 3V3 pin, never to 5V or VIN. 5 V damages the radio.
- **Go by the printed names**, not by the position of a pin. Boards of the same type can have their pins in a different order.

## What the wires do

| CC1101 pin | Job |
| --- | --- |
| VCC | Power (3.3 V) |
| GND | Ground (0 V) |
| SCK | Clock for the data link |
| MOSI | Data from the ESP to the radio |
| MISO | Data from the radio to the ESP |
| CSN | Tells the radio that the ESP is talking to it ("chip select") |
| GDO0 | Signal from the radio: a message is arriving |
| GDO2 | Signal from the radio: its memory buffer is filling or emptying |

SCK, MOSI, MISO and CSN together are the **SPI bus**, the standard four-wire link between a chip and the ESP. GDO0 and GDO2 are the radio's two signal lines. Both builds expect all eight wires.

### Pin names on CC1101 boards

Different makers print different names for the same pin:

| Name used here | Other names you may see |
| --- | --- |
| VCC | 3V3, 3.3V, VDD |
| GND | G, 0V |
| SCK | SCLK, CLK |
| MOSI | SI |
| MISO | SO, GDO1 |
| CSN | CS, SS, NSS |

Some boards have extra pins (a second VCC or GND, or an ANT pin for the antenna). You can leave the extra VCC and GND pins unconnected.

## ESP32 DevKit

<!-- Photo needed: a wired ESP32 DevKit and CC1101, taken from above so every pin label is readable. -->

```text
   CC1101 module                    ESP32 DevKit
  +---------------+               +----------------------+
  |  VCC          |---------------|  3V3   (not 5V/VIN)  |
  |  GND          |---------------|  GND                 |
  |  SCK          |---------------|  GPIO 18             |
  |  MISO         |---------------|  GPIO 19             |
  |  MOSI         |---------------|  GPIO 23             |
  |  CSN          |---------------|  GPIO 5    (MQTT)    |
  |               |       or -----|  GPIO 25   (ESPHome) |
  |  GDO0         |---------------|  GPIO 4              |
  |  GDO2         |---------------|  GPIO 27             |
  +---------------+               +----------------------+
```

| CC1101 | ESP32 DevKit | Printed on the board as |
| --- | --- | --- |
| VCC | 3V3 | 3V3 |
| GND | GND | GND |
| SCK | GPIO 18 | D18, G18, IO18 or 18 |
| MISO | GPIO 19 | D19, G19, IO19 or 19 |
| MOSI | GPIO 23 | D23, G23, IO23 or 23 |
| CSN | GPIO 5 for MQTT, GPIO 25 for ESPHome | D5 or D25 (and so on, as above) |
| GDO0 | GPIO 4 | D4 |
| GDO2 | GPIO 27 | D27 |

Why chip select differs: the MQTT firmware always uses GPIO 5, the ESP32's standard chip-select pin. That cannot be changed. GPIO 5 also works in ESPHome, but ESPHome warns about it when it checks your settings, because the ESP32 reads that pin while it starts up. So the ESPHome examples use GPIO 25. If you switch builds later, move that one wire.

For MQTT, the settings file needs the ESP32 pins for GDO0 and GDO2: `#define GDO0 4` and `#define GDO2 27`. The [MQTT guide](mqtt.md) shows where.

## Wemos D1 Mini

<!-- Photo needed: a wired Wemos D1 Mini and CC1101, taken from above so every pin label is readable. -->

```text
   CC1101 module                    Wemos D1 Mini
  +---------------+               +----------------------+
  |  VCC          |---------------|  3V3   (not 5V)      |
  |  GND          |---------------|  G                   |
  |  SCK          |---------------|  D5    (GPIO 14)     |
  |  MISO         |---------------|  D6    (GPIO 12)     |
  |  MOSI         |---------------|  D7    (GPIO 13)     |
  |  CSN          |---------------|  D8    (GPIO 15)     |
  |  GDO0         |---------------|  D1    (GPIO 5)      |
  |  GDO2         |---------------|  D2    (GPIO 4)      |
  +---------------+               +----------------------+
```

| CC1101 | Wemos D1 Mini | GPIO number |
| --- | --- | --- |
| VCC | 3V3 | |
| GND | G | |
| SCK | D5 | GPIO 14 |
| MISO | D6 | GPIO 12 |
| MOSI | D7 | GPIO 13 |
| CSN | D8 | GPIO 15 |
| GDO0 | D1 | GPIO 5 |
| GDO2 | D2 | GPIO 4 |

The D1 Mini's pins carry two numbers: the label printed on the board (D5) and the chip's GPIO number (GPIO 14). Settings files use the GPIO number. Both builds use the same pins on the D1 Mini. The MQTT settings file already has GDO0 and GDO2 set for it.

## Other boards

- **NodeMCU v2** and **Adafruit Feather HUZZAH ESP8266**: the same GPIO numbers as the D1 Mini. The HUZZAH prints them as `#14`, `#12` and so on.
- **ESP32-C3** and **Arduino Nano ESP32**: different pins. See the [hardware reference](../HARDWARE.md#esp32-c3-devkitm-1-esp32-c3-ard-mqtt) and the [Nano ESP32 example](../../ESPHOME/example-nano-esp32.yaml).

## Check your wiring

Before you plug in the USB cable, check each wire against the table once more. Look out for MISO and MOSI swapped or VCC on 5V instead of 3V3.

Once the firmware is running, the **Diagnostic Report** button checks the wiring for you. See [Troubleshooting](../TROUBLESHOOTING.md#radio-not-detected) if it reports a problem.

## Where to put it

Put the finished device **1 to 5 m from the meter**, with as few walls and as little metal between them as you can. Not closer than about 0.5 m: right next to the meter the signal is too strong and every reading fails. More detail: [placement](../HARDWARE.md#placement).
