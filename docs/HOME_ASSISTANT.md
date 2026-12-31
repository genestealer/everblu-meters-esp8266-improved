# Using the readings in Home Assistant

Applies to both the ESPHome component and the standalone MQTT firmware.

## Energy dashboard

The volume sensor (`Reading (Total)` in the MQTT build, or the name you gave `volume:` in ESPHome) has device class `water` (litres) or `gas` (m³) and state class `total_increasing`, so Home Assistant accepts it as a source directly:

- Water: **Settings > Dashboards > Energy > Water consumption > Add water source**.
- Gas: **Settings > Dashboards > Energy > Gas consumption > Add gas source**.

The meter is read once a day, so usage shows up in the dashboard as one jump per reading.

## Utility meter helper

A Utility Meter helper is worth creating even if you only want a running total. Point your dashboards and automations at the helper. If you later switch from MQTT to ESPHome, change the meter serial or replace the hardware, you only update the helper's source sensor, and the helper's history continues.

![Utility meter helper](images/helper.jpg)

1. Go to **Settings > Devices & services > Helpers**.
2. Select **Create helper > Utility Meter**.
3. Set:
   - **Name**: for example "Water meter".
   - **Input sensor**: your volume sensor, for example `sensor.water_volume`.
   - **Meter reset cycle**: daily, monthly, yearly, or none.
   - **Tariffs**: leave blank unless you need them.

The YAML equivalent:

```yaml
utility_meter:
  water_meter:
    source: sensor.water_volume
    name: Water meter
```

## Moving history to a new sensor

A utility meter helper protects future data, but it does not move the history already recorded on an old sensor to a new one. To join the two (both states and long-term statistics), use the [HA Merge Sensor History](https://github.com/mayerwin/HA-Merge-Sensor-History) custom component. It imports the old history in front of the new sensor in one transaction. Back up your recorder database first.

Thanks to [rommess](https://github.com/rommess) for this tip in [discussion #129](https://github.com/genestealer/everblu-meters-esp8266-improved/discussions/129).

## Monthly history from the meter

The meter stores up to 13 monthly volume snapshots, and the firmware reads them with every reading:

- **MQTT firmware**: published as attributes on the volume sensor (`liters_attributes` topic), including the full `history` array, `monthly_usage`, `current_month_usage` and `months_available`.
- **ESPHome**: the optional `history_json` text sensor. Its state is limited to 255 characters, so it carries `monthly_usage`, `current_month_usage` and `months_available` but not the cumulative `history` array.

`monthly_usage` has one entry fewer than `history`, because the oldest month has nothing to subtract from. Template examples and the full format are in [HISTORICAL_DATA.md](HISTORICAL_DATA.md).

## Example automation: alert on failed reads

```yaml
automation:
  - alias: "Water meter read failed"
    triggers:
      - trigger: state
        entity_id: sensor.water_meter_failed_reads
    conditions:
      - condition: template
        value_template: "{{ trigger.from_state.state not in ['unknown', 'unavailable'] }}"
    actions:
      - action: notify.notify
        data:
          message: "The water meter could not be read: {{ states('sensor.water_meter_last_error') }}"
```

Entity IDs depend on your device name, so check yours under **Settings > Devices & services**.
