# Hardware and wiring

The full pin reference for wiring a CC1101 433 MHz transceiver to an ESP8266 or ESP32. The pin assignments apply to both the standalone MQTT firmware and the ESPHome component. Building your first device? Start with [What to buy](getting-started/parts.md) and [Wiring](getting-started/wiring.md), which have step-by-step diagrams for the ESP32 DevKit and the Wemos D1 Mini.

![ESP8266 with CC1101](images/board2.jpg)

## Parts

- An ESP8266 or ESP32 board. Ready-made PlatformIO environments exist for the Adafruit Feather HUZZAH ESP8266, WeMos D1 Mini, D1 Mini Pro, NodeMCU v2, ESP32 DevKit and ESP32-C3 DevKitM-1. ESPHome users can use any board ESPHome supports with the Arduino framework (there is a [Nano ESP32 example](../ESPHOME/example-nano-esp32.yaml)).
- A CC1101 module for **433 MHz**. The 868 MHz and 915 MHz versions have their antenna matching tuned for other bands.
- Eight jumper wires and a USB cable.

## Pin assignments

The CC1101 connects to the board's hardware SPI bus, plus two interrupt lines (GDO0 and GDO2).

<!-- markdownlint-disable MD060 -->
| CC1101 pin | Function       | ESP8266 GPIO | Wemos D1 Mini | HUZZAH ESP8266 | ESP32 DevKit | Notes                                                       |
| ---------- | -------------- | ------------ | ------------- | -------------- | ------------ | ----------------------------------------------------------- |
| VCC        | Power          | 3.3V         | 3V3           | 3V             | 3V3          | 3.3V only. 5V damages the module.                           |
| GND        | Ground         | GND          | G             | GND            | GND          |                                                             |
| SCK        | SPI clock      | GPIO 14      | D5            | #14            | GPIO 18      |                                                             |
| MISO       | SPI data in    | GPIO 12      | D6            | #12            | GPIO 19      | Labelled GDO1 on some modules.                              |
| MOSI       | SPI data out   | GPIO 13      | D7            | #13            | GPIO 23      |                                                             |
| CSN        | Chip select    | GPIO 15      | D8            | #15            | GPIO 25      | Both builds. GPIO 25 avoids the GPIO 5 strapping pin. MQTT: `CC1101_CS` overrides it on ESP32. |
| GDO0       | Data ready     | GPIO 5       | D1            | #5             | GPIO 4       | Set with `GDO0` (MQTT) or `gdo0_pin` (ESPHome).             |
| GDO2       | FIFO threshold | GPIO 4       | D2            | #4             | GPIO 27      | Required by default since v3.0.0. See [GDO2](#gdo2) below. |
<!-- markdownlint-enable MD060 -->

GDO0 and GDO2 can go on any free GPIO that is not one of the SPI pins. If you move them, update `GDO0`/`GDO2` in `include/private.h` or `gdo0_pin`/`gdo2_pin` in your ESPHome YAML.

### GDO2

Since v3.0.0 the driver uses GDO2 for hardware-assisted FIFO management. During transmit it prevents `TXFIFO_UNDERFLOW`, and during receive it avoids needless SPI reads. You must do one of the following, or the MQTT firmware will not compile and the ESPHome config will not validate:

- Wire GDO2 to a free GPIO and set `#define GDO2 <pin>` (MQTT) or `gdo2_pin:` (ESPHome).
- Opt out and keep the older SPI polling: define `DISABLE_GDO2_FIFO_MANAGEMENT` (MQTT) or set `disable_gdo2_fifo_management: true` (ESPHome).

The pin is configured with an internal pull-up, so a disconnected GDO2 reads HIGH. On ESP8266 every GPIO except GPIO 16 has a pull-up. Two checks catch a wiring fault:

- **At start-up** the firmware checks once that GDO2 reads LOW with the CC1101's transmit buffer empty and HIGH once it is filled (nothing is transmitted). If not, the log shows `GDO2 self-test FAILED (empty read=..., filled read=...; expected LOW then HIGH) - check GDO2 wiring/pin`. Reads may fail until it is fixed.
- **During a read**, if GDO2 stays HIGH for 500 ms the log shows `GDO2 still HIGH after 500ms ... - check GDO2 wiring/pin or set the opt-out`. During a frequency scan this line is not logged, but the fault is still counted.

Both add one to the GDO2 fault count: the `gdo2_timeouts` sensor in ESPHome and the `GDO2 fault count` line of the Diagnostic Report in both builds. To fix either, check that GDO2 is wired to the pin you set, or use the opt-out above. The design notes from when GDO2 support was added are [archived](archive/GDO2_FIFO_MANAGEMENT.md).

## Board quick references

### Wemos D1 Mini

```text
CC1101 → Wemos D1 Mini
VCC    → 3V3
GND    → G
SCK    → D5 (GPIO 14)
MISO   → D6 (GPIO 12)
MOSI   → D7 (GPIO 13)
CSN    → D8 (GPIO 15)
GDO0   → D1 (GPIO 5)
GDO2   → D2 (GPIO 4)
```

### Adafruit Feather HUZZAH ESP8266

```text
CC1101 → HUZZAH ESP8266
VCC    → 3V
GND    → GND
SCK    → #14 (silkscreen "SCK / #14")
MISO   → #12 (silkscreen "MISO / #12")
MOSI   → #13 (silkscreen "MOSI / #13")
CSN    → #15 (silkscreen "SS / #15")
GDO0   → #5
GDO2   → #4
```

The HUZZAH silkscreen shows both the function and the GPIO number (for example "SCK / #14"), so either works as a reference.

Boot-strap pins on the HUZZAH:

- **GPIO 0** has the red LED attached and is a boot-strap pin. Held LOW at reset, it puts the ESP8266 into the ROM bootloader. Do not wire GDO0 (or any CC1101 signal) to it. That is why GDO0 defaults to GPIO 5.
- **GPIO 15** (chip select here) must be LOW at boot. The board has the right pull-down; do not force it HIGH during reset.
- **GPIO 2** should be HIGH at boot. This project does not use it.

### ESP32 DevKit (esp32dev)

```text
CC1101 → ESP32 DevKit
VCC    → 3V3
GND    → GND
SCK    → GPIO 18
MISO   → GPIO 19
MOSI   → GPIO 23
CSN    → GPIO 25
GDO0   → GPIO 4
GDO2   → GPIO 27
```

- SCK, MISO and MOSI are the Arduino core's default hardware SPI pins and are used automatically by the MQTT firmware. In ESPHome, set them in the `spi:` block (the ESP8266 examples use GPIO 14/13/12, so change them).
- Both builds use GPIO 25 for chip select. GPIO 5, the Arduino core's `SS` pin, is a strapping pin: ESPHome warns about it when it validates the configuration.
- MQTT devices built for v3.7.0 or earlier have CSN on GPIO 5, because the MQTT firmware then used the core's `SS` pin. Since v3.8.0 it uses GPIO 25. Move the wire, or keep it and add `#define CC1101_CS 5` to `private.h` (ESP32 only). When the radio does not start on an ESP32 without `CC1101_CS`, the boot log and the Diagnostic Report say where CSN moved. So does the Last Error sensor until the next read attempt.
- In the MQTT firmware set `#define GDO0 4` and `#define GDO2 27` in `private.h`. The example file's values (5 and 4) are for ESP8266 boards.

### ESP32-C3 DevKitM-1 (esp32-c3-ard, MQTT)

The MQTT firmware uses the Arduino core's SPI pins for this board. `CC1101_CS` in `private.h` can move chip select:

```text
CC1101 → ESP32-C3 DevKitM-1
VCC    → 3V3
GND    → GND
SCK    → GPIO 4
MISO   → GPIO 5
MOSI   → GPIO 6
CSN    → GPIO 7
GDO0   → any free GPIO, set with GDO0
GDO2   → any free GPIO, set with GDO2
```

The example file's `GDO0 5` and `GDO2 4` clash with the SPI pins on this board, so change both to free GPIOs that are not 4 to 7. This layout has not been tested on hardware. The ESPHome CI configuration for this board (`.ci/esphome/everblu_meter/test.esp32-c3-ard.yaml`) uses other pins, which ESPHome lets you choose.

## CC1101 module pinout

Some modules have no pin labels. This is the pinout of one common board:

![CC1101 pinout diagram](images/cc1101-mapping.png)

![CC1101 example](images/cc1101.jpg)

## Placement

- Keep the radio roughly 1 to 5 m from the meter. Further away, weak signal and interference cause "No ACK frame received" or "No data frame received" failures.
- Do not put it right next to the meter. Closer than about 0.5 m, the CC1101 front end saturates and every frame fails its checksum even though RSSI looks excellent. See [near-field saturation](TROUBLESHOOTING.md#reads-fail-with-a-very-strong-signal-near-field-saturation).
- At a sensible distance, RSSI is typically between -60 and -85 dBm.

## Regulatory note

The EU declaration of conformity for the Cyble RF family (Cyble NRF, Cyble NRF HT, Cyble OMS wM-Bus 434) specifies operation in the 434 MHz ISM band at 10 mW or less radiated power. The CC1101 settings used here stay within that, but your antenna and installation must follow local rules. See [LEGAL_NOTICE.md](LEGAL_NOTICE.md).
