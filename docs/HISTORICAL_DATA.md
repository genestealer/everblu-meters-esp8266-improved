# Historical Data Feature

## Overview

The Itron EverBlu Cyble Enhanced water meter internally stores 13 months of historical volume readings. While the basic RADIAN protocol doesn't provide the exact timestamps for these readings, it does transmit the volume values themselves as part of the meter's response payload.

This implementation extracts these 13 monthly historical readings and publishes them as JSON attributes in Home Assistant, making them accessible for advanced analytics, graphing, and automation.

## Data Structure

### Meter Payload

The historical data is located in the meter's response payload at bytes [70-121]:

- **13 consecutive uint32_t values** (4 bytes each, LSB first)
- Each value represents the **total cumulative volume** at the end of that month
- Index 0 = oldest month (13 months ago)
- Index 12 = most recent complete month
- A value of 0 is a month the meter did not record, for example before the module was fitted. Those months are skipped: `history` lists the recorded months only and `months_available` counts them, so a module fitted less than 13 months ago still publishes the months it has
- The values are in the meter's own units (pulses). That is litres on a meter at 1 L per pulse, like every meter in the test captures. The volume sensor is scaled by the meter's pulse value; the history is not

### Example from Real Meter Data

```
Current reading: 721,390 L (30 October 2025)

Historical readings (bytes 70-121):
[70-73]:   583,606 L  (End of Sept 2024)
[74-77]:   590,305 L  (End of Oct 2024)
[78-81]:   597,686 L  (End of Nov 2024)
[82-85]:   605,696 L  (End of Dec 2024)
[86-89]:   614,107 L  (End of Jan 2025)
[90-93]:   621,401 L  (End of Feb 2025)
[94-97]:   629,195 L  (End of Mar 2025)
[98-101]:  639,030 L  (End of Apr 2025)
[102-105]: 652,789 L  (End of May 2025)
[106-109]: 667,441 L  (End of Jun 2025)
[110-113]: 684,214 L  (End of Jul 2025)
[114-117]: 700,917 L  (End of Aug 2025)
[118-121]: 713,744 L  (End of Sept 2025)
```

## Home Assistant Integration

These topics are from the standalone MQTT firmware. The ESPHome build publishes the history as a text sensor instead: see [ESPHome and Home Assistant](../ESPHOME/docs/ESPHOME_HOME_ASSISTANT_INTEGRATION.md).

### MQTT Topics

Topics sit under `everblu/cyble/<serial>/`, or `everblu/cyble/` with the meter prefix turned off (see [MQTT_TOPICS.md](MQTT_TOPICS.md)).

#### State Topic

- **Topic**: `everblu/cyble/<serial>/liters`
- **Value**: Current total volume reading (e.g., `721390`)

#### Attributes Topic

- **Topic**: `everblu/cyble/<serial>/liters_attributes`
- **Format**: JSON object with historical data

### JSON Attributes Structure

```json
{
  "history": [
    583606,  // Month -13 (oldest)
    590305,  // Month -12
    597686,  // Month -11
    605696,  // Month -10
    614107,  // Month -9
    621401,  // Month -8
    629195,  // Month -7
    639030,  // Month -6
    652789,  // Month -5
    667441,  // Month -4
    684214,  // Month -3
    700917,  // Month -2
    713744   // Month -1 (most recent complete month)
  ],
  "monthly_usage": [
    6699,    // Month -12 usage
    7381,    // Month -11 usage
    8010,    // Month -10 usage
    8411,    // Month -9 usage
    7294,    // Month -8 usage
    7794,    // Month -7 usage
    9835,    // Month -6 usage
    13759,   // Month -5 usage
    14652,   // Month -4 usage
    16773,   // Month -3 usage
    16703,   // Month -2 usage
    12827    // Month -1 usage
  ],
  "current_month_usage": 7646,
  "months_available": 13
}

```

### Accessing in Home Assistant

The examples use `sensor.water_meter_value` for the Reading (Total) sensor. Replace it with your own entity ID. The firmware suggests `sensor.<serial>_everblu_meter_value`, or `sensor.everblu_meter_value` with the meter prefix turned off; you can check yours in **Developer Tools > States**.

#### 1. View in Developer Tools

Navigate to **Developer Tools > States** and find the Reading (Total) entity. The attributes will be displayed in the "Attributes" section.

#### 2. Use in Templates

Access historical data in automations and templates:

```yaml
# Get the most recent recorded monthly boundary reading
{{ state_attr('sensor.water_meter_value', 'history')[-1] }}

# Get current month's usage so far
{{ state_attr('sensor.water_meter_value', 'current_month_usage') }}

# Get previous month's total usage
{{ state_attr('sensor.water_meter_value', 'monthly_usage')[-1] }}

# Calculate average monthly consumption over the available months
# monthly_usage already excludes the oldest month (which has no baseline)
{% set monthly = state_attr('sensor.water_meter_value', 'monthly_usage') %}
{{ (monthly | sum / monthly | length) | round(0) }}
```

#### 3. Create Template Sensors

Add to your `configuration.yaml`:

```yaml
template:
  - sensor:
      - name: "Water Usage Current Month"
        unique_id: water_usage_current_month
        unit_of_measurement: "L"
        state: >
          {{ state_attr('sensor.water_meter_value', 'current_month_usage') | int(0) }}
        icon: mdi:water-pump

      - name: "Water Usage Last Month"
        unique_id: water_usage_last_month
        unit_of_measurement: "L"
        state: >
          {% set monthly = state_attr('sensor.water_meter_value', 'monthly_usage') %}
          {{ monthly[-1] | int(0) if monthly else 0 }}
        icon: mdi:water-pump

      - name: "Water Usage Average (12 months)"
        unique_id: water_usage_average_12mo
        unit_of_measurement: "L"
        state: >
          {% set monthly = state_attr('sensor.water_meter_value', 'monthly_usage') %}
          {% if monthly %}
            {{ (monthly | sum / monthly | length) | round(0) }}
          {% else %}
            0
          {% endif %}
        icon: mdi:water-pump
```

#### 4. Graph Historical Data

Use ApexCharts or similar to visualize the 13-month history. Months the meter did not record are left out of the arrays, so on a module fitted less than 13 months ago the series is shorter. After a missing month in the middle the older bars are dated one month late:

```yaml
type: custom:apexcharts-card
header:
  show: true
  title: Water Consumption - 13 Month History
graph_span: 13mon
series:
  - entity: sensor.water_meter_value
    name: Monthly Usage
    type: column
    data_generator: |
      const monthly = entity.attributes.monthly_usage; // already excludes oldest month
      const now = new Date();
      return monthly.map((usage, i) => {
        const date = new Date(now.getFullYear(), now.getMonth() - (monthly.length - i), 1);

        return [date.getTime(), usage];
      });
```

## Code Implementation

### Where the history is kept

`struct tmeter_data` in `src/core/cc1101.h` holds the history as `uint32_t history[13]` (index 0 oldest, 0 = month not recorded) with `bool history_available`.

### Data Extraction (`src/core/cc1101.cpp`)

The `parse_meter_report()` function extracts historical data from bytes [70-121] of the decoded meter payload, through the field table in `src/core/radian_parser.h`:

```cpp
// History needs at least 12 monthly indexes (RADIAN_40_HISTORY_MIN_SIZE = 70 + 12 * 4 = 118 bytes).
// A full 124-byte reply carries all 13.
if (size >= RADIAN_40_HISTORY_MIN_SIZE) {
  // Reads every complete 4-byte index from byte 70, oldest first: 12 or 13 months
  int num_values = radian_parse_monthly_history(decoded_buffer, size, data.history);
  if (num_values > 0) {
    data.history_available = true;
  }
}
```

### MQTT Publishing (`src/main.cpp`)

After publishing the volume on the `liters` topic, the code builds the JSON with `MeterHistory::generateHistoryJson()` (`src/services/meter_history.cpp`) and publishes it on `liters_attributes`. It contains:

- `history`: Array of the recorded monthly readings (up to 13)
- `monthly_usage`: Calculated consumption for each month (difference between consecutive readings)
- `current_month_usage`: Usage in the current partial month
- `months_available`: Number of recorded months (up to 13)

## Limitations and Notes

### No Exact Timestamps

The basic RADIAN protocol **does not provide exact dates** for the historical readings. The meter's internal RTC tracks when these snapshots were taken, but this information is not transmitted in the basic query response.

**Assumption**: The values represent end-of-month snapshots. This is based on:

1. The meter having 13 values (13 months of history)
2. The most recent value matching the volume at the start of the current month
3. Standard utility billing practices (monthly cycles)

### Month Boundary Timing

The exact timing of when the meter captures each monthly snapshot is unknown. It could be:

- Calendar month end (last day at midnight)
- Billing cycle date (e.g., 15th of each month)
- Rolling 30-day intervals

Based on user observation: *"713,744 was around the very start of the current month/reading at the end of the previous month"* - this suggests end-of-month or billing cycle snapshots.

### First Month Usage

The oldest recorded month has no earlier reading to subtract from, so `monthly_usage` leaves it out and has one entry fewer than `history`. To calculate the usage for that month, you would need 14 months of data.

### Buffer Size Requirements

Historical data extraction requires the decoded meter payload to be at least 118 bytes. If a shorter payload is received, `history_available` will be `false` and no attributes will be published.

## More data in the meter

The `0x40` reply carries the current index, battery, read counter, wake hours, alarm, leak and backflow data and the 13 monthly indexes, without dates. The meter keeps more, such as a longer consumption history (the full FDR) and its wake-up profile, which other read commands return. The firmware can fetch some of them with optional reads: see [MQTT_TOPICS.md](MQTT_TOPICS.md) and the [ESPHome README](../ESPHOME/README.md). The [protocol description](protocol/RADIAN_READ_PROTOCOL.md) lists what each read returns.

## Troubleshooting

### Attributes Not Appearing

1. Verify the meter is sending a full reply:
   - Turn on radio debug output (`#define DEBUG_CC1101 1` in `private.h`)
   - Check the serial output for `[CC1101] Full hex dump of decoded frame (124 bytes):`
   - If the size is below 118, the history is not extracted

2. Check MQTT messages:
   - Subscribe to `everblu/cyble/<serial>/liters_attributes` in MQTT Explorer
   - Verify JSON is being published after each meter read

3. Restart Home Assistant:
   - After first publish, restart HA to ensure it recognizes the new attributes
   - Clear browser cache if Developer Tools doesn't show attributes

### Incorrect Monthly Values

If the historical values don't make sense:

1. Verify `history[-1]` (the newest recorded month) matches your reading from ~30 days ago
2. Check that `current_month_usage` = `current_liters - history[-1]` (on a water meter at 1 L per pulse; the history is always in pulses, while the liters topic is scaled)
3. Ensure monthly_usage calculations are sequential increases (no decreases unless meter was replaced/reset)

### JSON Buffer Size

The MQTT build formats the JSON into a 1,024-byte buffer, which holds 13 monthly values of any size.

## References

- **RADIAN protocol**: [protocol description](protocol/RADIAN_READ_PROTOCOL.md), section 6.1 for the `0x40` reply
- **Payload Bytes**: [70-121] contain 13 × uint32_t historical volumes (LSB first)
- **Home Assistant MQTT Discovery**: [MQTT Sensor Documentation](https://www.home-assistant.io/integrations/sensor.mqtt/)
