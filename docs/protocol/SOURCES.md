# Sources for the RADIAN read protocol

Sources used by [RADIAN_READ_PROTOCOL.md](RADIAN_READ_PROTOCOL.md) in addition to the radio-layer sources (P, C, E, D and S IDs) in [../../research/2026-11-30_radio-layer-prior-art/SOURCES.md](../../research/2026-11-30_radio-layer-prior-art/SOURCES.md). The study of Itron's meter-reading apps is described in [LEGAL_NOTICE.md](../LEGAL_NOTICE.md#protocol-research-in-this-repository); nothing from the apps is listed or reproduced here.

The level column uses the evidence levels in RADIAN_READ_PROTOCOL.md: 1 for official documents and captures we decoded ourselves, 2 for other people's code, 3 for wikis, forums, issue comments and contributors' reports. **ours** marks frames received by this project's firmware or posted by its users.

| Source | Date | Level | Used for |
| --- | --- | --- | --- |
| 2016 capture: Julien's raw bit dump of a real Itron handheld reading 74 meters (`out_raw.zip`), attached to the Maison Simon wiki. Wayback: <http://web.archive.org/web/20170315161307id_/http://www.lamaisonsimon.fr/wiki/lib/exe/fetch.php?media=maison2:compteur_d_eau:out_raw.zip> | file 2016-02-29, archived 2017-03-15 | 1 (decoded by us) | Decoded three times independently (UART, CRC-16/KERMIT): 251 frames pass the CRC as decoded and 31 more once the final stop bits cut off by the recording are restored (282). Reader and meter stop bits, `00 0A 40` in all 88 requests, the reader address, the final acknowledgement to older modules only, byte 15 values, window hours, the "other medium" flag on water modules, an unset clock |
| The same session decoded to bytes (`out.zip`). Wayback: <http://web.archive.org/web/20170316103246id_/http://www.lamaisonsimon.fr/wiki/lib/exe/fetch.php?media=maison2:compteur_d_eau:out.zip> | 2016, archived 2017-03-16 | 1 | Cross-check of the decode above |
| Spectrum screenshot of the same session on the Maison Simon wiki (C1) | 2016 | 1 (measured by us) | Deviation of about ±5 kHz (4.8 to 5.4 kHz) |
| ANATEL certificates NCC 6404/10 (EverBlu Cyble) and NCC 6501/10 with its 2012, 2014 and 2016 amendments (AnyQuest and EverBlu Cyble). <https://fccid.io/ANATEL/00835-10-05620/> and <https://fccid.io/ANATEL/00390-10-05620/> | 2010 to 2016 | 1 | 433.8 MHz, FSK, 2.4 kbit/s |
| Itron France notes FEP100204 and FEP100204 bis ("Evolution Cyble RF / Cyble EverBlu") and F22307 ("Note EverBlu Cyble"), published on Itron's site | February 2010 | 1 | A new generation of modules from February 2010; factory listening window and working days; a planned change to five days in seven |
| [PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165), full FDR | 2026-09 | 3 | The author reports reading frames 7 and 8 from his own meter with zero time and access fields (lengths 137 and 139, status 0, monthly FDR with 43 months). The frames in the PR are synthetic, built for tests, so they are not evidence about meters |
| Captured frames in [test/fixtures/meter_frames/](../../test/fixtures/meter_frames/), from three 2020 EverBlu Cyble Enhanced water meters | 2026 | 1, ours | Every `0x40` offset, CRC, leak-day and monthly-index order, battery and counter behaviour, bit rate, byte 15 |
| Issue #32 | 2026-01 | 1, ours | The only gas `0x40` frame: pulse value 5. Cut off at 120 bytes, so its CRC cannot be checked |
| Issue #158 | 2026-08 to 2026-11 | 3 | A user's frequency offsets and meter clock against local time |
| Issue #170 | 2026-11 | 1, ours | Battery `0xFF` with the battery-alarm bit. Only bytes 0 to 79 were posted |
