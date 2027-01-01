# Troubleshooting

Start with the **Diagnostic Report** button (MQTT and ESPHome). It prints the pins, an SPI self-test, key CC1101 registers, the GDO line levels and the last frequency scan in one block, which tells a wiring fault from a radio problem. Paste it into any issue you open. Details: [MQTT_TOPICS.md](MQTT_TOPICS.md#diagnostic-report).

| Symptom                                                        | Most likely cause                    | Go to                                                                                |
| -------------------------------------------------------------- | ------------------------------------ | ------------------------------------------------------------------------------------ |
| CC1101 State is `unavailable`, buttons greyed out              | Wiring or power to the CC1101        | [Radio not detected](#radio-not-detected)                                            |
| "No ACK frame received" or "No data frame received"            | Meter asleep, too far, or off-tune   | [Meter does not answer](#meter-does-not-answer)                                      |
| Frames received but every one fails CRC, RSSI above -50 dBm    | Device too close to the meter        | [Near-field saturation](#reads-fail-with-a-very-strong-signal-near-field-saturation) |
| Volume is tiny, negative or jumps around                       | Corrupt frame or a different layout  | [Wrong values](#volume-readings-are-wrong)                                           |
| Gas reading is 10 or 100 times too high or low                 | Wrong `GAS_VOLUME_DIVISOR` override  | [GAS_METER_CONFIGURATION.md](GAS_METER_CONFIGURATION.md)                             |
| Firmware will not compile, error mentions GDO2                 | GDO2 not configured                  | [GDO2 build error](#gdo2-build-or-validation-error)                                  |
| ESP32 build: `No module named 'intelhex'`                      | Missing PlatformIO tool dependency   | [intelhex](#esp32-build-modulenotfounderror-no-module-named-intelhex)                |

## Radio not detected

- Check that VCC goes to **3.3V**, not 5V, and that GND is connected.
- Check SCK, MISO, MOSI and CSN against [Wiring](getting-started/wiring.md).
- MQTT build on an ESP32 DevKit: check `GDO0` is `4` and `GDO2` is `27` in `private.h`. The example file is set up for ESP8266 boards. Chip select (CSN) is GPIO 25 since v3.8.0; a board built earlier has it on GPIO 5, so move the wire or add `#define CC1101_CS 5`. When the radio does not start, the boot log and the Diagnostic Report say so. So does the Last Error sensor until the next read attempt.
- In ESPHome, check the `spi:` pins match your board. The ESP8266 examples use GPIO 14/13/12, and ESP32 DevKit uses GPIO 18/23/19.
- Run the Diagnostic Report. It expects PARTNUM `0x00` and VERSION `0x04` or `0x14`. If every register reads the same value (all `0x00` or all `0xFF`), the SPI link is not working.

## Meter does not answer

Work through these in order:

1. **Meter code.** Check `METER_CODE` / `meter_code` against the code under the barcode, with dashes. A wrong serial gets no reply at all.
2. **Time of day.** Many meters only answer during working hours to save battery, typically 08:00 to 16:00, Monday to Friday. This is common in the UK. Do your first tests in that window. After one good read, the Wake Time (Local) and Sleep Time (Local) sensors show your meter's hours in local time. See [When the meter answers](getting-started/wake-hours.md).
3. **Distance.** Move the device to within a few metres of the meter, with as few walls and as little metal in between as possible.
4. **Frequency.** If the signal is fine but reads still fail, press **Frequency Scan**, or **Deep Frequency Scan** for a wider search. A scan can take several minutes. A CC1101 whose crystal is far off can need this, but most do not. See [Frequency calibration in plain words](getting-started/frequency.md). Every step of a scan asks the meter for a reading. Each one it hears uses a little of its battery. A scan that never hears the meter takes about 210 steps (Deep Frequency Scan) or 245 (Frequency Scan), so check 1 to 3 first and do not run scans again and again. See [What a scan costs the meter](getting-started/frequency.md#what-a-scan-costs-the-meter).
5. **Wiring.** If none of the above helps, check GDO0 and GDO2 with the Diagnostic Report.
6. **Wake-up and stop bits.** If everything above checks out and the meter still never answers, try a longer wake-up burst (`WAKEUP_DURATION_MS 3000` / `wakeup_duration: 3s`) or 2 stop bits in the request (`TX_STOP_BITS 2` / `tx_stop_bits: 2`), one at a time. Neither is known to help yet, so go back to the defaults if they make no difference.

## Reads fail with a very strong signal (near-field saturation)

Symptoms:

- The log shows `*** NEAR-FIELD SATURATION DETECTED (RSSI=-31 dBm) ***`.
- RSSI is above -50 dBm, often a flat plateau across a wide frequency range during a scan.
- Data frames arrive (the `7C 11 00 45 20 0A` header is visible in hex dumps), but every frame fails CRC.

The CC1101's input amplifier has a limited range. Right next to the meter, the signal overloads it and the demodulated bits are corrupted. This is the opposite of a weak-signal problem.

Move the device at least 1 to 2 m from the meter; at that distance RSSI should sit around -60 to -85 dBm. If it has to stay close, reduce the receiver gain:

```cpp
// MQTT firmware, include/private.h. Values: 0 (default), 6, 12, 18
#define RX_ATTENUATION_DB 6
```

```yaml
# ESPHome: add to the end of your file (gas_meter for a gas meter)
everblu_meter:
  - id: !extend water_meter
    rx_attenuation: 6
```

In an ESPHome configuration you wrote yourself, put `rx_attenuation: 6` in your own `everblu_meter:` block instead.

Start with 6 and increase only if CRC failures continue. Keep it at 0 at normal distances.

## Volume readings are wrong

Symptoms: volume reads as very small or negative, or as 0 on a meter that is not new or reset; history shows impossible drops; CRC passes but the data is clearly wrong. A battery of 0 months is not a symptom: it is what a meter reports once its battery has passed its expected life.

Turn on hex dumps to see the raw decoded frame:

- ESPHome: `debug_cc1101: true`
- MQTT firmware: `#define DEBUG_CC1101 1`

Capture one read with the hex dump on and open an issue (see [Still stuck](#still-stuck)), giving the volume shown on the meter's display. How the firmware screens frames before publishing is described in [FRAME_VALIDATION.md](FRAME_VALIDATION.md).

## GDO2 build or validation error

Since v3.0.0 GDO2 must be wired and configured, or explicitly turned off:

- MQTT firmware: `#define GDO2 <pin>`, or `#define DISABLE_GDO2_FIFO_MANAGEMENT`.
- ESPHome: `gdo2_pin: GPIOx`, or `disable_gdo2_fifo_management: true`.

If the log warns "GDO2 still HIGH after 500ms ... check GDO2 wiring/pin", the pin is configured but the wire is missing or on a different GPIO. See [HARDWARE.md](HARDWARE.md#gdo2).

## ESPHome validation errors

- The component needs ESPHome **2026.1.0 or later**. Older versions fail validation with a message saying so.
- ESP32 boards must use the Arduino framework (`esp32: framework: type: arduino`). ESP-IDF is not supported.

## ESP32 build: ModuleNotFoundError: No module named 'intelhex'

`esptool.py` needs `intelhex` to build the ESP32 bootloader and partition images. PlatformIO normally installs it, but some Windows setups miss it. ESP8266 builds do not use it.

Try these in order, from the PlatformIO terminal:

```powershell
# 1. Update PlatformIO Core and the Espressif32 platform
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" upgrade
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" platform update espressif32

# 2. Install intelhex into PlatformIO's own Python
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m pip install --disable-pip-version-check --no-warn-script-location intelhex

# 3. Rebuild
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run --environment esp32dev
```

Use the full paths shown if `pio` is not recognised in PowerShell, and avoid installing into a global Python.

## ESP32 build mentions ESP8266 headers

If an ESP32 build tries to include `ESP8266WiFi.h`, an ESP8266 environment is selected. Choose `esp32dev` (or `esp32-c3-ard`) in the PlatformIO status bar.

## Still stuck

Open an issue using the bug report form, with the Diagnostic Report output and a log covering one read attempt. Questions and setup help are welcome in [Discussions](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions).
