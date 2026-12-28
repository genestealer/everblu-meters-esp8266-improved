# Sources for the RADIAN read protocol

Sources used by [RADIAN_READ_PROTOCOL.md](RADIAN_READ_PROTOCOL.md) in addition to the radio-layer sources (P, C, E, D and S IDs) in [../2026-11-30_radio-layer-prior-art/SOURCES.md](../2026-11-30_radio-layer-prior-art/SOURCES.md). The study of Itron's meter-reading apps is described in [LEGAL_NOTICE.md](../../docs/LEGAL_NOTICE.md#protocol-research-in-this-repository); nothing from the apps is listed or reproduced here.

Tags are as in the radio-layer SOURCES.md. **ours** marks frames received by this project's firmware or posted by its users.

| Source | Date | Tag | Used for |
| --- | --- | --- | --- |
| 2016 capture: Julien's raw bit dump of a real Itron handheld reading 74 meters (`out_raw.zip`), attached to the Maison Simon wiki. Wayback: <http://web.archive.org/web/20170315161307id_/http://www.lamaisonsimon.fr/wiki/lib/exe/fetch.php?media=maison2:compteur_d_eau:out_raw.zip> | file 2016-02-29, archived 2017-03-15 | capture | Decoded three times independently (UART, CRC-16/KERMIT): 251 frames pass the CRC. The handheld sends 3 stop bits and the meter 2; all 88 requests end `00 0A 40`; the handheld's address is `20 0A 50 14`; the handheld sends a final acknowledgement; byte 15 values in replies |
| The same session decoded to bytes (`out.zip`). Wayback: <http://web.archive.org/web/20170316103246id_/http://www.lamaisonsimon.fr/wiki/lib/exe/fetch.php?media=maison2:compteur_d_eau:out.zip> | 2016, archived 2017-03-16 | capture | Cross-check of the decode above |
| [PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165), full FDR | 2026-09 | experiment | Frames 7 and 8 read from a real meter with zero time and access fields: lengths 137 and 139, layout, status byte, monthly FDR history |
| Captured frames in [test/fixtures/meter_frames/](../../test/fixtures/meter_frames/) | 2026 | ours | Every `0x40` offset, CRC, leak-day and monthly-index order, battery and counter behaviour |
| Issue #32 | 2026-01 | ours | The only gas `0x40` frame: pulse value 5 and the "other medium" flag |
| Issue #158 | 2026-08 to 2026-11 | ours | Logs with reply timings and the meter clock against local time |
| Issue #170 | 2026-11 | ours | Battery `0xFF` with the battery-alarm bit |
