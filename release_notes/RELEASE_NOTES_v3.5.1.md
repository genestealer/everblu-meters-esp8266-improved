# Release Notes - v3.5.1

A maintenance release for ESPHome 2026.11. No firmware behaviour changes and no breaking changes to the component.

## Highlights: examples that work on current ESPHome

- **Multi-meter example fixed for ESPHome 2026.11.** Sub-devices now need `relation:`.
- **All ESPHome examples validate again.** Four had stale `ota:` blocks or other errors.
- **CI now tests the examples and runs weekly against the newest ESPHome**, so the next breaking ESPHome release is caught before users hit it.

## ESPHome 2026.11: `relation:` on sub-devices

ESPHome 2026.11 made `relation:` a required option for each entry under `esphome: devices:`. A multi-meter configuration written for earlier versions now fails to validate with:

```text
'relation' is a required option for [devices].
```

If you group meters into Home Assistant sub-devices, add `relation: via` to each one. `via` tells Home Assistant the meter is a separate physical device reached through the ESP, which is what a meter read over RF is:

```yaml
esphome:
  min_version: 2026.11.0
  devices:
    - id: water_meter_device_1
      name: "Meter 1"
      relation: via
```

ESPHome versions before 2026.11 do not recognise `relation:`, so only add it once you have upgraded ESPHome.

## Other example fixes

- `example-water-meter.yaml`, `example-advanced.yaml`, `example-nano-esp32.yaml` and `example-gas-meter-minimal.yaml` now use `ota: - platform: esphome`. The older form without `platform:` dates from before ESPHome 2024.6 and current ESPHome rejects it.
- `example-nano-esp32.yaml` moves `platformio_options` from `esp32:` to `esphome:`, where ESPHome expects it.
- `example-advanced.yaml` sets the global log level to `DEBUG` so its `everblu_meter: DEBUG` override is accepted, and declares the `meter_status` id its automation uses.

## CI

- Every `ESPHOME/example-*.yaml` is now run through `esphome config` on each push and pull request.
- A new multi-meter test compiles two meters on one radio under separate sub-devices.
- A weekly run builds `main` and `develop` against the newest ESPHome release.

## Upgrade notes

- **Multi-meter setups using `devices:`:** add `relation: via` to each device after upgrading to ESPHome 2026.11 or later.
- **Everyone else:** no migration required. The firmware is unchanged apart from its version string.

## What's Changed

- Release v3.5.1: fix examples for ESPHome 2026.11 and validate them in CI by @genestealer in [#176](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/176)

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.5.0...v3.5.1>
