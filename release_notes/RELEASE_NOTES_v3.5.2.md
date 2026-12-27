# Release Notes - v3.5.2

A bug-fix release for v3.5.x. Three fixes that stop the radio losing its calibration or never starting. No breaking changes and no configuration changes.

v3.6.0 is being held back while some reports of missed readings on the `develop` branch are investigated, so these fixes have been brought to v3.5.x rather than making everyone wait.

## Highlights

- **Offsets between 100 and 150 kHz survive a reboot** ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)).
- **The standalone ESP32 build can save its frequency offset** ([#173](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/173)).
- **ESPHome without an `api:` section works** ([#171](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/171)).

## Offsets beyond 100 kHz were lost on reboot

The deep frequency scan searches ±150 kHz around the base frequency, but a saved offset was only accepted at boot if it was within ±100 kHz. Several meters sit between 130 and 141 kHz away, so the scan found them, one read succeeded and the next boot threw the offset away:

```text
Invalid freq_offset value 0.140717 in preferences (out of range [-0.10, 0.10])
```

After that every read failed until another scan. The accepted range now matches the scan range. Thanks to @nlandeker for the diagnosis and hardware test, and to @romek2000 and @rommess for the reports.

## ESP32 standalone build could not save its offset

The standalone (MQTT) build on ESP32 stored a check value under a key called `freq_offset_magic`. ESP32 flash storage limits key names to 15 characters, so that write failed:

```text
nvs_set_u16 fail: freq_offset_magic KEY_TOO_LONG
```

The log still said the offset was saved, and after a reboot the offset was rejected. The check value and the offset are now stored together under the original key. If you were affected, run one deep scan after updating and the offset will then persist. Thanks to @carbon-astatine for the report. ESP8266 and ESPHome builds were not affected.

## ESPHome without `api:`

The component waited for Home Assistant to connect over the native API before starting the radio. Without an `api:` section (for example a device that only uses MQTT) that never happened, so the radio stayed uninitialised and the diagnostic report showed a carrier of 0 MHz. The meter reader now starts once the network is up when there is no API. Thanks to @DenisMartin0 for tracking down the cause.

## Upgrade notes

- No configuration changes.
- **ESP32 standalone (MQTT) users:** run one deep scan after updating so the offset is saved in the new format.
- **Users whose offset beyond 100 kHz was being discarded:** the offset from your last scan is still stored and is accepted after updating, so no new scan is needed.

## What's Changed

- Release v3.5.2: keep frequency offsets across reboots and start without api: by @genestealer in [#178](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/178)

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.5.1...v3.5.2>
