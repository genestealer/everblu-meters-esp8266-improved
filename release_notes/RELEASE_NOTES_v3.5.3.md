# Release Notes - v3.5.3

A one-fix release for v3.5.x. No breaking changes and no configuration changes.

## Offsets just past 150 kHz were lost on reboot

v3.5.2 accepted a saved frequency offset at boot if it was within ±150 kHz, the same range the deep scan searches. After each good read, adaptive frequency tracking nudges the offset towards the meter. A meter found near the edge of the scan could be nudged past it:

```text
Adjusting frequency offset by 4.761 kHz (new offset: 150.910 kHz)
```

The new offset was saved, but at the next boot it was thrown away:

```text
Invalid freq_offset value 0.150910 in preferences (out of range [-0.15, 0.15])
```

After that every read failed until another deep scan. Saved offsets are now accepted up to ±200 kHz, adaptive tracking stops at that limit and an offset outside it is never saved. The deep scan still searches ±150 kHz. Thanks to @rommess for the report and logs ([#158](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/158)).

## Upgrade notes

- No configuration changes.
- If your offset was discarded after a reboot on v3.5.2 and you have not run a scan since, the stored offset is accepted after updating, so no new scan is needed. If you have run a scan since, nothing more is needed either.

## What's Changed

- Release v3.5.3: keep offsets moved past 150 kHz by adaptive tracking by @genestealer in [#184](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/184)

**Full Changelog**: <https://github.com/genestealer/everblu-meters-esp8266-improved/compare/v3.5.2...v3.5.3>
