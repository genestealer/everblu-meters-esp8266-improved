# Frequency calibration in plain words

Most people never need this page. Read it if the meter will not answer even though everything else checks out.

## Why the frequency matters

The meter talks on **433.82 MHz**. The radio module has a small crystal that sets the frequency it listens on. On cheap modules that crystal is often a little off. The radio then listens slightly beside the meter.

The radio corrects small errors on its own, on every reading, up to about 67 kHz either way. That covers most modules, so most people never need to scan.

## Three numbers

| Name | What it is | Where you see it |
| --- | --- | --- |
| Base frequency | The frequency the device starts from. 433.82 MHz unless you change it. | `frequency:` (ESPHome) or `FREQUENCY` (MQTT) in your settings |
| Frequency offset | A correction found by a scan and saved on the device. It survives restarts and updates. | The Frequency Offset sensor, in kHz |
| Tuned frequency | Base frequency plus the offset: what the radio really listens on. | The Tuned Frequency (MHz) sensor |

## When to scan

Only scan when all of these are true:

- the meter code is right;
- it is a weekday, inside the meter's [wake hours](wake-hours.md);
- the device is 1 to 5 m from the meter;
- readings still fail.

Then:

1. Press **Frequency Scan**. It searches close to where the radio is tuned now, then wider if it finds nothing.
2. If that finds nothing, press **Deep Frequency Scan**. It searches 200 kHz either side of the base frequency.
3. Watch the CC1101 State sensor: it shows `Frequency Scanning` until the scan ends. A scan wakes the meter many times and can take several minutes. **Stop Frequency Scan** (MQTT) or **Stop Reading** (ESPHome examples) ends it early and keeps the old tuning.

A scan saves a new offset only after the meter has answered there more than once. If it finds nothing, the old tuning stays.

The scan only works while the meter is awake, because every step asks the meter for a reading.

### Automatic scans

| | ESPHome | MQTT |
| --- | --- | --- |
| One scan after a reading fails every retry | On by default (`auto_scan_on_failure`) | Off in `private.example.h` (`AUTO_SCAN_ON_FAILURE_ENABLED 0`) |
| Deep scan at first start, when no offset is saved | Off by default (`auto_scan`) | Off in `private.example.h` (`AUTO_SCAN_ENABLED 0`) |

## Never copy the Tuned Frequency into your settings

> [!WARNING]
> Do not copy the Tuned Frequency into `frequency:` or `FREQUENCY` while an offset is saved.

The saved offset is always added on top of the base frequency. If you copy the tuned frequency into the base, the offset is counted twice and the radio moves away from the meter by the size of the offset.

If you do want to set the base frequency yourself (for example, after measuring the meter with a radio receiver), clear the offset at the same time:

- press **Reset Frequency Offset**, or
- on an ESP8266 with MQTT, set `CLEAR_EEPROM_ON_BOOT 1` for one start, then back to `0`.

Otherwise leave the base frequency alone. The saved offset does the job.

## After changing the hardware

The offset is saved on the ESP board, but it belongs to the crystal on the radio module. If you fit a different radio module, press **Reset Frequency Offset** so the device starts again from the base frequency. A new ESP board starts with no offset saved.

In ESPHome with several meters, each meter keeps its own offset.

More detail for the technically minded: [how the frequency system works](../FREQUENCY_CALIBRATION_SYSTEM.md).
