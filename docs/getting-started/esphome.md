# Get started with ESPHome

This page takes you from the label on your meter to readings in Home Assistant. You do not need to write any code. You copy a few lines into Home Assistant and it builds the software for you.

Allow about an hour once you have the parts. The first build can take up to half an hour on a small Home Assistant computer such as a Raspberry Pi.

**Words used on this page**

- **ESP32** and **ESP8266**: small, cheap boards with Wi-Fi. One runs the meter reader and talks to Home Assistant. This page covers the ESP32 DevKit first and the Wemos D1 Mini (an ESP8266 board) second.
- **CC1101**: a small radio module that talks to the meter on 433 MHz.
- **ESPHome**: free software that turns a short settings file into software for the board.
- **ESPHome Device Builder**: the Home Assistant app where you write that settings file and install it on the board.
- **YAML**: the format of the settings file. The spaces at the start of each line matter.

## Before you start

You need:

- Home Assistant that can install apps (Home Assistant OS, the usual install). If you run Home Assistant in Docker you cannot add apps: run the ESPHome Device Builder on its own as described at [esphome.io](https://esphome.io/guides/getting_started_command_line/), then follow this page from step 5.
- A computer with Chrome or Edge, for the first install over USB.
- A USB cable that carries data. Some cables only charge: if the computer does not notice the board, try another cable.
- The parts in step 2.
- A weekday for the first test. Many meters only answer between about 08:00 and 16:00, Monday to Friday, to save their battery.

## 1. Check your meter

This works with the Itron EverBlu Cyble Enhanced radio module, fitted to water and gas meters. Check that yours is supported before you buy anything: see [Will it work with my meter?](meters.md).

Find the code printed **under the barcode** on the meter's label and write it down.

![Cyble meter label](../images/meter_label.jpg)

- It looks like `21-1234567-180`: a two-digit year, a seven-digit serial number and a three-digit check number.
- Keep the dashes. You can leave off the last three digits.
- Do not use the four-digit date printed below the barcode.

Also note whether it is a water meter or a gas meter.

> **[Photo to add]** Where the label sits on a Cyble module fitted to a meter, with the code under the barcode circled and the serial blurred.

## 2. Get the parts

| Part | What to look for |
| --- | --- |
| A board | **ESP32 DevKit** (listed as "ESP32 DevKit V1" or "ESP32-WROOM-32 development board", 30 or 38 pins). Or a **Wemos D1 Mini** (ESP8266): smaller and cheaper. It works just as well. Either needs a USB socket. |
| A radio | **CC1101 module for 433 MHz**. Check that the listing says 433 MHz: the 868 MHz and 915 MHz versions are tuned for other bands. Use the antenna that comes with it (a small spring, a straight wire or a screw-on aerial). |
| Wires | Eight jumper wires, female to female (often called Dupont wires). |
| A USB cable | One that fits the board (micro USB or USB-C) and carries data. |
| Power | Any USB phone charger, to run the board near the meter once it works. |

Some boards and modules come with their pins loose. Those need soldering on first. Buy ones with the pins fitted if you would rather not solder.

If you later put the board in a box, use a plastic one. Metal blocks the radio.

> **[Photo to add]** The parts laid out: an ESP32 DevKit, a Wemos D1 Mini, a CC1101 module with its antenna, jumper wires and a USB cable.

## 3. Wire it up

Unplug the USB cable while you wire.

> [!WARNING]
> Connect the CC1101's **VCC** to the board's **3.3 V** pin (marked 3V3). Never use 5V or VIN: 5 V damages the module.

**CC1101 modules do not all have the same pin order.** Match the wires by the names printed next to the pins, not by their position. The same pin can have different names:

| Name on this page | Other names you may see |
| --- | --- |
| VCC | 3V3, 3.3V |
| CSN | CS, SS |
| SCK | SCLK, CLK |
| MOSI | SI |
| MISO | SO, GDO1 |

If your module has no names printed at all, see [the CC1101 module pinout](../HARDWARE.md#cc1101-module-pinout).

GDO0 and GDO2 are the module's two signal pins. Both must be connected.

### ESP32 DevKit

The pins on an ESP32 DevKit are named by their GPIO number. The label may read `D18`, `G18`, `IO18` or just `18`.

```text
  CC1101 module                ESP32 DevKit
 +---------------+            +----------------+
 | VCC           |------------| 3V3            |
 | GND           |------------| GND            |
 | SCK           |------------| GPIO 18        |
 | MISO          |------------| GPIO 19        |
 | MOSI          |------------| GPIO 23        |
 | CSN           |------------| GPIO 25        |
 | GDO0          |------------| GPIO 4         |
 | GDO2          |------------| GPIO 27        |
 +---------------+            +----------------+
```

Any of the board's GND pins will do.

> **[Photo to add]** A wired ESP32 DevKit and CC1101, close enough to read the pin names.

### Wemos D1 Mini

The pins on a D1 Mini are named D1 to D8. The GPIO number is shown in brackets for reference.

```text
  CC1101 module                Wemos D1 Mini
 +---------------+            +----------------+
 | VCC           |------------| 3V3            |
 | GND           |------------| G              |
 | SCK           |------------| D5  (GPIO 14)  |
 | MISO          |------------| D6  (GPIO 12)  |
 | MOSI          |------------| D7  (GPIO 13)  |
 | CSN           |------------| D8  (GPIO 15)  |
 | GDO0          |------------| D1  (GPIO 5)   |
 | GDO2          |------------| D2  (GPIO 4)   |
 +---------------+            +----------------+
```

A NodeMCU or an Adafruit Feather HUZZAH ESP8266 uses the same GPIO numbers. Wire it the same way (see [the pin table](../HARDWARE.md#pin-assignments) for their labels) and follow the D1 Mini instructions below.

> **[Photo to add]** A wired Wemos D1 Mini and CC1101, close enough to read the pin names.

## 4. Install the ESPHome Device Builder

In Home Assistant:

1. Open **Settings**, then **Apps** (called **Add-ons** in older versions).
2. Open the app store, search for **ESPHome Device Builder** and open it.
3. Press **Install**, then **Start**.
4. Turn on **Show in sidebar**.

> **[Screenshot to add]** The ESPHome Device Builder app page in Home Assistant, with Start and Show in sidebar.

## 5. Create the device

1. Open **ESPHome Builder** from the sidebar.
2. Press **New device** (**Create device** in newer versions), then choose the guided **New device setup** if asked.
3. Give it a name such as `water-meter`. Use lower-case letters and hyphens only.
4. If asked, enter your Wi-Fi name and password. The Device Builder keeps them in its **Secrets** file, so you only enter them once.
5. Choose the type of board: **ESP32** for an ESP32 DevKit, **ESP8266** for a Wemos D1 Mini.
6. It shows an encryption key. You do not need to copy it. Press **Skip**: do not install yet.

> **[Screenshot to add]** The new-device steps: the name, the board type and the encryption key screen with Skip.

## 6. Add your meter

On the new device's card, press **Edit**. You see the lines the Device Builder wrote: the device name, the board, a logger, the Home Assistant link (`api:`), over-the-air updates (`ota:`), Wi-Fi and a fallback hotspot. Leave them all as they are, except for one word:

- **ESP32 DevKit:** find `type: esp-idf` and change it to `type: arduino`.

  ```yaml
  esp32:
    board: esp32dev
    framework:
      type: arduino
  ```

- **Wemos D1 Mini:** find `board: esp01_1m` and change it to `board: d1_mini`.

  ```yaml
  esp8266:
    board: d1_mini
  ```

Then go to the very end of the file, leave a blank line and paste this:

<!-- ci: packages -->

```yaml
substitutions:
  meter_code: "21-1234567-180"   # your meter code from step 1

packages:
  everblu:
    url: https://github.com/genestealer/everblu-meters-esp8266-improved
    files:
      - ESPHOME/packages/esp32-devkit.yaml   # D1 Mini: d1-mini.yaml
      - ESPHOME/packages/water-meter.yaml    # gas meter: gas-meter.yaml
```

Now change it for your meter:

1. Replace `21-1234567-180` with your own meter code. Keep the quotation marks.
2. On a D1 Mini, change `esp32-devkit.yaml` to `d1-mini.yaml`.
3. For a gas meter, change `water-meter.yaml` to `gas-meter.yaml`.

Keep the spaces at the start of each line exactly as shown. These lines load ready-made settings from this project: the pins for your board, the radio and every sensor and button. They are called **packages**.

If your file already has a `substitutions:` or `packages:` line, put the new lines under it instead of adding a second one. A second one stops Validate with a "duplicate key" error.

Press **Save**. Then open the menu on the card (the three dots) and press **Validate**. It should end with `Configuration is valid!`. If it shows an error, see [If it does not work](#if-it-does-not-work).

## 7. Install it on the board

The first install goes over the USB cable. Every later one goes over Wi-Fi.

1. Plug the board into your computer with the USB cable.
2. On the device's card press **Install**, then **Plug into this computer**.
3. The browser asks which port to use. Choose the one that appeared when you plugged the board in. It is often called CP2102, CH340 or "USB Serial".
4. Wait. The first build takes several minutes, longer on a Raspberry Pi. Do not unplug the board until it says the install has finished.
5. The log then opens. Within a minute you should see the board join your Wi-Fi.

**"Plug into this computer" is missing or greyed out.** The browser can only use USB when Home Assistant is opened over a secure (`https://`) address. Either plug the board into the Home Assistant computer itself and choose **Plug into the computer running ESPHome Device Builder**, or:

1. Choose **Manual download** and pick the **Factory format**.
2. Open [web.esphome.io](https://web.esphome.io) in Chrome or Edge, press **Connect** and choose the board's port.
3. Press **Install** and choose the file you downloaded.

**The computer does not see the board.** Try another USB cable. If that does not help, install the driver for the USB chip printed on the board: CP2102 (Silicon Labs) or CH340 (WCH).

**The board does not join Wi-Fi.** After a minute it starts its own Wi-Fi network called "*your device name* Fallback Hotspot". Connect to it from a phone (the password is under `ap:` in the file), then choose your Wi-Fi network and enter its password.

> **[Screenshot to add]** The Install choices in the Device Builder and the log after a successful first install.

## 8. Add it to Home Assistant

Within a minute or two Home Assistant tells you it has found a new device.

1. Open **Settings**, then **Devices & services**.
2. Under **Discovered**, find your device and press **Add** (or **Configure**), then **Submit**.
3. If it asks for an encryption key, go back to the Device Builder, open the menu on the device's card and press **Show API key**. Copy the key and paste it in.

The device page now lists the meter's sensors and buttons. Most stay empty until the first reading.

> **[Screenshot to add]** The discovered ESPHome device in Settings > Devices & services.

## 9. Take the first reading

1. Put the board **1 to 5 m from the meter** and power it from a USB charger. Closer than about 0.5 m the radio is overloaded. Much further away the signal is too weak.
2. Wait for a weekday between about 08:00 and 16:00.
3. To watch what happens, press **Logs** on the device's card in the Device Builder and choose **Wirelessly**.
4. On the device page in Home Assistant, press **Read Meter Now**.

A reading takes a few seconds. If the meter does not answer, the board tries again every 5 seconds, five times in all. The first time all five fail, it then runs a frequency scan, which can take several minutes. While it runs, **CC1101 State** shows `Frequency Scanning` and **Read Meter Now** does nothing. **Stop Reading** ends the scan.

**What success looks like:**

- **Meter Status** shows `Reading successful`.
- **Water Volume** (or **Gas Volume**) shows a number. Water is in litres and gas in cubic metres (m³). Compare it with the numbers on the meter's dial: a water dial shows m³. 1 m³ is 1000 litres.
- **Last Error** shows `None`.
- **Meter RSSI**, the signal strength, is usually between -60 and -85 dBm. Closer to 0 is stronger.
- **Last Reading Time** shows the time of the reading.

Write down the **Read Counter** value from this first reading. The meter counts every read. Your utility may check that number: see [Will my water or gas company notice?](faq.md#will-my-water-or-gas-company-notice).

> **[Screenshot to add]** A device page in Home Assistant after a successful first reading.

## 10. What happens next

- **A daily reading.** The meter is read once a day, Monday to Friday, starting at 10:00 UTC. Your first reading (the button) tells the board the meter's wake hours. After the first successful daily reading the board moves the daily reading into the middle of those hours. **Wake Time (Local)**, **Sleep Time (Local)** and **Reading Time (UTC)** show what it learned.
- **Local time.** The board does not know your time zone unless you tell it (see [Change a setting](#change-a-setting-or-add-a-sensor)). Until then **Wake Time (Local)** and **Sleep Time (Local)** show UTC. **Meter Clock Offset** also includes your difference from UTC. The daily reading still lands inside the wake hours.
- **The Energy dashboard.** Add **Water Volume** (or **Gas Volume**) to the Energy dashboard as a water or gas source. See [using the readings in Home Assistant](../HOME_ASSISTANT.md).
- **Updates.** New versions of the meter reader reach the board the next time the Device Builder builds and installs it (it checks for one at most once a day). The Device Builder offers that whenever ESPHome itself has an update: press **Install** and choose **Wirelessly**.

## Change a setting or add a sensor

The packages set sensible defaults. To change one, add a block like this to the end of your file. It tells the board your time zone and adds a leak alarm:

<!-- ci: extend -->

```yaml
everblu_meter:
  - id: !extend water_meter   # gas_meter for a gas meter
    timezone_offset: 60       # minutes ahead of UTC: 60 for UK summer time
    leak:
      name: "Leak"
```

`!extend water_meter` means "add these settings to the water meter from the package". `timezone_offset` is in minutes and does not follow summer time: change it when the clocks change, or pick one value and accept local times one hour out for half the year. Every setting and sensor is listed in the [ESPHome reference](../../ESPHOME/README.md#configuration-reference).

To read two meters with one board, or to write the whole file yourself, start from one of the [complete examples](../../ESPHOME/README.md#example-configurations) instead.

## If it does not work

- **Validate shows an error.** Check that the spaces at the start of each line match the example. The error names the line. A wrong meter code gives a message about its format. "requires ESP32 Arduino framework" means `type: esp-idf` still needs changing to `type: arduino`.
- **CC1101 Connected is off, or CC1101 State says `unavailable`.** The board cannot talk to the radio. Check the wiring, especially VCC on 3.3 V and the four SPI wires (SCK, MISO, MOSI and CSN).
- **Last Error says "No meter response".** Check the meter code, try again during the meter's wake hours and check the distance (1 to 5 m). If it still happens during the wake hours, press **Frequency Scan**. [Frequency calibration in plain words](frequency.md) explains why the radio can be slightly off tune and what to do if your meter is known to answer away from 433.82 MHz.
- **Last Error starts with "Corrupted frame".** The signal is weak or the radio is slightly off tune. Move the board, then try again. If it keeps happening, press **Frequency Scan**.
- **Every reading fails with a very strong signal** (RSSI above -50 dBm). The board is too close to the meter. Move it 1 to 2 m away.

Still stuck? Press **Diagnostic Report** on the device page, then copy the block it writes to the log. It shows the wiring checks and radio settings in one place. Then see [Troubleshooting](../TROUBLESHOOTING.md) or ask in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions), with the report attached.
