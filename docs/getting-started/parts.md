# What to buy

You need two small boards, some wires and a USB cable. The names below are what to search for. We do not recommend particular shops.

<!-- Photo needed: the parts laid out together (ESP32 DevKit, CC1101 module with antenna, jumper wires, USB cable). -->

## The parts

| Part | What to look for | Notes |
| --- | --- | --- |
| ESP board | **ESP32 DevKit** (often sold as "ESP32 DevKit V1" or "ESP32-WROOM-32 development board"), or a **Wemos D1 Mini** (ESP8266) | Either works. This guide shows the ESP32 DevKit first. Pick one with its header pins already soldered if you do not want to solder. |
| Radio | **CC1101 module, 433 MHz** | The listing must say 433 MHz. The 868 MHz and 915 MHz versions are tuned for other bands. See [Choosing a CC1101 module](#choosing-a-cc1101-module). |
| Antenna | Usually comes with the radio | See [Antenna](#antenna). |
| Wires | Eight **female-to-female jumper wires** (often called Dupont wires) | Only if both boards have header pins. Otherwise you solder wires on. |
| USB cable | A **data** cable that fits your board (micro-USB or USB-C) | Some cables only charge. If your computer does not see the board, try another cable. |
| Power | Any USB phone charger | For when the device sits near the meter. |

Terms:

- **ESP32** and **ESP8266** are small, cheap computer chips with Wi-Fi. A **DevKit** or **D1 Mini** is a board with the chip, a USB socket and pins you can connect wires to.
- **CC1101** is the radio chip that talks to the meter.
- **Header pins** are the row of metal pins along the edge of a board.

## Choosing a CC1101 module

CC1101 modules are sold by many makers and the boards differ:

- **Pin order differs** between boards. Never copy wiring from a photo of a different board: always go by the names printed next to the pins. Some boards print no names at all. The [hardware reference](../HARDWARE.md#cc1101-module-pinout) has a pinout of one common unlabelled board, but check it against your seller's picture.
- **Pin names differ** too. The same pin can be called MISO, SO or GDO1, for example. [Wiring](wiring.md#pin-names-on-cc1101-boards) lists the names you may see.
- **Pin spacing differs.** Ordinary jumper wires fit pins 2.54 mm (0.1 inch) apart. Some modules have smaller pads that need soldering.
- **Prefer a module with header pins and printed pin names.** It is the easiest to wire.

The radio runs on **3.3 V only**. 5 V damages it.

## Antenna

Most modules come with one of these:

- a small **spring** (coil) antenna to solder on;
- an **SMA socket** with a screw-on antenna. It must be a 433 MHz antenna.

Either is fine at the usual distance of 1 to 5 m from the meter. If yours came with none, a straight piece of wire 17.3 cm long, soldered to the antenna pad, works as a simple 433 MHz antenna.

## Optional

- A plastic case. Avoid metal cases: they block the radio.
- A USB extension lead, to put the device where the signal is best.

## Next step

[Wiring](wiring.md)
