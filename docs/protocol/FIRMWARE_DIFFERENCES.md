# Where our firmware differs from the RADIAN read protocol

This page lists where the firmware (the MQTT build and the ESPHome component, which share `src/core/`) does something different from the read protocol in [RADIAN_READ_PROTOCOL.md](RADIAN_READ_PROTOCOL.md). It covers reading only. Each row names the section of the description it rests on; the status of the protocol fact (verified, observed, app-only and so on) is given there.

None of these needs a new transmission to confirm. Most are planned as part of the protocol refactor:

- [#195](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/195) (Protocol refactor: field-level frame parser and send allow-list)
- [#196](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/196) (Protocol refactor: semantic fixes)
- [#197](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/197) (Protocol refactor: new sensors from the existing 0x40 reply)
- [#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198) (Protocol refactor: variable receive length and new reads)
- [#199](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/199) (Protocol refactor: documentation clean-up)

"Not tracked" means no open issue covers it yet.

## Exchange and request

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Reader's final acknowledgement | After a good data frame the official handheld sends an 18-byte acknowledgement, but only to older modules (made before 2011). It never sends one to newer modules (section 3) | Never sends one | None for newer modules, which include ours. Older modules are untested; what they do without it is unknown | Not tracked |
| Gap before the request | The handheld leaves about 30 ms between the wake-up and the request (section 3) | Sends its sync sequence straight after the wake-up | None seen: our meters answer. Whether the gap matters elsewhere is unknown | Not tracked |
| Product code | `0x45` for Cyble, `0x4A` for Pulse modules (2.2) | Always sends `0x45` | A Pulse module is addressed with the wrong product code; whether it would answer is unknown | Not tracked |
| Read-only guard | Only exact read requests may be sent; a guard should allow exact command bytes and lengths (5.7) | One fixed builder that only ever sends a bare `0x40`. No separate guard | Safe today. A guard is needed before any other command is added | #195 (Protocol refactor: field-level frame parser and send allow-list) |
| Meter-code check value | The 3-digit suffix of the printed meter code is a check value over the year and serial (2.1) | Accepted and ignored | A mistyped meter code is not caught | Not tracked |
| Frequency scans | Each read costs one wake-up and advances the meter's read counter (6.1) | Each scan step is a full wake-up and `0x40` read | A scan advances the read counter once per step and uses some of the meter's battery | Not tracked |

## Reply checks

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Meter acknowledgement | An 18-byte frame with control byte `0x06` (section 3) | Waits for it but does not decode or check it | Harmless | Not tracked |
| Reply header and addresses | A data reply has control byte `0x11`, the reader's address and then the meter's (4.1) | After the CRC, checks neither the control byte nor the addresses | Any frame with a valid CRC is accepted | #196 (Protocol refactor: semantic fixes) |
| Reply length | The length byte gives the frame length; the 72-byte tail of the `0x40` reply is optional (5.1, 6.1) | Always captures 124 bytes and decides whether history is present from the number of decoded bytes, not the length byte | A shorter reply could have its history read from noise after the frame | #198 (Protocol refactor: variable receive length and new reads) |

## Fields of the `0x40` reply

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Units | Volume = index x the pulse weight given by byte 46 (6.1, 6.4, section 11) | Never reads byte 46. Water is taken as litres; gas is divided by a configured divisor (default 100) | Wrong units for any meter that is not at 1 L per pulse (water) or at the configured divisor (gas) | #196 (Protocol refactor: semantic fixes); #197 (Protocol refactor: new sensors from the existing 0x40 reply) publishes the pulse value |
| Index 0 | A valid reading, for example on a new or reset meter (section 10) | Rejected as a failed read | A meter whose index is 0 cannot be read | #196 (Protocol refactor: semantic fixes) |
| Battery `0xFF` | Past its expected life, not "not reported" (section 10) | Not published by the MQTT build (the last value stays); published as unknown by ESPHome | The end of battery life is hidden | #196 (Protocol refactor: semantic fixes); [#170](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/170) ([Bug]: Valid frame (CRC OK) discarded when water meter reports battery as 0xFF) |
| Monthly history | A zero entry is a month that was not recorded; the other entries are still readings (6.4, section 10) | Counting stops at the first zero from the oldest month | A module fitted less than 13 months ago publishes no history | #196 (Protocol refactor: semantic fixes) |
| Meter clock | Year 0 with weekday 0 means the clock was never set (6.4) | Accepts such a clock as valid when the day, month and time are in range | An unset clock is treated as a real one | Not tracked |
| Working days | Weekday 0 in the clock means open every day; any other value means Monday to Saturday (section 3) | Does not read the weekday byte. The read schedule defaults to Monday to Friday | The meter's working days are not known to the firmware | [#188](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/188) ([Feature]: Read meter weekdays and additional RF data; investigate listening-schedule configuration), by reading the wake-up profile, under #198 |
| Wake hours | 0 to 23, opening no later than closing (6.1) | Checks only that both are 0 to 23 | A reply with the hours the wrong way round is accepted | Not tracked |
| Meter ID | Bytes 32 to 41, ASCII stored reversed; byte 42 is a separate watchdog byte (6.1) | Reads bytes 32 to 42 forwards as a "meter type" string | The text reads backwards. Byte 42 joins it if it is printable; any other non-zero, non-printable byte empties the whole string. Byte 42 is 0 in every capture | #197 (Protocol refactor: new sensors from the existing 0x40 reply) |
| Alarms, leak, backflow and medium | The diagnostic word, leak threshold, leak days and backflow fields carry alarms and usage data (6.1, 6.4) | Not decoded | Not published. The "neither cold nor hot water" flag must not be read as gas | #197 (Protocol refactor: new sensors from the existing 0x40 reply) |

## Comments and user docs

| Item | Protocol | Our firmware | Effect | Planned |
| --- | --- | --- | --- | --- |
| Receive filter | Not part of the protocol | Both receive stages use a 58 kHz filter. `docs/FREQUENCY_CALIBRATION_SYSTEM.md` and `docs/MQTT_FIRMWARE.md` say 270 kHz, the value set at start-up | The user docs are wrong | #199 (Protocol refactor: documentation clean-up) |
| Code comments | Plain asynchronous framing; history at bytes 70 to 121 (section 3, 6.1) | Some comments describe a "1:3 encoding", a wider frequency correction than the 58 kHz filter allows and history at 66 to 117; a debug print starts at byte 66 | Misleading comments; the readings are not affected | Not tracked; [#224](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/224) (Rewrite the radian_trx-derived functions in src/core from the protocol description) replaces some of the functions they sit in |
