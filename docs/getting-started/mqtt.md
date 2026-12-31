# Get started with MQTT

This guide takes you from a meter label to readings in Home Assistant using the MQTT build. Follow the steps in order.

> [!NOTE]
> With MQTT you build the firmware yourself on your computer, in VS Code. If you use Home Assistant and would rather not do that, [ESPHome](esphome.md) is easier. Not sure? See [ESPHome or MQTT?](choose.md).

## 0. Before you start

You need:

- an MQTT broker. In Home Assistant this is the Mosquitto broker, set up in step 3;
- a Windows, macOS or Linux computer;
- a USB **data** cable for your board;
- about an hour for the first build.

Plan your first test for a **weekday between about 09:00 and 15:00**. Many meters only answer then. See [When the meter answers](wake-hours.md).

Two words used below:

- **MQTT** is a simple message system. The **broker** is the program that passes messages between the device and Home Assistant.
- **Firmware** is the program that runs on the ESP board.

## 1. Check your meter

Make sure your meter is supported and write down its code and type (water or gas): [Will it work with my meter?](meters.md)

## 2. Get the parts and wire them

- [What to buy](parts.md)
- [Wiring](wiring.md): ESP32 DevKit first, then Wemos D1 Mini.

## 3. Set up the MQTT broker in Home Assistant

Skip this step if you already have an MQTT broker.

1. In Home Assistant, open **Settings > Apps** (called **Add-ons** in older versions) and install the **Mosquitto broker**. Start it.
2. Open **Settings > Devices & services**. Home Assistant offers to add **MQTT**. Accept it.
3. Make a login for the device: **Settings > People > Users > Add user**. If you cannot see **Users**, turn on **Advanced mode** in your user profile first. Give it a name such as `meter` and a password. Do not use the names `homeassistant` or `addons`: Mosquitto keeps those for itself.
4. Note your Home Assistant's IP address: **Settings > System > Network**. The device connects to the broker there.

<!-- Screenshot needed: Mosquitto broker in the app store, and the MQTT integration offered under Devices & services. -->

## 4. Install VS Code and PlatformIO

1. Download and install [Visual Studio Code](https://code.visualstudio.com/) (VS Code).
2. Open VS Code. Click the **Extensions** icon on the left (or press Ctrl+Shift+X), search for **PlatformIO IDE** and install it.
3. Wait. PlatformIO downloads its tools the first time, which takes a few minutes. Restart VS Code when it asks.

PlatformIO is the tool that builds the firmware and copies it onto the board.

## 5. Get the code

1. Open the [latest release](https://github.com/genestealer/everblu-meters-esp8266-improved/releases/latest) and download **Source code (zip)** under **Assets**.
2. Unzip it into a folder with a short path, such as `C:\everblu` on Windows. Very long paths can break the build on Windows.
3. In VS Code, choose **File > Open Folder** and open the folder that contains `platformio.ini`. If VS Code asks whether you trust the authors, answer yes.

If you use git you can clone the repository instead: `git clone https://github.com/genestealer/everblu-meters-esp8266-improved.git`.

## 6. Make your settings file

1. In the VS Code file list, open the `include` folder.
2. Copy `private.example.h` and paste it into the same folder. Rename the copy to `private.h`.
3. Open `private.h` and fill in the settings at the top, in sections 1 to 4. Leave the rest as it is, apart from the time zone if you live outside the UK (see below).

```cpp
// 1. Wi-Fi
#define SECRET_WIFI_SSID "MyHomeWiFi"
#define SECRET_WIFI_PASSWORD "my-wifi-password"

// 2. MQTT broker
#define SECRET_MQTT_SERVER "192.168.1.10"     // your Home Assistant's IP address
#define SECRET_MQTT_USERNAME "meter"          // the user you made in step 3
#define SECRET_MQTT_PASSWORD "meter-password"

// 3. Meter
#define METER_CODE "99-1234567-174"           // your code, with the dashes
#define METER_TYPE "water"                    // or "gas"

// 4. Radio pins
#define GDO0 5                                // Wemos D1 Mini: 5. ESP32 DevKit: 4
#define GDO2 4                                // Wemos D1 Mini: 4. ESP32 DevKit: 27
```

- The board only works with **2.4 GHz Wi-Fi**. Most home routers offer it alongside 5 GHz.
- Keep the quotation marks around text.
- **ESP32 DevKit:** change `GDO0` to `4` and `GDO2` to `27`. The file comes set up for the Wemos D1 Mini.
- **Outside the UK:** also set `TIMEZONE_OFFSET_MINUTES` further down the file, your difference from UTC in minutes (for example `60` for Central Europe in winter or `-300` for New York in winter). Where 10:00 UTC falls outside the meter's working hours, you also need to set the read time: see [When you need to set the time yourself](wake-hours.md#when-you-need-to-set-the-time-yourself).

`private.h` holds your passwords. It is never uploaded to GitHub.

## 7. Build and upload

1. Plug the board into your computer with the USB cable.
2. Click the **PlatformIO** icon (an ant's head) on the left of VS Code.
3. Under **Project Tasks**, open your board's environment:
   - ESP32 DevKit: **esp32dev**
   - Wemos D1 Mini: **d1_mini**
4. Click **General > Upload and Monitor**.

The first build takes a few minutes. PlatformIO then copies the firmware onto the board and opens the **serial monitor**, a window that shows what the device is doing.

> [!TIP]
> Use the task list in step 3, not the arrow in the blue bar at the bottom of VS Code. The arrow builds the default board (`huzzah`, an Adafruit Feather HUZZAH) unless you change it.

If the upload fails:

- **"Connecting..." then a timeout** (ESP32): hold down the **BOOT** button on the board while the upload starts.
- **No port found**: try another USB cable (some only charge). On Windows you may need the driver for the USB chip on your board, usually a CP2102 or a CH340. The chip's name is printed on it, next to the USB socket.

## 8. Check the log

In the serial monitor you should see, within a minute:

```text
✓ Configuration valid - proceeding with initialization
...
[MQTT] Connected to MQTT Broker
...
[MQTT] Home Assistant discovery messages published
```

If instead you see:

| Message | What to do |
| --- | --- |
| `[ERROR] Invalid METER_CODE in private.h` | Check the code and its dashes. |
| `[Wi-Fi] Connecting to '...'` again and again | Check the Wi-Fi name and password. `NO_SSID_AVAIL` means the network was not found: it may be 5 GHz only or too far away. |
| `[MQTT] Connecting to ...` again and again | Check the broker IP address, user name and password. |
| A build error that mentions `GDO2` | `GDO2` is missing from `private.h`. Put the line from step 6 back. |
| `ESP32: CC1101 CSN is on GPIO 25 since v3.8.0` | The radio did not start. Check the CSN wire is on GPIO 25. See [Wiring](wiring.md#esp32-devkit). |

You can close the serial monitor with the bin icon on the terminal. The device keeps running.

## 9. Find the device in Home Assistant

Open **Settings > Devices & services > MQTT**. A device called **EverBlu Meter** followed by your meter's serial number appears on its own, with all its sensors and buttons. You do not need to add anything by hand: the device announces itself through MQTT discovery.

<!-- Screenshot needed: the EverBlu Meter device page in Home Assistant after the first reading. -->

## 10. Take the first reading

1. Power the device near the meter: **1 to 5 m away**, not closer than about 0.5 m. A USB phone charger is fine.
2. On a weekday between about 09:00 and 15:00, open the device page and press **Request Reading Now**.
3. After a few seconds **Reading (Total)** shows the meter's total and **Last Read** shows the time. Compare the total with the dial on the meter. A water meter reads in litres, so 123.456 m³ on the dial is 123456 L.

If nothing arrives, look at **Last Error** on the device page and go to [Troubleshooting](../TROUBLESHOOTING.md). Failed attempts are retried on their own, 5 seconds apart.

From now on the device reads the meter by itself once a day, Monday to Friday. [When the meter answers](wake-hours.md) explains when and how to change it.

## 11. Add it to the Energy dashboard

**Settings > Dashboards > Energy**, then add **Reading (Total)** as a water or gas source. More ideas, such as a utility meter helper and alerts: [Using the readings in Home Assistant](../HOME_ASSISTANT.md).

## 12. Later updates over Wi-Fi

Once the device works you no longer need the USB cable to update it:

1. Download the new release and unzip it as in step 5. Copy your `private.h` into its `include` folder.
2. Find the device's IP address: the **IP Address** sensor on its page in Home Assistant.
3. In `platformio.ini`, find your board's OTA section (`[env:esp32dev-ota]` or `[env:d1_mini-ota]`) and change the `upload_port` address to the device's IP address.
4. Under **Project Tasks**, open **esp32dev-ota** or **d1_mini-ota** and click **Upload**.

Before updating, read the release notes for anything you need to change.

## If it did not work

- Press **Diagnostic Report** on the device page. It checks the wiring and the radio. The report is in the **Diagnostic Report** sensor's attributes and in the log.
- Work through [Troubleshooting](../TROUBLESHOOTING.md).
- Read the [FAQ](faq.md).
- Ask in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions) and include the Diagnostic Report.

Every setting in `private.h` is described in the [MQTT firmware reference](../MQTT_FIRMWARE.md). The MQTT topics are listed in [MQTT topics](../MQTT_TOPICS.md).
