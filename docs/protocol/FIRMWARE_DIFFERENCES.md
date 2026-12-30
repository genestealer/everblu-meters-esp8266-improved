# Where our firmware differs from the RADIAN read protocol

This page lists where the firmware (the MQTT build and the ESPHome component, which share `src/core/`) does something different from the read protocol in [RADIAN_READ_PROTOCOL.md](RADIAN_READ_PROTOCOL.md). It covers reading only. Each row names the section of the description it rests on; the status of the protocol fact (verified, observed, app-only and so on) is given there.

None of these needs a new transmission to confirm. Some are planned as part of the protocol refactor:

- [#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198) (Protocol refactor: variable receive length and new reads)
- [#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199) (Protocol refactor: documentation clean-up)

"Not tracked" means no open issue covers it yet.

## Exchange and request

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Reader's final acknowledgement | After a good data frame the official handheld sends an 18-byte acknowledgement, but only to older modules (made before 2011). It never sends one to newer modules (section 3) | Never sends one | None for newer modules, which include ours. Older modules are untested; what they do without it is unknown | Not tracked |
| Gap before the request | The handheld leaves about 30 ms between the wake-up and the request (section 3) | Sends its sync sequence straight after the wake-up | None seen: our meters answer. Whether the gap matters elsewhere is unknown | Not tracked |
| Product code | `0x45` for Cyble, `0x4A` for Pulse modules (2.2) | Always sends `0x45` | A Pulse module is addressed with the wrong product code; whether it would answer is unknown | Not tracked |
| Meter-code check value | The 3-digit suffix of the printed meter code is a check value over the year and serial (2.1) | Compares the suffix, when given, with the check value. A mismatch logs a warning at boot (and at ESPHome config validation) but does not stop the meter being read | A mistyped meter code is reported, not refused | [#246](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/246) (Check the meter-code check digits) |
| Frequency scans | Each read costs one wake-up and advances the meter's read counter (6.1) | Each scan step is a full wake-up and `0x40` read | A scan advances the read counter once per step and uses some of the meter's battery | Not tracked |

## Reply checks

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Meter acknowledgement | An 18-byte frame with control byte `0x06` (section 3) | Waits for it but does not decode or check it | Harmless | Not tracked |
| Reply length | The length byte gives the frame length; the 72-byte tail of the `0x40` reply is optional (5.1, 6.1) | Always captures 124 bytes and decides whether history is present from the number of decoded bytes, not the length byte. Leak days and the backflow index stop at the length byte | A shorter reply could have its history read from noise after the frame | #198 (Protocol refactor: variable receive length and new reads) |

## Fields of the `0x40` reply

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Units | Volume = index x the pulse weight given by byte 46 (6.1, 6.4, section 11) | The volume sensor follows byte 46: litres for water, m³ for gas. A gas divisor set in the configuration overrides it. A code the protocol does not define is not used: water is then taken as litres and gas is divided by 100. The monthly history and the index in the MQTT `json` topic stay in pulses. The pulse value itself is published as litres per pulse | On a meter that is not at 1 L per pulse, the history is in pulses while the volume is in litres or m³ | Not tracked |
| Battery past its life | Any byte above 255 - 12 x (current year - serial year) is past the expected life, `0xFF` included after the serial year (section 10) | Only `0xFF` is read as past its life: published as 0 months, with the "battery past expected life" entity on | A battery byte above the limit but below `0xFF` is published as a number of months | Not tracked |
| Meter clock | Year 0 with weekday 0 means the clock was never set (6.4) | Treats such a clock as not set: logs it, does not publish it and does not use it to correct the wake window. The reading is kept | None: the wake window falls back to the raw hours | [#247](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/247) (Reject an unset meter clock and wake hours the wrong way round) |
| Working days | Weekday 0 in the clock means open every day; any other value means Monday to Saturday (section 3) | Does not read the weekday byte. The read schedule defaults to Monday to Friday | The meter's working days are not known to the firmware | [#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188) ([Feature]: Read meter weekdays and additional RF data; investigate listening-schedule configuration), by reading the wake-up profile, under #198 |
| Wake hours | 0 to 23, opening no later than closing (6.1) | Rejects a reply with an hour above 23. Opening after closing is logged and those hours are not used for scheduling (wake window and auto-align); the reading is kept | The previous wake window and read time stay until a reply with valid hours | #247 (Reject an unset meter clock and wake hours the wrong way round) |
| Meter ID | Bytes 32 to 41, ASCII stored reversed; byte 42 is a separate watchdog byte (6.1) | Publishes bytes 32 to 41 reversed and trimmed as the meter ID, left empty if it holds a byte above `0x7E` or a control character other than the NUL padding (the protocol only rules out bytes above `0x7F`). The older "meter type" entity (MQTT `meter_type`, ESPHome `meter_model_sensor`) still reads bytes 32 to 42 forwards | The "meter type" text reads backwards. Byte 42 joins it if it is printable; any other non-zero, non-printable byte empties the whole string. Byte 42 is 0 in every capture | Left as it is so existing entities keep their value |
| Alarms, leak, backflow and medium | The diagnostic word, leak threshold, leak days and backflow fields carry alarms and usage data (6.1, 6.4) | Publishes the daily leak and backflow flags, seven alarm flags, the leak threshold, the current month's leak days and the backflow index. The other flags of the diagnostic word (module state, option, fixed network, daylight saving and medium) are only logged | Leak days of past months and the monthly backflow flags are not published. The "neither cold nor hot water" flag is not read as gas | Not tracked |

## Comments and user docs

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Receive filter | Not part of the protocol | Both receive stages use a 58 kHz filter. `docs/FREQUENCY_CALIBRATION_SYSTEM.md` and `docs/MQTT_FIRMWARE.md` say 270 kHz, the value set at start-up | The user docs are wrong | #199 (Protocol refactor: documentation clean-up) |
| Code comments | Plain asynchronous framing (section 3) | Some comments describe a "1:3 encoding" and a wider frequency correction than the 58 kHz filter allows | Misleading comments; the readings are not affected | Not tracked; [#224](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/224) (Rewrite the radian_trx-derived functions in src/core from the protocol description) replaces some of the functions they sit in |
