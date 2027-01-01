# Upgrading the ESPHome component

ESPHome fetches the component from this repository when it builds your firmware (at most once a day), so an update reaches you the next time you press **Install**. Check the notes below for every version between the one you had and the current one. The full list of changes is in the [changelog](../../CHANGELOG.md).

## v4.0.0

- **Optional reads.** Existing YAML, scheduled reads and history sensors need no changes. Add only the [optional buttons and result entities](../README.md#optional-read-only-diagnostics) you want. Adding a button does not start any additional automatic reads. With `web_server:` the optional buttons need ESPHome 2026.11.0 or later, `internal: true` and `include_internal` left off, or the configuration fails validation.
- **A frequency scan's final `status` ends with its wake-up count**, for example `Deep scan failed - no meter response (211 wake-ups sent)`. An automation that compares the whole text no longer matches: check how the text starts instead.
- **Buttons act on the next pass of the main loop.** The read, scan, frequency reset, optional read and Diagnostic Report buttons no longer run inside the press, so an automation that presses one from `logger.on_message` or `on_value` cannot start it in the middle of another radio exchange. Stop Reading still acts at once.

## v3.8.0

- **Packages.** New setups can load ready-made settings from [packages/](../packages/) instead of a full YAML file: see [Get started with ESPHome](../../docs/getting-started/esphome.md). Your existing YAML keeps working. If you move to the packages, Home Assistant creates new entities for any sensor whose name changes, so compare the names in [water-meter.yaml](../packages/water-meter.yaml) or [gas-meter.yaml](../packages/gas-meter.yaml) with yours first. On an ESP8266 a large change to the YAML can make the board forget its saved frequency offset once; if readings then fail, press **Frequency Scan**.
- **Meter Type shows the meter ID the right way round.** `meter_model_sensor` showed the ID backwards before (`654321XX99` instead of `99XX123456`), so its value changes once.

## v3.6.0

- **The cumulative `history` array was removed from `history_json`** ([#67](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/67)). Home Assistant rejects entity states longer than 255 characters and showed the entity as `unknown`. The deltas in `monthly_usage` always fit. If a template read `history.history[-1]` (the newest cumulative snapshot), work it out from the volume instead: `volume - current_month_usage`. The history is in pulses, so on a meter not at 1 L per pulse convert `current_month_usage` first: for water multiply it by the litres per pulse, for gas divide it by the divisor (100 for a meter at 10 L per pulse, or your `gas_volume_divisor`). Updated templates: [ESPHome and Home Assistant](ESPHOME_HOME_ASSISTANT_INTEGRATION.md). The MQTT build still publishes the full series.
- **Frequency calibration is per meter.** Each `everblu_meter:` entry has its own base `frequency`, saved offset and scan buttons. With several meters, add `frequency_offset`, `tuned_frequency`, `frequency_estimate`, `scan_button`, `deep_scan_button`, `reset_frequency_button` and `stop_reading_button` to every meter, as in [example-multi-meter.yaml](../example-multi-meter.yaml).
- **Saved offsets carried over.** Older versions saved one `freq_offset` with no meter identity. A meter with no saved offset of its own starts from that value, so a single meter keeps its tuning. With several meters each starts from the same value: run Deep Scan once per meter if any of them read poorly.
- **`adaptive_threshold` does nothing.** The offset is no longer moved from the radio's frequency estimate ([#179](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/179)). The option is still accepted so older configurations validate; you can delete it.

## v3.0.0

**GDO2 is required.** Wire the CC1101's GDO2 pin to a free GPIO and set `gdo2_pin:`. The firmware uses it to know when the radio's buffer needs filling or emptying, which prevents send errors and saves needless SPI reads. If you cannot wire it, add `disable_gdo2_fifo_management: true` to keep the older method. With neither, the configuration fails validation.

## v2.2.0

**The CC1101 uses ESPHome's `spi:` bus.** Older configurations without `spi:`, `spi_id` and `cs_pin` no longer validate. Before:

```yaml
everblu_meter:
  meter_code: "21-1234567-180"
  gdo0_pin: 4
  time_id: ha_time
```

After (pins for a D1 Mini; the rest of your file stays as it is):

```yaml
spi:
  id: main_bus
  clk_pin: GPIO14
  mosi_pin: GPIO13
  miso_pin: GPIO12

everblu_meter:
  spi_id: main_bus
  cs_pin: GPIO15
  meter_code: "21-1234567-180"
  gdo0_pin: GPIO5
  gdo2_pin: GPIO4
  time_id: ha_time
```

## ESPHome 2026.1 and later

- **ESP32 boards need the Arduino framework.** Since ESPHome 2026.1 the component only builds with `framework: type: arduino` in your `esp32:` block. The Device Builder writes `type: esp-idf` for new ESP32 devices, so change it.
- **The component needs ESPHome 2026.1.0 or later.** An older ESPHome stops at validation with a clear message.
