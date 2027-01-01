# Meter reply inventory and listening schedule

This is an inventory of the replies to the reads the firmware sends, not a
specification of every RADIAN product. The routine read is `0x40`. The other
reads are separate opt-in diagnostics: `0x6A` blocks 3 and 36 and `0x70`
frames 1, 7 and 8. They do not replace the routine read. Both builds use the
same parser and optional-read service.

The [read protocol](RADIAN_READ_PROTOCOL.md#evidence-and-status) defines the
evidence levels and statuses used below. Field meanings and encodings are in
its [field dictionary](RADIAN_READ_PROTOCOL.md#64-field-dictionary) and
[not-available table](RADIAN_READ_PROTOCOL.md#10-not-available-markers-and-0xff).
The inventory adds what the firmware actually does rather than repeating every
bit definition. An app-derived layout is not proof that all meter revisions
support it or that a field's physical meaning has been verified.

Offsets count from byte 0 of the decoded frame. `LE` means little-endian.
Evidence marked **app-only** is level 1 app-study evidence, not an on-air
confirmation. **Observed** means our own captures, level 1. **Verified** has
the meaning defined in the protocol page. For the optional reads, the
1 January 2027 capture is one 2020 EverBlu Cyble Enhanced water meter. It
confirms the reply lengths and selected values, not every field's meaning.
Frame 7 and frame 8 were also read as a pair and the 180 archive bytes matched
the individual reads. The earlier frame 7 and 8 report in
[PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165)
is a level 3 community claim, not another decoded capture. Gas and other
revisions need their own evidence.

In the tables, **published** means made available by the corresponding
firmware path, subject to configuration and successful validation. **Parsed
only** means read into a temporary structure but not published by that path.
**Raw** means retained as bytes or a raw integer, not converted to a physical
measurement. The optional-read paths are in
[`meter_extra_reads.cpp`](../../src/services/meter_extra_reads.cpp) and the
parsers are in [`radian_parser.cpp`](../../src/core/radian_parser.cpp).

## Envelope and errors

These bytes surround each data reply. The trailer starts at `L - 2`, so it
moves with the reply length. For `0x40` the payload starts immediately with
the leak threshold. The other replies have a status at byte 16.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 0 | 1 | Total length `L`, including envelope and CRC. Observed. | Used to receive the frame and locate the CRC. Optional parsers require the expected length. |
| 1 | 1 | Control byte. `0x11` is a data reply. Observed. | Checked by `radian_reply_is_from_meter()`. |
| 2 | 6 | Reader address echoed by the meter. Verified. | Checked by `radian_frame_is_from_meter()`. |
| 8 | 6 | Meter address. Verified. | Year and serial are checked. The first two bytes are not checked. |
| 14 | 1 | Observed as zero. Its meaning is unconfirmed. | Not interpreted. |
| 15 | 1 | Varies across generations. Its meaning is unconfirmed. Observed. | Not interpreted. |
| `L - 2` | 2 | CRC trailer. Observed. | Checked by `radian_validate_crc()` over the full frame. |

A one-byte error payload is separate from the full optional replies.
[`meter_extra_reads.cpp`](../../src/services/meter_extra_reads.cpp) reports a
short reply rather than publishing it. It rejects a full optional reply with
non-zero status: what that status means is unconfirmed. The length, sender
and CRC checks precede these parsers. See [frame validation](../FRAME_VALIDATION.md).

## Routine `0x40` reply

The full reply is 124 bytes. A 52-byte reply ends after byte 49 and has its CRC
at bytes 50 to 51: it has no optional tail. The table's CRC row is for the
full reply. Field-level checks and publication are in
`radian_parse_primary_data()`, `radian_parse_reply_status()` and
`radian_parse_monthly_history()` in the parser, followed by
[`parse_meter_report()`](../../src/core/cc1101.cpp) and
[`MeterHistory`](../../src/services/meter_history.cpp).

| Offset | Length | Field, units and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 2 | Leak threshold, LE pulses/hour. Layout verified, meaning app-only. Zero disables detection. | Parsed and published. |
| 18 | 4 | Cumulative index, LE pulses. Verified, including one gas capture. | Parsed and published as volume using pulse weight or the configured gas divisor. |
| 22 | 2 | Diagnostic flags. Values observed, individual meanings app-only. | Parsed. Seven alarms and daily leak and backflow flags are published. Other flags are logged. |
| 24 | 1 | Day of month. Verified. | Parsed into meter clock. |
| 25 | 1 | Month. Verified. | Parsed into meter clock. |
| 26 | 1 | Year minus 2000. Verified. | Parsed into meter clock. |
| 27 | 1 | Weekday, or zero. Meaning app-only. Zero with year zero was observed for an unset clock. | Used only to detect an unset clock, not as the weekday mask. |
| 28 | 1 | Clock hour. Verified. | Parsed into meter clock. |
| 29 | 1 | Clock minute. Verified. | Parsed into meter clock. |
| 30 | 1 | Clock second. Verified. | Parsed into meter clock. |
| 31 | 1 | Battery lifetime byte, normally months. Verified. The age-dependent past-life rule is app-only. | Published as months. `0xFF` becomes zero months and sets the past-life flag. Other age-dependent values are not reinterpreted. |
| 32 | 10 | Meter ID, reversed ASCII with NUL padding. Verified. | Parsed, reversed and published as meter type when printable. |
| 42 | 1 | Watchdog counter. Expected zero, other meaning unknown. App-only, zero observed. | Not separately interpreted. |
| 43 | 1 | Group. App-only, zero observed. | Not interpreted. |
| 44 | 1 | Opening hour in meter time. Verified. | Parsed and used for the wake window when valid. |
| 45 | 1 | Closing hour in meter time. Verified. | Parsed and used for the wake window when valid. |
| 46 | 1 | Pulse-weight code. Codes 4 and 5 verified, other defined codes app-only. | Parsed and used for volume conversion. The pulse weight is published. Unsupported codes fall back as described in [firmware differences](FIRMWARE_DIFFERENCES.md). |
| 47 | 1 | Product generation. Expected 1, app-only. Value 1 observed. | Not interpreted or checked. |
| 48 | 1 | Interrogation counter. Steps observed; wrap is inferred. | Parsed and published. |
| 49 | 1 | Configuration counter. Meaning app-only, values observed. | Not interpreted. |
| 50 | 4 | Backflow index, LE pulses. App-only. | Parsed and published when tail present. |
| 54 | 2 | Fourteen monthly backflow flags and two unused bits. App-only. | Not interpreted. |
| 56 | 13 | Leak days, oldest to newest past month. Each byte has a stored flag and a seven-bit day count. Verified ordering, flag meaning app-only. | Not interpreted. |
| 69 | 1 | Current month's leak days and stored bit. Verified ordering, flag meaning app-only. | Low seven bits parsed and published when tail present. |
| 70 | 52 | Thirteen LE cumulative monthly indexes, oldest first, in pulses. Verified. Zero means not recorded on this read, app-only. | Parsed, checked and published as history in pulses. |
| 122 | 2 | CRC of the full reply. Observed. | Checked. |

The primary parser rejects indexes above 1,000,000,000 pulses and wake hours
above 23. Reversed wake hours do not discard the reading but are not used for
the schedule. An invalid or unset clock is omitted rather than rejecting the
reading. History has its own bounds and ordering checks and can be discarded
while retaining the current index. The current index can also be rejected by
the history-based plausibility check. These are firmware checks, not proven
limits on every meter. See [frame validation](../FRAME_VALIDATION.md).

## `0x6A` block 3: wake profile

The 22-byte reply had status zero and matched frame 1's hours and mask on one
water meter. The weekdays are a reported configuration, not proof of actual
reception on each day. Byte 16 is the status and bytes 20 to 21 are the CRC.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 1 | Status. Zero observed; other meanings unconfirmed. | Parsed and required to be zero. |
| 17 | 1 | Opening hour in meter time. App layout and value observed. | Parsed, validated and published. |
| 18 | 1 | Closing hour in meter time. App layout and value observed. | Parsed, validated and published. |
| 19 | 1 | Weekday mask: bits 0 to 6 Monday to Sunday, bit 7 unused. App-only bit meanings, mask observed. | Low seven bits parsed and published as mask and weekday names. The reader schedule is unchanged. |
| 20 | 2 | CRC. Observed. | Checked. |

## `0x6A` block 36: current flow

One 23-byte reply returned zero and a later reply returned 14 while water was
in use. Neither establishes units, scaling or averaging period.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 1 | Status. Zero observed; other meanings unconfirmed. | Parsed and required to be zero. |
| 17 | 4 | Current-flow raw integer, LE. Layout app-only, values observed. Units and scaling unconfirmed. | Parsed and published as an unscaled integer. |
| 21 | 2 | CRC. Observed. | Checked. |

## `0x70` frame 1

The 129-byte reply was observed on one water meter. Its index and wake profile
matched the other reads. Other field layouts and meanings are app-only unless
the table says otherwise. `radian_parse_frame1()` parses the fields below.
The experimental diagnostic publishes only index, read counter, battery code
and pulse code. It does not replace a routine read.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 1 | Status. Zero observed. | Required to be zero. |
| 17 | 4 | Index, LE pulses. App layout, matching value observed. | Parsed and published raw. |
| 21 | 5 | Packed clock. App-only; bit layout in the field dictionary. | Parsed only. |
| 26 | 3 | Opening hour, closing hour and weekday mask. App layout, matching profile observed. | Parsed only. |
| 29 | 1 | Group. App-only. | Parsed only. |
| 30 | 1 | Medium code. App-only. | Parsed only. |
| 31 | 1 | Pulse-weight code. App layout, matching value observed. | Parsed and published raw. |
| 32 | 1 | Battery lifetime byte. App layout, matching value observed. | Parsed and published raw. |
| 33 | 2 | Leak threshold, LE pulses/hour. App-only. | Parsed only. |
| 35 | 3 | FDR start hour, day, period, turn factor and resolution. App-only. | Parsed only. |
| 38 | 3 | Enhanced alarm flags. App-only. | Parsed as an integer only, not decoded into flags. |
| 41 | 12 | Reversed ASCII meter ID. App-only for this layout. | Parsed only. |
| 53 | 1 | Interrogation counter. App layout, matching progression observed. | Parsed and published raw. |
| 54 | 1 | Configuration counter. App-only. | Parsed only. |
| 55 | 4 | Backflow index, LE pulses. App-only. | Parsed only. |
| 59 | 2 | Monthly backflow flags. App-only. | Parsed as an integer only. |
| 61 | 14 | Leak-day bytes and stored flags, current month first. App-only. | Copied raw only. |
| 75 | 4 | FDR global index, LE pulses. App-only. | Parsed only. |
| 79 | 48 | Newest FDR bytes. App-only. | Copied raw only. |
| 127 | 2 | CRC. Observed. | Checked. |

## `0x70` frame 7

The app layout is 135 bytes. A 137-byte variant was observed on one water
meter. `radian_parse_frame7()` accepts either. Except where noted, field
meanings are app-only. The full FDR service takes the settings, pulse code,
global index and archive bytes from this frame.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 1 | Status. Zero observed. | Required to be zero. |
| 17 | 4 | Index, LE pulses. Matching value observed. | Parsed only. |
| 21 | 1 | Medium code. App-only. | Parsed only. |
| 22 | 1 | Pulse-weight code. App-only for this layout. | Parsed and published as FDR metadata. |
| 23 | 3 | FDR start hour, day, period, turn factor and resolution. App-only. | Parsed and published as FDR metadata. |
| 26 | 3 | Enhanced alarm flags. App-only. | Parsed as an integer only. |
| 29 | 4 | Backflow index, LE pulses. App-only. | Parsed only. |
| 33 | 2 | Monthly backflow flags. App-only. | Parsed as an integer only. |
| 35 | 4 | FDR global index, LE pulses. App-only; value observed. | Parsed and published as FDR metadata. |
| 39 | 88 | Newer FDR bytes. App-only; bytes observed. | Copied raw and published as the newer part of the paired archive. |
| 127 | 6 | Water-intelligence monthly flags. App-only. | Copied raw only. |
| 133 | 2 | Extra bytes in the 137-byte variant, `13 00` on the observed meter. Meaning unconfirmed. | Not interpreted. Included in CRC. |
| 133 or 135 | 2 | CRC at 133 for the 135-byte variant or 135 for the 137-byte variant. The latter was observed. | Checked. |

## `0x70` frame 8

The 139-byte reply was observed on one water meter. Its battery and counters
were consistent with the routine reads. Other meanings are app-only.
`radian_parse_frame8()` parses the fields below. The full FDR service uses
the leak-day bytes and older archive bytes from this frame.

| Offset | Length | Field and evidence | Firmware |
| --- | ---: | --- | --- |
| 16 | 1 | Status. Zero observed. | Required to be zero. |
| 17 | 1 | Group. App-only. | Parsed only. |
| 18 | 1 | Battery lifetime byte. App layout, consistent value observed. | Parsed only. |
| 19 | 2 | Leak threshold, LE pulses/hour. App-only, value observed. | Parsed only. |
| 21 | 1 | Interrogation counter. App layout, consistent progression observed. | Parsed only. |
| 22 | 1 | Configuration counter. App-only, value observed. | Parsed only. |
| 23 | 14 | Leak-day bytes and stored flags, current month first. App-only; bytes observed. | Copied raw and published as FDR metadata. |
| 37 | 92 | Older FDR bytes. App-only; bytes observed. | Copied raw and published as the older part of the paired archive. |
| 129 | 4 | Time-of-use index, LE pulses. App-only, value observed. | Parsed only. |
| 133 | 4 | Billing index, LE pulses. App-only, value observed. | Parsed only. |
| 137 | 2 | CRC. Observed. | Checked. |

## FDR, alarms and unresolved data

The FDR is one archive with a configured monthly, weekly, daily or hourly
period, not four separate archives. Its settings and the possible sample
widths, depths, scaling and overflow markers are described in
[sections 8.1 and 8.3](RADIAN_READ_PROTOCOL.md#81-what-is-stored). The
firmware publishes the 180 bytes as Base64, older frame 8 bytes first, with
settings and leak-day bytes as metadata. It does not turn them into dated
consumption values or publish daily/hourly statistics. Zero samples require
the stored flag and interval date to distinguish a real zero from missing
data. The capture checks the byte assembly, not those interpretations.

The routine read publishes its daily leak and backflow flags, current leak
days, threshold and backflow index. Past leak days and monthly backflow flags
are not published. Enhanced alarms in frames 1 and 7 and water-intelligence
flags in frame 7 are parsed or copied but not exposed. Frame 8's time-of-use
and billing indexes are parsed but not exposed. These are candidates for
separate work, not evidence that each applies to every medium. Gas leak and
backflow support remains unconfirmed.

Current flow needs a controlled comparison with a known flow rate before it
can be given units. The two extra frame 7 bytes need more independent captures
before assigning a meaning. The 135-byte variant, daily and hourly FDR and
other product revisions have not been verified by our captures. Do not treat
unexplained bytes or reserved sample values as measurements.

## Can the meter's listening schedule be changed?

**Daily hours: possible on at least an older Cyble RF, not demonstrated on
our meter.** The [2007 Cyble RF technical file](<../datasheets/itron/source/CYBLE-RF-MAJ-2007 DOSSIER TECHNIQUE English Translation.pdf>)
states that the daily listening window is programmable. It describes defaults
and a recommended 12-hour window for that product [doc-only, level 1]. It
does not establish the method, permissions or supported settings for every
EverBlu Cyble Enhanced revision. The
[Enhanced brochure](<../datasheets/itron/source/EverBlu Cyble Enhanced Brochure, English.pdf>)
describes on-request reads during working hours and fixed-network collection
but does not establish that its hours can be changed [doc-only, level 1].

**Weekdays: not established.** The 2007 technical file describes Monday to
Saturday availability for its Cyble RF; it does not demonstrate a changeable
weekday mask [doc-only, level 1]. The newer read layout has a mask [app-only,
level 1]. Our 1 January 2027 block 3 and frame 1 reads reported Monday to
Saturday and 06:00 to 18:00 in meter time on one water meter [observed,
level 1]. Those are reads of one existing profile. They do not show that
Sunday can be enabled or that the reported profile was changed. A reader's
own schedule and unsuccessful reads are not proof of the meter's settings.

**Requirements and consequences remain unknown.** Public evidence here does
not establish access requirements, an authorised configuration procedure,
whether the original settings can be restored or effects on utility
collection. A longer listening window may affect battery life: the 2007
file's lifetime calculation assumes a 12-hour Monday-to-Saturday window and
one interrogation per day [doc-only, level 1]. It does not quantify the cost
of a different schedule. Meter time is not necessarily local time. Correcting
the clock and changing the configured listening window are different actions.

No write or on-air configuration test is authorised by this finding. Any
future proposal needs separate approval, a suitable owner-authorised bench
meter and an RF-shielded setup. It must identify the product and revision,
establish access and restoration arrangements with the responsible utility
or manufacturer, assess battery and collection effects and preserve unrelated
settings. Only after explicit approval could a test compare the profile before
and after and check reception in the newly enabled period. Do not experiment
on installed utility billing meters.
