# MQTT topic reference

Topics published and subscribed to by the standalone MQTT firmware. ESPHome users get the same data as native entities; see [ESPHOME/README.md](../ESPHOME/README.md#available-sensors).

All topics sit under `everblu/cyble/<serial>/`, where `<serial>` is the serial number parsed from `METER_CODE` (leading zeros removed). With `ENABLE_METER_PREFIX_IN_ENTITY_IDS 0` the serial is left out and topics sit under `everblu/cyble/` (see [METER_PREFIX_CONFIGURATION.md](METER_PREFIX_CONFIGURATION.md)).

With Home Assistant discovery enabled (`ENABLE_HA_DISCOVERY 1`, the default), the topics below appear as entities on one device called `EverBlu Meter <serial>` (`EverBlu Meter` with `ENABLE_METER_PREFIX_IN_ENTITY_IDS 0`), so you do not need to configure them by hand. The first column gives each entity's name in Home Assistant.

## Meter readings

| Entity                 | Topic suffix      | Description                                                 |
| ---------------------- | ----------------- | ----------------------------------------------------------- |
| `Reading (Total)`      | `liters`          | Total usage in litres, or m³ for a gas meter.               |
| `Months Remaining`     | `battery`         | Battery life left in months; 0 once past its expected life. |
| `Read Counter`         | `counter`         | Times the meter has been read. Wraps from 255 to 0.         |
| `RSSI`                 | `rssi_dbm`        | Signal strength of the meter's reply, in dBm.               |
| `Signal`               | `rssi_percentage` | The same value as a percentage. See the note below.         |
| no entity              | `lqi`             | Raw link quality indicator (0-127, lower is better).        |
| `Signal Quality (LQI)` | `lqi_percentage`  | Link quality inverted so that higher is better.             |
| `Wake Time`            | `time_start`      | Radio wake time, `HH:MM` on the meter's own clock.          |
| `Sleep Time`           | `time_end`        | Radio sleep time, `HH:MM` on the meter's own clock.         |
| `Last Read`            | `timestamp`       | ISO 8601 timestamp of the last reading.                     |
| `Meter Clock`          | `meter_time`      | The meter's own real-time clock, decoded from the frame.    |
| `Meter ID`             | `meter_type`      | The meter's ID, for example `99XX123456`. See below.        |

`Meter ID` was called `Meter Type` before v3.8.0 and showed the ID backwards (`654321XX99`). Its topic and unique ID are unchanged, so Home Assistant keeps the same entity, but the value changes once on upgrade: update any automation that matches the old text.

Two more topics have no entity of their own:

- `liters_attributes` holds the monthly history that Home Assistant attaches to `Reading (Total)` as attributes. See [HISTORICAL_DATA.md](HISTORICAL_DATA.md).
- `json` carries the whole reading as one document, for templates. Its `liters` field is the meter's index in pulses, not scaled by the pulse value or the gas divisor.

`Signal` is for display only. It maps -120 to -40 dBm onto 0-100% so Home Assistant can draw a signal bar; the end points have no physical meaning. Judge link quality from the dBm and LQI values. The ESPHome `rssi_percentage` sensor and the device log use the same scale.

### Alarms, leak, backflow and meter details

These come from the same reply as the reading. Each topic is retained and updated after every successful read. A value the reply did not carry keeps its last value. The binary sensors publish `ON` or `OFF`. What each one means, and how well the protocol description supports it, is in the [ESPHome integration guide](../ESPHOME/docs/ESPHOME_INTEGRATION_GUIDE.md#alarms-leak-backflow-and-meter-details).

| Entity                       | Topic suffix            | Description                                                                         |
| ---------------------------- | ----------------------- | ----------------------------------------------------------------------------------- |
| `Pulse Value`                | `pulse_value`           | Litres per pulse. Not published for a code the protocol does not define.            |
| `Leak Threshold`             | `leak_threshold`        | Leak threshold in L/h, or m³/h for a gas meter. 0 means leak detection is off.      |
| `Leak Days`                  | `leak_days`             | Days with a leak this month. Only from meters that send monthly history.            |
| `Backflow Volume`            | `backflow_volume`       | Backflow index in litres, or m³ for a gas meter. Only with monthly history.         |
| `Battery Past Expected Life` | `battery_past_life`     | `ON` when the battery byte is `0xFF`. `Months Remaining` is then 0.                 |
| `Leak`                       | `leak`                  | The meter's daily leak flag.                                                        |
| `Backflow`                   | `backflow`              | The meter's daily backflow flag.                                                    |
| `Battery Alarm`              | `battery_alarm`         | The meter's battery alarm.                                                          |
| `Magnetic Tamper Alarm`      | `magnetic_tamper_alarm` | The meter's magnetic tamper alarm.                                                  |
| `Removal Alarm`              | `removal_alarm`         | The meter's current removal alarm.                                                  |
| `Stored Removal Alarm`       | `stored_removal_alarm`  | The meter's stored removal alarm.                                                   |
| `Detection Alarm`            | `detection_alarm`       | The meter's detection alarm.                                                        |
| `Memory Alarm`               | `memory_alarm`          | The meter's memory alarm.                                                           |
| `Radio Wake-up Alarm`        | `radio_wakeup_alarm`    | The meter's radio wake-up alarm.                                                    |

## Device and radio diagnostics

| Entity                  | Topic suffix              | Description                                                 |
| ----------------------- | ------------------------- | ----------------------------------------------------------- |
| `CC1101 State`          | `cc1101_state`            | `Idle`, `Reading`, `Frequency Scanning` or `unavailable`.   |
| `Active Reading`        | `active_reading`          | `true` while a read is in progress.                         |
| no entity               | `status_message`          | What the device is doing, in plain text. See below.         |
| `Last Error`            | `last_error`              | Why the last read failed, or `None`.                        |
| `Total Read Attempts`   | `total_attempts`          | Read attempts since boot.                                   |
| `Successful Reads`      | `successful_reads`        | Successful reads since boot.                                |
| `Failed Reads`          | `failed_reads`            | Reads that used up every retry.                             |
| `Frequency Offset`      | `frequency_offset`        | Stored calibration offset, in kHz.                          |
| `Tuned Frequency (MHz)` | `tuned_frequency`         | Frequency the radio is tuned to, in MHz.                    |
| `Frequency Estimate`    | `frequency_estimate`      | CC1101 FREQEST reading from the last frame, in kHz.         |
| `Diagnostic Report`     | `diagnostic_report_state` | Last diagnostic report. See [below](#diagnostic-report).    |
| `Meter Year`            | `everblu_meter_year`      | Production year parsed from `METER_CODE`.                   |
| `Meter Serial`          | `everblu_meter_serial`    | Serial number parsed from `METER_CODE`.                     |
| `Reading Schedule`      | `reading_schedule`        | Configured schedule, for example `Monday-Friday`.           |
| `Reading Time (UTC)`    | `reading_time`            | Resolved daily read time in UTC, which may be auto-aligned. |
| `Wake Time (Local)`     | `wake_time_local`         | Time the meter starts answering, as local `HH:MM`.          |
| `Sleep Time (Local)`    | `sleep_time_local`        | Time the meter stops answering, as local `HH:MM`.           |
| `Next Wake`             | `next_wake`               | Next time the meter starts answering, ISO 8601 UTC.         |
| `Next Sleep`            | `next_sleep`              | Next time the meter stops answering, ISO 8601 UTC.          |
| `Meter Clock Offset`    | `meter_clock_offset`      | Minutes the meter's clock is ahead (+) or behind (-).       |

`status_message` is published and retained, but has no Home Assistant entity in the MQTT build. Read it with an MQTT client (in Home Assistant: **Settings > Devices & services > MQTT > Configure > Listen to a topic**). Examples: `Retry 2/5 - ...` with the reason, `Failed after max retries, cooling down for 1 hour`, `Cooldown active, 1234s remaining` and the progress of a frequency scan. The ESPHome build shows similar text in its optional `status` sensor.

The device also publishes `status` (availability and last will: `online` or `offline`) and `cc1101_availability`, which enables or disables the buttons when the radio fails to start.

### Meter clock and the local wake window

`Wake Time` and `Sleep Time` (topics `time_start` and `time_end`) are whole hours on the meter's own clock, which is often wrong: it drifts, does not change for summer time, or was set to another time zone. At each read the firmware compares the meter clock (`meter_time`) with its own NTP time plus `TIMEZONE_OFFSET_MINUTES`, publishes the difference as `meter_clock_offset`, and shifts the window by it to give `wake_time_local` and `sleep_time_local`. Auto-align uses this corrected window.

- If the frame carries no meter clock, the meter's hours are used as they are and `meter_clock_offset` is not published.
- If the device has no valid time yet (for example a manual read before NTP sync), `wake_time_local` and `sleep_time_local` are published from the meter's hours as they are. `next_wake`, `next_sleep` and `meter_clock_offset` keep their previous retained values until a read is made with valid time.
- `next_wake` and `next_sleep` are republished as soon as they pass, so they stay current between reads.
- A meter whose date is wrong but whose time of day is right still gives the correct window. `meter_clock_offset` shows the full difference, including whole days.

## Device and network

| Entity          | Topic suffix             | Description                             |
| --------------- | ------------------------ | --------------------------------------- |
| `IP Address`    | `wifi_ip`                | IP address of the device.               |
| `WiFi RSSI`     | `wifi_rssi`              | Wi-Fi signal strength in dBm.           |
| `WiFi Signal`   | `wifi_signal_percentage` | Wi-Fi signal strength as a percentage.  |
| `MAC Address`   | `mac_address`            | MAC address of the device.              |
| `WiFi SSID`     | `wifi_ssid`              | Wi-Fi SSID the device is connected to.  |
| `WiFi BSSID`    | `wifi_bssid`             | Wi-Fi BSSID the device is connected to. |
| `Device Uptime` | `uptime`                 | Device uptime in ISO 8601 format.       |

## Command topics

Each command appears in Home Assistant as a button on the device.

| Button                   | Topic suffix        | Payload   | Description                                                         |
| ------------------------ | ------------------- | --------- | ------------------------------------------------------------------- |
| `Request Reading Now`    | `trigger_force`     | `update`  | Read the meter now, ignoring the retry cooldown.                    |
| `Frequency Scan`         | `scan`              | `scan`    | Search near the saved tuning, then widen if nothing answers.        |
| `Deep Frequency Scan`    | `deep_scan`         | `scan`    | Coarse and fine sweep across ±200 kHz, then refine and verify.      |
| `Stop Frequency Scan`    | `stop_scan`         | `stop`    | Cancel at the next transaction boundary and restore the old tuning. |
| `Reset Frequency Offset` | `reset_frequency`   | `reset`   | Erase the stored calibration and re-tune from the base frequency.   |
| `Diagnostic Report`      | `diagnostic_report` | `report`  | Log and publish the wiring, SPI and radio report.                   |
| `Restart Device`         | `restart`           | `restart` | Reboot the ESP.                                                     |

`trigger` (payload `update`) does the same as `trigger_force` but respects the retry cooldown.

## Diagnostic report

The diagnostic report is one block of text you can copy and paste. It covers:

- the configured CS, GDO0 and GDO2 pins
- a live SPI link self-test
- the key CC1101 registers (PARTNUM, VERSION, MARCSTATE, FREQ2/1/0, MDMCFG4/3/2, PKTCTRL0)
- RSSI and LQI
- the GDO0 wiring self-test result
- the current GDO0 and GDO2 line levels

Run it first when opening an issue. It shows in one step whether the fault is wiring or RF, and it works even if the radio never started.

The report goes to the log (serial monitor at 115200 baud, or the [Wi-Fi serial monitor](WIFI_SERIAL_MONITOR.md)). It is also published, retained, to `diagnostic_report_state`. Home Assistant caps a state at 255 characters, so the `Diagnostic Report` sensor's state is the time of the report and the text is in its `report` attribute. To copy it, open **Developer tools > States**, select the entity and copy the attribute. Because the topic is retained, the report survives a Home Assistant restart.

The ESPHome component has the same button and prints the same format to the ESPHome log.

## Turning off discovery

To publish only the `everblu/cyble/...` topics, without `homeassistant/...` discovery, set:

```cpp
#define ENABLE_HA_DISCOVERY 0
```

Data and command topics keep working. Discovery topics are retained, so if discovery was on before, the old entities stay in Home Assistant until you clear those topics from the broker.

## Several devices on one broker

The firmware appends the meter serial to the MQTT client ID, so several devices can share one broker without kicking each other off. With `SECRET_MQTT_CLIENT_ID "everbluMeters"` and `METER_CODE "23-1234567-098"`, the client ID becomes `everbluMeters-1234567`.
