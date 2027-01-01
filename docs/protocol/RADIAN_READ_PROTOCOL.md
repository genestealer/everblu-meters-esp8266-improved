# RADIAN read protocol for Itron EverBlu Cyble modules

Status: published in v3.8.0 ([#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)). Researched on 30 November 2026, then derived again independently from the same evidence on 28 December 2026. Where the two differ, this version follows the second.

This note describes how an Itron EverBlu Cyble or Cyble Enhanced radio module is read over the 433 MHz RADIAN link: addressing, the read commands, frame layouts, field sizes, byte order and what "not available" values such as `0xFF` mean. It covers reading only. It is written in this project's own words (see [LEGAL_NOTICE.md](../LEGAL_NOTICE.md#protocol-research-in-this-repository)). The radio layer itself (wake-up, line coding, CRC and timing) is checked source by source in [RADIO_LAYER.md](../../research/2026-11-30_radio-layer-prior-art/RADIO_LAYER.md); section 3 here summarises it. Where this project's firmware differs from the protocol is listed in [FIRMWARE_DIFFERENCES.md](FIRMWARE_DIFFERENCES.md).

The [reply field inventory](RADIAN_FIELD_INVENTORY.md) maps the reads this firmware sends to its parsers and published data. It also records the evidence and limits on changing the meter's listening schedule.

## Evidence and status

Evidence comes in three levels:

- **Level 1**: the study of Itron's Android meter-reading apps (a driver service and a configuration tool), radio captures we decoded ourselves and official Itron, Actaris or regulator documents. The two versions of the driver service that were studied define the protocol identically, so they count as one source. The configuration tool builds no frames itself, so it is a second source only for its own display rules.
- **Level 2**: other people's code and decoders: `radian_trx`, the projects descended from it, rtl_433's RADIAN decoder and the constants our firmware inherited from them. They count as one source.
- **Level 3**: wikis, forums, issue comments and contributors' own reports.

Every fact carries one of these statuses:

- **verified**: two independent level-1 sources, or one level-1 source plus our own capture decode.
- **observed**: our own capture decodes only. The captures are named.
- **app-only**: the app study only.
- **doc-only**: one official document only.
- **community claim**: level 2 or level 3 support only.
- **unconfirmed**: an inference or hypothesis with no direct support. Treat it as a question, not an answer.

The evidence named in tags:

- **apps**: the app study. Nothing from the apps is reproduced here.
- **our captures**: frames received by this project's firmware from three 2020 EverBlu Cyble Enhanced water meters (the fixtures in [test/fixtures/meter_frames/](../../test/fixtures/meter_frames/)) and the frames posted in issues #32 (gas) and #170, decoded by us.
- **2016 capture**: the raw recording of a real Itron handheld reading 74 meters, attached to the Maison Simon wiki in 2016 and recovered from the Wayback Machine. Decoded independently three times with a UART decoder and CRC-16/KERMIT: 251 frames pass the CRC as decoded and 31 more once the final stop bits cut off by the recording are restored, 282 in all.
- **Sontex capture**: one RADIAN reply from a Sontex device, captured for rtl_433 (C2).
- **PR #165**: its author reports reading frames 7 and 8 from his own meter. The frames in the PR are synthetic, built for tests, so they are not evidence about meters. Community claim.
- IDs such as **C1** or **P1** refer to [SOURCES.md](../../research/2026-11-30_radio-layer-prior-art/SOURCES.md) in the radio-layer folder. Other sources are in this folder's [SOURCES.md](SOURCES.md).

A tag such as "[app-only]" or "[observed: 2016 capture]" follows each fact. Where a table has a status column or a status line, it applies to every row.

## Conventions

- "Byte n" counts from 0 in a decoded frame (after line decoding), so byte 0 is the length byte. These are the offsets in the field table in `src/core/radian_parser.h`.
- "Payload offset p" counts from the first byte after the 16-byte envelope, so payload offset p is byte 16 + p.
- Integers inside payloads are unsigned and little-endian (least significant byte first) unless stated otherwise [verified: apps, our captures, 2016 capture].
- Bit 0 is the least significant bit of a byte. A field that spans bytes continues from bit 7 of one byte into bit 0 of the next [verified: apps, our captures, 2016 capture].
- Meter codes in examples (`99-1234567`) are made up.

## 1. Where the Itron apps fit

The Itron apps do not drive a radio. They pass each request to a separate Itron radio unit over Bluetooth (the driver service can also use a network socket) and get the reply payload back [app-only]. They hand the radio unit the meter's 6-byte address, a wake-up duration (2.0, 2.5 or 3.0 s; 2.0 s is the normal value), an exchange time (default 1.4 s) and the command payload. The reader's own on-air address is not among them [app-only].

So the apps describe the commands and the reply payloads (sections 2 and 5 to 11) but not the on-air envelope, CRC, preamble or line coding. Those come from captures (sections 3 and 4).

## 2. Addressing

### 2.1 Meter address

A meter is addressed by six bytes built from its product code and serial number [verified: apps, our captures, 2016 capture]:

| Address byte | Content |
| --- | --- |
| 0 | `0x00` |
| 1 | Product code (2.2) |
| 2 | Year: the first two digits of the serial as a binary number (`99` gives `0x63`) |
| 3 to 5 | The remaining seven digits as a 24-bit binary number, **big-endian** |

- The serial is 9 digits: a 2-digit year and a 7-digit number. So the number is at most 9 999 999, although the 3-byte field could hold 16 777 215 [app-only].
- The printed meter code `YY-NNNNNNN-SSS` adds a check value `SSS`. It is a CRC-8 (polynomial `0x07`, initial value 0, no reflection) over address bytes 2, 3 and 4, XORed with address byte 5 and written as three decimal digits [app-only: configuration tool]. It gives the right value for a real label quoted on the Maison Simon wiki [community claim for the label]. The example code `16-0039185-107` once used in this project's own docs and tests fails the check (it gives 117) because it was made up. The check value is never sent on air. A reader can use it to catch a mistyped meter code.
- Big-endian is an exception here: integers inside payloads are little-endian.
- The apps match a reply to the meter they asked for by rebuilding the serial from address bytes 2 to 5. Bytes 0 and 1 are not compared [app-only]. How a meter decides that a request is meant for it is [unconfirmed].

Example: the made-up meter code `99-1234567-174` gives address `00 45 63 12 D6 87` (`0x12D687` = 1234567). It passes the check: the CRC-8 of `63 12 D6` is `0x29`, XOR `0x87` gives `0xAE` = 174.

### 2.2 Product codes

| Code | Family | Status |
| --- | --- | --- |
| `0x45` | Cyble RF: water and gas Cyble, Cyble Basic and Cyble Enhanced | verified: apps, our captures (water and gas), 2016 capture |
| `0x4A` | Pulse RF and Pulse Enhanced | app-only |
| `0x55` | UltraMaxx and heat option board | app-only |
| `0x70` | Intelis | app-only |

There is no separate gas product code [verified: apps, #32]. Our firmware always sends `0x45`. Whether a Pulse module would answer a request addressed with `0x45` is [unconfirmed].

The Sontex reply starts each address with `4D EE`, the M-Bus manufacturer code for Sontex [observed: Sontex capture]. So address bytes 0 and 1 may be a manufacturer or vendor field that Itron fills with `00 45`. That is a hypothesis only [unconfirmed]. It does not change how addresses are built.

### 2.3 The reader's address

A request carries a second 6-byte address, the reader's. The meter copies it into the first address of its replies [observed: 2016 capture, our captures]. The real handheld in the 2016 capture used `00 45 20 0A 50 14` in all 147 good frames it sent [observed: 2016 capture]. Our firmware sends the same bytes, inherited from community code. Our meters answer them. The apps never send a reader address: the Itron radio unit adds its own [app-only]. Whether a meter answers any other reader address is [unconfirmed].

### 2.4 Module generations

The apps choose how to read a module from its family and its serial [app-only]:

- A Cyble counts as "new generation" when its serial year is 11 or later, or when its serial falls in a short list of 2008 to 2010 ranges (the list is not reproduced here).
- A Pulse module counts as "new generation" when its year is 13 or later, or when its year is 11 or 12 and the last six digits of its serial are 100000 or more.
- For new-generation modules the apps include the 7-byte time field (5.2) in read requests. To older modules they send only `0x40`, `0x41` and `0x43` (without the time field), never `0x70` or `0x6A`.

Itron's 2010 notes date a new generation of EverBlu Cyble from production in February 2010 [doc-only: Itron 2010 notes].

### 2.5 Groups and broadcast

Each module stores a one-byte group number (`0x40` reply byte 43). The radio unit can send one request naming up to eight meters and collect their replies in turn [app-only]. The group number is 0 in every reply we hold [observed: our captures, 2016 capture]. Whether it decides which meters answer is [unconfirmed]. No broadcast or wildcard meter address appears in the apps [app-only].

## 3. Radio layer (summary)

**What the official documents cover.** Itron, Actaris and regulator documents give the carrier, FSK modulation, the 2400 bit/s rate, the radiated power, the meter's wake check (10 ms every 2 s) and its listening window. Character framing, stop bits, the preamble, the sync sequence, the envelope bytes and the CRC come only from our own capture decodes. The timings between frames rest on community sources. Details and every source for this section are in [RADIO_LAYER.md](../../research/2026-11-30_radio-layer-prior-art/RADIO_LAYER.md).

| Item | Value | Status |
| --- | --- | --- |
| Carrier | 433.82 MHz nominal, FSK, radiated power 10 mW or less | verified: P1, P7, ANATEL |
| Frequency drift | Meters and CC1101 boards both drift. Users have needed offsets of over 100 kHz (#158) | community claim |
| Deviation | About ±5 kHz, measured as 4.8 to 5.4 kHz from the spectrum screenshot of the 2016 recording. No document gives it. Our firmware uses 5.16 kHz (CC1101 `DEVIATN` = `0x15`) | observed: 2016 capture (one screenshot) |
| Bit rate | 2400 bit/s both ways. Our meters send about 0.4 % slow (about 2391 bit/s) | verified: ANATEL, 2016 capture; observed: our captures |
| Line coding | NRZ, with no Manchester coding or whitening. Idle and stop bits are mark (1) | observed: 2016 capture, our captures, Sontex capture |
| Character framing | 1 start bit (0), 8 data bits least significant bit first, no parity, then mark until the next start bit | observed: 2016 capture, our captures, Sontex capture |
| Stop bits from the reader | The handheld leaves 3 mark bits between bytes (2613 of 2624 gaps). Our firmware sends 3 by default (2 as an option). Whether a meter accepts 2 is [unconfirmed]; C1 says 2 and 2.5 also work | observed: 2016 capture; community claim: C1 |
| Stop bits from the meter | About 2 mark bits plus a short idle: 11.2 bit times per byte on our meters, 11.0 on most 2016 modules, 11.7 on 2005 and 2006 modules. A receiver must resynchronise on every start bit | observed: our captures, 2016 capture, Sontex capture |
| Meter preamble | About 80 alternating bits (34 ms), then about 34 zero bits and 34 one bits, then the first start bit. The Sontex reply used 80, 37 and 41, so a receiver should not insist on exact counts | observed: 2016 capture, Sontex capture |

The exchange:

1. **Wake-up.** The reader sends about 2 s of alternating bits [verified: 2016 capture, apps]. The module listens for 10 ms every 2 s [verified: P1 and other Itron documents]. Our default is 616 bytes of `0x55`, about 2.05 s. That the exact figure is 4928 bits is a [community claim: C1].
2. **Request.** In the 2016 capture about 30 ms pass between the end of the wake-up and the request, with a mark run of about 14.4 ms just before its first start bit [observed: 2016 capture]. Our firmware sends its sync (`0101`, 34 zeros, 34 ones) straight after the wake-up, a pattern inherited from community code [community claim: C1, C3]. Whether the gap matters is [unconfirmed].
3. **Meter acknowledgement.** An 18-byte frame (envelope and CRC, no payload, control byte `0x06`) [observed: 2016 capture]. Older modules put `0x0A` in its byte 15 and newer ones `0x06` (4.1). On our meters it carries the reader address first and the meter address second, as a data reply does, with byte 15 `0x06` [observed: debug log of our three meters, 31 December 2026]. When it arrives late, in the window meant for the data frame, our firmware checks it and, if it passes, listens again for the data frame. With debug logging on it also checks the acknowledgement in its own window and logs it; that check never fails a read. The 2017 `radian_trx` timing comment puts its end about 190 ms after the request [community claim: C3]. No capture we hold measures the times between frames.
4. **Data.** The meter then sends its reply. For a 124-byte reply the bytes alone last about 580 ms, or about 642 ms with the preamble and sync [observed: framing measured, duration computed]. The gap of about 110 ms after the acknowledgement is a [community claim: C3].
5. **Reader acknowledgement.** The 2016 handheld sends an 18-byte acknowledgement (control byte `0x06`, bytes 14 and 15 `00 0A`) after a good data frame, but only to older modules. 54 of the 55 older modules that sent good data got one. None of the 8 newer modules did. When it had not received an older module's data, the handheld sent the request again and the meter answered again, so the acknowledgement works as a receipt [observed: 2016 capture]. Our firmware never sends it. Newer modules, our meters among them, answer normally without it [observed: 2016 capture, our captures]. What an older module does without it is [unconfirmed].

**Compatibility.** Seen working on modules from 2014 and 2020; modules from 2011 onwards should behave the same. Older modules are untested: the official handheld sends them an extra acknowledgement after the data frame that this firmware does not.

Retries: the handheld sent 1 to 3 requests to a meter that did not answer before moving on [observed: 2016 capture]. The apps repeat a whole read, wake-up included, when it fails [app-only].

Listening window:

- **Daily hours.** Two bytes give the opening and closing hour (0 to 23, meter time). They are bytes 44 and 45 of the `0x40` reply and the first two bytes of the wake-up profile in frames 1 and 10 [verified: apps, our captures, 2016 capture]. Our meters send 6 and 18. In the 2016 capture 54 of 64 modules send 7 and 19, 9 send 0 and 0 and one sends 6 and 18 [observed: 2016 capture]. Modules fitted to a meter leave the factory set to 6h00 to 18h00; modules supplied on their own are set to 0h00 to 24h00 [verified: P1, Itron 2010 notes]. The configuration tool treats equal hours as "no daily limit", so 0 and 0 probably means that [unconfirmed]. The apps also expect the opening hour to be no later than the closing hour [app-only].
- **Weekly mask.** Newer frames carry a one-byte weekday mask: bit 0 Monday to bit 6 Sunday open, bit 7 unused [app-only]. It is not in the `0x40` reply.
- **Weekday byte of the `0x40` clock.** The apps read 0 there as "open every day" and any other value (the weekday, 1 = Monday to 7 = Sunday) as "open Monday to Saturday" [app-only]. Weekday 0 together with year byte 0 means the clock was never set (6.4) [observed: 2016 capture]. Every capture of our meters carries the real weekday [observed: our captures]. For modules made before 2010 Itron documents give Monday to Saturday [verified: P1, Itron 2010 notes]. A 2010 Itron note planned five days in seven for modules fitted from about April 2010, without saying which five [unconfirmed: one document, a plan]. Users report no replies at weekends (E1, E4) [community claim]. Whether our meters answer on a Sunday has not been tested [unconfirmed].
- **Meter clock.** The module keeps its own clock, so the window is in the module's time [verified: P1, apps]. One user's meter read an hour behind local time in summer and matched it in winter (#158) [community claim], which fits a clock kept in standard time [unconfirmed].

## 4. Frame envelope and CRC

The Itron radio unit builds and checks the envelope, so the apps never see bytes 0 to 15 or the CRC [app-only]. The layout below comes from captures.

### 4.1 Layout

| Byte | Size | Request (reader to meter) | Reply (meter to reader) | Status |
| --- | --- | --- | --- | --- |
| 0 | 1 | Length L: every byte including this one and the CRC | Same | observed: 2016 capture, our captures, Sontex capture |
| 1 | 1 | Control: `0x10` | `0x11` for data, `0x06` for an acknowledgement | observed: 2016 capture, our captures; Sontex capture (`0x11` only) |
| 2 to 7 | 6 | Meter address (2.1) | Reader address, echoed | verified: apps, captures |
| 8 to 13 | 6 | Reader address (2.3) | Meter address | verified: apps, captures |
| 14 | 1 | `0x00` | `0x00` | observed: 2016 capture, our captures, Sontex capture |
| 15 | 1 | `0x0A` | Varies, see below | observed: 2016 capture, our captures, Sontex capture |
| 16 to L-3 | L-18 | Command payload (section 5) | Reply payload (section 6) | verified: apps, captures (payload starts at byte 16) |
| L-2, L-1 | 2 | CRC, least significant byte first | Same | observed: 2016 capture, our captures, Sontex capture |

**Byte 15.** Status for the table: observed.

| Frame | Byte 15 | Seen in |
| --- | --- | --- |
| Request from the reader | `0x0A` | all 88 handheld requests in the 2016 capture; every request from our firmware |
| Reader's final acknowledgement | `0x0A` | 59 in the 2016 capture |
| Meter acknowledgement, older modules (serial years 05 to 10) | `0x0A` | 63 in the 2016 capture |
| Meter acknowledgement, newer modules (one late-2010 serial and years 11 to 13) | `0x06` | 8 in the 2016 capture (4 of them pass the CRC only once the cut-off stop bits are restored); our three meters (debug log) |
| Meter data frame, older modules | `0x0A` | 59 in the 2016 capture |
| Meter data frame, newer modules | `0x01` | 5 in the 2016 capture; every frame from our meters; the #32 gas frame |
| Sontex data frame | `0x0B` | the Sontex capture |

- An earlier description of the 2016 recording gave `00 28` for request bytes 14 and 15. That is the same bits read two positions off (`0x0A` shifted left by two).
- The split between older and newer modules matches Itron's 2010 notes on a new generation [doc-only: Itron 2010 notes]. It is not simply the apps' generation rule (2.4): one module that the rule calls old answers like a newer one, or the reverse [observed: 2016 capture]. What byte 15 means is [unconfirmed]. A reader should not check it.
- **Byte 1.** C1 calls it a control byte. The 2016 capture shows `0x10` in requests, `0x06` in acknowledgements and `0x11` in data frames. The Sontex reply also carries `0x11`, so these look like RADIAN link-layer codes rather than Itron's own. No other value is known [unconfirmed].
- **Lengths.** `0x40` request 19 bytes (`0x13`); `0x70` request 29 bytes (`0x1D`); acknowledgement 18 bytes (`0x12`); full `0x40` reply 124 bytes (`0x7C`). Other reply lengths are in 6.3.

### 4.2 CRC

| Property | Value |
| --- | --- |
| Algorithm | CRC-16/KERMIT (polynomial `0x1021`, processed reflected as `0x8408`) |
| Initial value, final XOR | `0x0000`, `0x0000` |
| Input and output reflected | Yes |
| Check value | ASCII `123456789` gives `0x2189` |
| Coverage | Bytes 0 to L-3, length and control bytes included |
| Order on air | Least significant byte first (`0x2189` is sent as `89 21`) |

Status: observed. It checks on 290 frames from three independent captures with no failures: 282 from the 2016 capture, every complete frame from our meters and the Sontex reply. The worked frames in C1 agree [community claim]. The apps contain no RADIAN CRC [app-only]. The CRC is computed on the bytes before line coding.

### 4.3 Worked example

A `0x40` read of the made-up meter `99-1234567`, as our firmware builds it:

```text
13 10 00 45 63 12 D6 87 00 45 20 0A 50 14 00 0A 40 48 E6
```

`13` is the length (19), `10` a request, then the meter address, the reader address, `00 0A`, the command `40` and the CRC `0xE648`, low byte first.

## 5. Read commands

### 5.1 Overview

| Code | Purpose | Request payload | Reply payload | Reply L | Status |
| --- | --- | --- | --- | --- | --- |
| `0x40` | Full legacy reading: index, alarms, clock, battery, identity, wake hours, counters and an optional tail with backflow, leak days and 13 monthly indexes | 1 byte, or 8 with the time field | 34 bytes, or 106 with the tail | 52 to 124 | verified: apps, our captures, 2016 capture |
| `0x41` | Index and diagnostic word only | 1 or 8 | 7 | 25 | app-only |
| `0x43` | Meter clock only | 1 or 8 | 8 | 26 | app-only (the apps never send it) |
| `0x6A` | Selected data blocks (5.4) | 11 + number of blocks | 1 + the blocks' sizes, at most 126 | 18 + payload | app-only |
| `0x70` | One predefined frame, 0 to 10 (6.2) | 11 | See 6.3 | See 6.3 | app-only |

- The four tail items of the `0x40` reply are optional in the apps' frame definition, so shorter replies would also be valid [app-only]. Every reply we hold carries the full 106 bytes [observed: our captures, 2016 capture].
- Older modules (2.4) are read with `0x40`, `0x41` and `0x43` only [app-only].
- A full FDR read (section 8) is two separate exchanges, frame 7 then frame 8, each with its own wake-up [app-only].

### 5.2 Request payloads

`0x40`, `0x41` and `0x43`:

| Payload offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | Command code |
| 1 | 7 | Optional time field |

`0x70`:

| Payload offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | `0x70` |
| 1 | 7 | Time field, all zero |
| 8 | 2 | Access field |
| 10 | 1 | Frame number, 0 to 10 |

`0x6A`:

| Payload offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | `0x6A` |
| 1 | 7 | Time field, all zero |
| 8 | 2 | Access field |
| 10 | 1 | Number of blocks n |
| 11 | n | Block IDs, one byte each (5.4) |

Status of all three layouts: app-only. The bare 1-byte `0x40` form is verified: all 88 handheld requests in the 2016 capture use it, as our firmware does. Our meters answer it.

**Time field.** Seven bytes. All zero means "do not set the clock" [app-only]. Any non-zero byte asks the meter to set its clock. A reader must therefore always send seven zero bytes in `0x70` and `0x6A`. In `0x40`, `0x41` and `0x43` it must either leave the field out or send it as zeros. How a meter treats a partly non-zero field has not been tested [unconfirmed]: treat any non-zero byte as a clock change.

**Access field.** Two bytes. The Itron apps do not normally send zero here: they fill in a value of their own. A meter can refuse a request with error code 7 or 8 (5.5) [app-only]. One EverBlu Cyble water meter accepted zero for individual reads of `0x6A` blocks 3 and 36 and `0x70` frames 1, 7 and 8 [observed: 2027-01-01]. The PR #165 author also reports successful FDR reads [community claim]. Whether other meters require access values is [unconfirmed]. The field is not described further here.

### 5.3 Short replies (`0x41`, `0x43`)

No reply to either has been captured. Both layouts are app-only.

`0x41` reply:

| Byte | Size | Field |
| --- | --- | --- |
| 16 | 1 | Frame code, meaning [unconfirmed] |
| 17 to 20 | 4 | Index, uint32 LE (6.4) |
| 21 to 22 | 2 | Diagnostic word with its two bytes swapped compared with `0x40`: byte 21 holds bits 8 to 15, byte 22 bits 0 to 7 |

`0x43` reply:

| Byte | Size | Field |
| --- | --- | --- |
| 16 | 1 | Frame code, meaning [unconfirmed] |
| 17 to 23 | 7 | Meter clock, in the same format as `0x40` bytes 24 to 30 |

### 5.4 Block IDs for `0x6A`

The reply payload is a one-byte status followed by the requested blocks in the order requested, back to back with no headers. The apps refuse a request whose reply would exceed 126 bytes, status included, for a Cyble [app-only]. Single-block reads of block 3 (L = 22) and block 36 (L = 23) returned status 0 and matched the layouts below on one EverBlu Cyble water meter [observed: 2027-01-01]. IDs are decimal and sizes are in bytes. The remaining block layouts are [app-only].

| ID | Size | Block |
| ---: | ---: | --- |
| 0 | 4 | Index |
| 1 | 5 | Meter clock, packed (6.4) |
| 2 | 17 | Extended meter ID (ASCII) |
| 3 | 3 | Wake-up profile: opening hour, closing hour, weekday mask |
| 4 | 1 | Group |
| 5 | 2 | Medium type, pulse value |
| 6 | 1 | Battery lifetime |
| 7 | 2 | Leak threshold |
| 8 | 2 | Leak tolerance: days per month, months per year |
| 9 | 3 | FDR settings |
| 10 | 2 | Peak threshold |
| 11 | 1 | Peak period |
| 12 | 4 | Volume-above-threshold settings |
| 13 | 4 | Volume-below-threshold settings |
| 14 | 1 | Meter-blocked delay |
| 15 | 12 | Time-of-use settings |
| 16 | 8 | Customer billing settings |
| 17 | 7 | Irrigation settings |
| 18, 19 | | Not described here. Never request |
| 20 | 3 | Enhanced alarms |
| 21 | 12 | Meter ID (ASCII) |
| 22 | 2 | Interrogation counter, configuration counter |
| 23 | 6 | Backflow |
| 24 | 14 | Leak days and "stored" flags, current month and 13 before |
| 25 | 52 | FDR global index and the newest 48 FDR bytes |
| 26 | 28 | FDR global index and the newest 24 FDR bytes |
| 27 | 92 | FDR global index and the newest 88 FDR bytes |
| 28 | 92 | The older 92 FDR bytes |
| 29 | 6 | Water-intelligence monthly flags |
| 30 | 2 | Highest peak |
| 31 | 7 | Volume above threshold reading |
| 32 | 7 | Volume below threshold reading |
| 33 | 8 | Time-of-use and customer billing indexes |
| 34 | 4 | Time-of-use index 2 |
| 35 | 16 | Event log (8 packed dates) |
| 36 | 4 | Current flow (section 9) |
| 37 | 25 | Peak table |
| 38 | 99 | Irrigation volume FDR |
| 39 | 96 | Irrigation threshold FDR |

On a Pulse module blocks 20 to 39 are numbered from the top down instead (255 for enhanced alarms down to 236). IDs 20 and 21 mean other things there [app-only]. So the product code must be known before asking for block 20 or above.

### 5.5 Error replies

For `0x70` and `0x6A` a meter can answer with a one-byte payload instead of the frame. The apps read that byte as an error code [app-only]. The meanings below are in our own words:

| Code | Meaning |
| ---: | --- |
| 0 | Accepted |
| 1 | The request has the wrong length |
| 2 | The module does not know a requested block |
| 3 | Unspecified error |
| 4 | The module does not know the requested frame |
| 5 | The request does not suit this product |
| 6 | The module is in the wrong state for the request |
| 7 | Refused: access field missing |
| 8 | Refused: access field wrong |
| 9 | Nothing to return |

- `0x40`, `0x41` and `0x43` have no error reply: a one-byte answer to them is simply a failed read [app-only].
- No capture shows a meter sending an error code [unconfirmed].
- The first byte of every normal `0x70` and `0x6A` reply is a status byte, which the apps store without checking. Whether it uses the same table, with 0 for success, is [unconfirmed]. The PR #165 author reports that his frames 7 and 8 carried status 0 [community claim].

### 5.6 What the Itron tools read

Status: app-only.

| Module type | Read |
| --- | --- |
| Cyble or Pulse, older generation | `0x40` |
| Cyble Basic, new generation (2.4) | `0x70` frame 1, then frame 0 |
| Cyble Enhanced and Pulse Enhanced | `0x70` frame 0, then frame 3 |
| On request, for the event log or FDR history | `0x70` frame 6, or frames 7 then 8 |

The apps never send `0x40` to a module they class as new generation: they read frame 1 and build the `0x40` data from it [app-only]. New-generation modules with serial years 13 and 20 still answer a bare `0x40` with a full 124-byte reply [observed: 2016 capture, our captures]. Our meters are EverBlu Cyble Enhanced modules. Whether every new-generation Basic module answers `0x40` is [unconfirmed] (#156).

### 5.7 Commands this project never sends

This project only reads. Routine reads send a bare `0x40`. Opt-in manual reads can also send `0x70` frames 1, 7 and 8 and `0x6A` blocks 3 and 36, one block per request, each with the time and access fields zero ([#198](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/198)). The send allow-list permits only those forms.

The apps define the command codes below [app-only]. Only those marked "read" may be sent, in the forms in 5.2 only: time and access fields as described there, never frame 0 and never blocks 18 or 19. These rules apply to Cyble and Pulse modules (product codes `0x45` and `0x4A`) only. This project never reads heat or Intelis modules.

**Never send any other code.** The other codes change a meter. Between them they can set its clock, overwrite its index or settings, erase its stored history, reset it, switch it into a programming mode or rewrite its firmware. Sent by mistake, they can change the billing data a utility relies on, wipe history or leave the meter unable to work. They are listed only so that a guard can refuse them. Their request layouts are deliberately not described.

| Code | Product family | Class |
| --- | --- | --- |
| `0x40` | Cyble and Pulse | read |
| `0x41` | Cyble and Pulse | read |
| `0x43` | Cyble and Pulse; heat | read |
| `0x6A` | Cyble and Pulse; Intelis | read |
| `0x70` | Cyble and Pulse; Intelis | read |
| `0x3E` | Heat | read |
| `0x5C` | Heat | read |
| `0x5D` | Heat | read |
| `0x5E` | Heat | read |
| `0x3C` | Cyble | privileged read |
| `0x37` | Cyble and Pulse | manufacturing/test write |
| `0x44` | Cyble and Pulse | write |
| `0x71` | Cyble and Pulse | write |
| `0x69` | Cyble and Pulse; Intelis | write, reset |
| `0x42` | Cyble and Pulse; heat | time set |
| `0x48` | Cyble and Pulse | configure |
| `0x4D` | Cyble and Pulse | configure |
| `0x5B` | Heat | configure |
| `0x65` | Cyble | configure |
| `0x66` | All | mode control |
| `0x4A` | Cyble and Pulse | reset |
| `0x38` | Cyble | flash write |
| `0x6C` | Cyble | part of the firmware-update sequence |
| `0x6E` | Cyble | programming mode |

`0x40` is one bit away from `0x41`, `0x42`, `0x44` and `0x48` and two bits away from `0x4A`, so a single flipped bit can turn a read into a clock change, an index write or a configuration change. A guard must allow exact command bytes and exact request lengths (19 bytes for a bare `0x40`), not a range of codes.

## 6. Reply layouts

Offsets are frame bytes (envelope included). Field types are in 6.4.

### 6.1 `0x40` reply

| Bytes | Size | Field | Type | Status |
| --- | --- | --- | --- | --- |
| 16 to 17 | 2 | Leak threshold | uint16 LE, pulses per hour | layout verified; meaning app-only |
| 18 to 21 | 4 | Index | uint32 LE, pulses | verified: apps, our captures, #32 |
| 22 to 23 | 2 | Diagnostic word | 16 flags (6.4) | bit meanings app-only; values observed |
| 24 to 30 | 7 | Meter clock | day, month, year - 2000, weekday, hour, minute, second | verified |
| 31 | 1 | Battery lifetime | months left (6.4, section 10) | verified: apps, configuration tool, our captures |
| 32 to 41 | 10 | Meter ID | ASCII, stored reversed | verified |
| 42 | 1 | Watchdog counter | expected 0; no other meaning is known | app-only; observed 0 in 77 frames |
| 43 | 1 | Group | 2.5 | app-only; observed 0 in 77 frames |
| 44 | 1 | Opening hour | 0 to 23 | verified |
| 45 | 1 | Closing hour | 0 to 23 | verified |
| 46 | 1 | Pulse value | pulse weight code (6.4) | verified (codes 4 and 5) |
| 47 | 1 | Product generation | the apps expect 1 | app-only; observed 1 in 77 frames |
| 48 | 1 | Interrogation counter | radio reads, 8 bits | verified (steps by one per read) |
| 49 | 1 | Configuration counter | count of radio configurations, 8 bits | app-only; observed 0 to 13 |
| *Optional tail* | | | | |
| 50 to 53 | 4 | Backflow index | uint32 LE, pulses | app-only |
| 54 to 55 | 2 | Backflow monthly flags | 14 flags, 2 unused bits | app-only |
| 56 to 68 | 13 | Leak days, 13 down to 1 months ago | one byte per month (6.4) | verified |
| 69 | 1 | Leak days, current month | as above | verified |
| 70 to 121 | 52 | Monthly indexes, 13 down to 1 months ago | 13 x uint32 LE, pulses | verified |
| 122 to 123 | 2 | CRC | 4.2 | observed |

- Without the tail the payload is 34 bytes (L = 52). With it the payload is 106 bytes (L = 124).
- Ordering check [observed: our captures]: on one meter a month with four leak days is the current-month byte (69) in an April capture and the "3 months ago" byte (66) in a July capture. Its monthly indexes shift by the same three positions.
- The apps treat a `0x40` reply as implausible unless the clock is a valid date and time, the wake hours are 0 to 23, the opening hour is no later than the closing hour and the product generation is 1 [app-only].

### 6.2 Predefined frames (`0x70`)

Every predefined frame starts with the status byte at byte 16 (5.5). The layouts below come from the apps [app-only] unless an observation is noted. Frames 1, 7 and 8 were captured on one EverBlu Cyble water meter, frames 7 and 8 also as a pair. The PR #165 author also reports reading frames 7 and 8 from his own meter; the frames in the PR are synthetic [community claim]. The frame names are our own descriptions.

**Frame 0, module settings.** L = 102 (104 on a Pulse). It holds the module's full settings, including a credential, so it is not described here and this project never reads it.

**Frame 1, reading with FDR.** L = 129. One EverBlu Cyble water meter returned status 0, an index matching its `0x40` reply and a wake profile matching block 3 [observed: 2027-01-01]. This does not establish AnyQuest Basic compatibility.

| Bytes | Size | Field |
| --- | --- | --- |
| 17 | 4 | Index |
| 21 | 5 | Meter clock, packed |
| 26 | 3 | Wake-up profile |
| 29 | 1 | Group |
| 30 | 2 | Medium type, pulse value |
| 32 | 1 | Battery lifetime |
| 33 | 2 | Leak threshold |
| 35 | 3 | FDR settings |
| 38 | 3 | Enhanced alarms |
| 41 | 12 | Meter ID (ASCII, reversed) |
| 53 | 2 | Interrogation counter, configuration counter |
| 55 | 6 | Backflow |
| 61 | 14 | Leak days and "stored" flags |
| 75 | 4 | FDR global index |
| 79 | 48 | FDR values, newest part |

**Frame 2, reading with FDR and water-intelligence data.** L = 138. As frame 1 without the wake-up profile and group: 17 index (4); 21 clock (5); 26 medium and pulse value (2); 28 battery (1); 29 leak threshold (2); 31 FDR settings (3); 34 enhanced alarms (3); 37 meter ID (12); 49 counters (2); 51 backflow (6); 57 leak days (14); 71 FDR global index (4); 75 FDR values (48); 123 water-intelligence flags (6); 129 volume below threshold reading (7).

**Frame 3, Enhanced reading.** L = 137.

| Bytes | Size | Field |
| --- | --- | --- |
| 17 | 4 | Index |
| 21 | 5 | Meter clock, packed |
| 26 | 2 | Medium type, pulse value |
| 28 | 1 | Battery lifetime |
| 29 | 2 | Leak threshold |
| 31 | 3 | FDR settings |
| 34 | 2 | Peak threshold |
| 36 | 3 | Enhanced alarms |
| 39 | 12 | Meter ID |
| 51 | 2 | Interrogation counter, configuration counter |
| 53 | 6 | Backflow |
| 59 | 14 | Leak days and "stored" flags |
| 73 | 4 | FDR global index |
| 77 | 24 | FDR values, newest part |
| 101 | 6 | Water-intelligence flags |
| 107 | 2 | Highest peak |
| 109 | 7 | Volume above threshold reading |
| 116 | 7 | Volume below threshold reading |
| 123 | 8 | Time-of-use index, customer billing index |
| 131 | 4 | Time-of-use index 2 |

**Frame 4, minimal.** L = 39: 17 index (4); 21 clock (5); 26 enhanced alarms (3); 29 time-of-use and billing indexes (8).

**Frame 5, minimal with meter ID.** L = 51: as frame 4 with the meter ID (12) at 29 and the indexes at 41.

**Frame 6, meter analysis.** L = 65.

| Bytes | Size | Field |
| --- | --- | --- |
| 17 | 1 | Peak period: 0 monthly, 1 weekly, 2 daily, 3 hourly |
| 18 | 16 | Event log: 8 dates (removal on, removal off, last configuration, the one before, backflow on, backflow off, leak on, leak off) |
| 34 | 4 | Current flow (section 9) |
| 38 | 10 | Five peak values, uint16 LE each |
| 48 | 15 | Five peak dates, 3 bytes each |

**Frame 7, full FDR first part.** The apps define L = 135. The PR #165 author reports L = 137 (`0x89`) from his meter and the synthetic frames in the PR also carry two extra bytes before the CRC [community claim]. One EverBlu Cyble water meter returned L = 137 and status 0 [observed: 2027-01-01]. Its last two bytes before the CRC were `13 00`. Their meaning is unconfirmed. The parser does not use them as data but the receiver still checks the CRC over the whole reply.

| Bytes | Size | Field |
| --- | --- | --- |
| 17 | 4 | Index |
| 21 | 2 | Medium type, pulse value |
| 23 | 3 | FDR settings |
| 26 | 3 | Enhanced alarms |
| 29 | 6 | Backflow |
| 35 | 4 | FDR global index |
| 39 | 88 | FDR values, newest part |
| 127 | 6 | Water-intelligence flags |
| 133 | 2 | Extra bytes in the 137-byte variant, meaning [unconfirmed] |

**Frame 8, full FDR second part.** L = 139 (`0x8B`). The PR #165 author reports the same length [community claim]. In a separate test on the same EverBlu Cyble water meter, frame 8 returned L = 139 and status 0. Its battery and read counter were consistent with the surrounding `0x40` reads [observed: 2027-01-01]. Frames 7 and 8 were first tested individually. A later paired read through the firmware's full FDR option returned both again with status 0. The 180-byte archive built from them matched the one from the separate reads [observed: 2027-01-01].

| Bytes | Size | Field |
| --- | --- | --- |
| 17 | 1 | Group |
| 18 | 1 | Battery lifetime |
| 19 | 2 | Leak threshold |
| 21 | 1 | Interrogation counter |
| 22 | 1 | Configuration counter |
| 23 | 14 | Leak days and "stored" flags |
| 37 | 92 | FDR values, older part |
| 129 | 4 | Time-of-use index |
| 133 | 4 | Customer billing index |

**Frame 9, irrigation volume FDR.** L = 136: 17 index (4); 21 clock (5); 26 medium and pulse value (2); 28 battery (1); 29 FDR settings (3); 32 enhanced alarms (3); 35 hour of the last FDR value (1); 36 date of the last FDR value (2, packed); 38 24 interval indexes (4 each). Which end is newest is [unconfirmed].

**Frame 10, irrigation threshold FDR.** L = 139: 17 wake-up profile (3); 20 irrigation settings (7); 27 meter ID (12); 39 counters (2); 41 24 volumes above threshold (2 each); 89 24 times above threshold (2 each).

### 6.3 Frame sizes

| Frame | Description | Payload | L (apps) | L reported in PR #165 (community claim) |
| ---: | --- | ---: | ---: | ---: |
| 0 | Module settings | 84 | 102 | |
| 1 | Reading with FDR | 111 | 129 | |
| 2 | Reading with FDR and water-intelligence data | 120 | 138 | |
| 3 | Enhanced reading | 119 | 137 | |
| 4 | Minimal | 21 | 39 | |
| 5 | Minimal with meter ID | 33 | 51 | |
| 6 | Meter analysis | 47 | 65 | |
| 7 | Full FDR, first part | 117 | 135 | 137 |
| 8 | Full FDR, second part | 121 | 139 | 139 |
| 9 | Irrigation volume FDR | 118 | 136 | |
| 10 | Irrigation threshold FDR | 121 | 139 | |

All but frames 0, 4, 5 and 6 are longer than the 124-byte `0x40` reply. Routine reads send only `0x40`. The optional reads also send frames 1, 7 and 8 (5.7). The receiver follows the length byte up to the longest reply expected for each request, 139 bytes for frame 8.

### 6.4 Field dictionary

Status for the table: app-only, unless a row says otherwise. Bit fields are numbered from bit 0 of the first byte upwards (see Conventions). This is the only order under which the integer fields give the index the meter displays and the diagnostic words of our meters and the 2016 modules make sense [verified: apps, captures].

| Field | Size | Encoding and meaning |
| --- | --- | --- |
| Index | 4 | uint32 LE, pulses. Volume = index x pulse weight [verified: apps, our captures, #32]. The apps do not range-check a received index |
| Pulse value | 1 | Pulse weight code. 0 to 7 and 11 to 18 are valid; each run means 0.0001, 0.001, 0.01, 0.1, 1, 10, 100 and 1000 L per pulse in turn (so 4 and 15 both mean 1 L). Codes 4 and 5 are verified (our water meters and the #32 gas meter). Any other value is unsupported. For Pulse modules the apps ignore this byte in a `0x40` reply and report raw pulses |
| Medium type | 1 | 0 other, 3 gas, 4 and 10 to 13 heat and cooling, 6 hot water, 7 water, 22 cold water |
| Leak threshold | 2 | uint16 LE, pulses per hour. 0 turns leak detection off. How the meter decides that a day is a leak day is [unconfirmed] |
| Diagnostic word | 2 | Byte 0: bit 0 radio wake-up alarm, 1 memory alarm, 2 battery alarm, 3 stored removal alarm, 4 detection alarm, 5 current removal alarm, 6 module state flag (not described here), 7 daily leak event. Byte 1: bit 0 magnetic tamper alarm, 1 option flag (meaning not known), 2 fixed-network (EverBlu) capable, 3 daylight-saving handling, 4 medium is neither cold nor hot water, 5 hot-water medium, 6 fixed-network mode on, 7 daily backflow event. Our meters send `40 06` [observed: our captures]. Byte 1 bit 4 does not mean gas: it is set on 25 of 64 water modules in the 2016 capture [observed: 2016 capture] |
| Meter clock, 7 bytes | 7 | Day, month, year (add 2000), weekday, hour, minute, second, all binary [verified]. Weekday 0 means "open every day"; otherwise 1 = Monday to 7 = Sunday (section 3). Weekday 0 together with year byte 0 means the clock was never set [observed: 2016 capture, one module] |
| Meter clock, packed | 5 | The first 4 bytes as one LE word: bits 0 to 5 second, 6 to 11 minute, 12 to 16 hour, 17 to 21 day, 22 to 24 weekday, 25 to 28 month, 29 to 31 unused. Byte 4 is the year (add 2000) |
| Packed date | 2 | Bits 0 to 4 day, 5 to 7 the low 3 bits of the year, 8 to 11 month, 12 to 15 the high 4 bits of the year (year = 2000 + the 7-bit value) |
| Event-log date | 2 | Bits 0 to 4 day, 5 to 8 month, 9 to 15 year (add 2000) |
| Peak date | 3 | Hour, then a packed date |
| Battery lifetime | 1 | Months of battery life left, falling by one each calendar month [verified: apps, configuration tool, our captures]. The apps treat 0 to 250 as months. Higher values: section 10 |
| Meter ID | 10 or 12 | ASCII, stored reversed: reverse the bytes, read NUL as a space and trim [verified: apps, our captures]. A byte above `0x7F` makes the field invalid |
| Extended meter ID | 17 | As meter ID |
| Wake-up profile | 3 | Opening hour, closing hour, weekday mask (bit 0 Monday to bit 6 Sunday open) |
| Interrogation counter | 1 | Count of radio reads. It steps by one per read [observed: our captures]. As an 8-bit counter it wraps from 255 to 0; that step is inferred, not captured |
| Configuration counter | 1 | Count of radio configurations |
| Product generation | 1 | 1 on every module seen [observed: our captures, 2016 capture] |
| Backflow | 6 | uint32 LE backflow index in pulses, then 14 monthly flags (flag 0 current month, flag k = k months ago), then 2 unused bits |
| Leak days, 14-byte form | 14 | One byte per month: bits 0 to 6 the number of days with a leak, bit 7 "stored" (the month has been closed and recorded). Byte 0 is the current month, then 13, 12 down to 1 months ago |
| Leak days, `0x40` form | 13 + 1 | The same per-month byte: 13 bytes for 13 down to 1 months ago, then the current month [verified: apps, our captures]. The apps ignore bit 7 of the current-month byte, which is set in every capture [observed: our captures] |
| Monthly indexes (`0x40`) | 52 | 13 x uint32 LE cumulative index in pulses, oldest month first [verified: apps, our captures]. A zero is "not recorded" on a plain `0x40` read (section 10). A module whose clock was never set can hold arbitrary values in its oldest entries [observed: 2016 capture, one module] |
| Enhanced alarms | 3 | Byte 0: bit 0 corrupt data, 1 battery, 2 stored removal, 3 detection, 4 current removal, 5 magnetic tamper, 6 checksum, 7 settings changed. Byte 1: bit 0 backflow this year, 1 leak this month, 2 leak this year, 3 this year's index below threshold, 4 this year's index above threshold, 5 last year's below, 6 last year's above, 7 peak this year. Byte 2: bit 0 meter blocked, 1 meter reversed, 2 clock changed, 3 radio wake-up alarm, 4 fixed-network mode on, 5 to 7 unused |
| Water-intelligence flags | 6 | Three 2-byte groups (volume above threshold, volume below threshold, peaks above threshold), each with 13 monthly flags (flag k = k + 1 months ago) then 3 unused bits |
| FDR settings | 3 | Byte 0 start hour (0 to 23). Byte 1 bits 0 to 4 start day (1 to 31; for weekly, 1 = Monday to 7 = Sunday), bits 5 and 6 period (0 monthly, 1 weekly, 2 daily, 3 hourly), bit 7 unused. Byte 2 bits 0 to 3 turn factor (0 to 4 = x1, x10, x100, x1000, x10000), bits 4 to 7 resolution (8.1) |
| Peak threshold, highest peak | 2 | uint16 LE, pulses per minute |
| Peak values | 2 each | uint16 LE, pulses per minute |
| Volume above or below threshold reading | 7 | uint32 LE index, then a turn-factor code, a threshold and a rate |
| Time-of-use and billing indexes | 4 each | uint32 LE, pulses |
| Status byte | 1 | 5.5 |

## 7. Leak data and frame 8

Status for this section: app-only.

Frame 8 adds the older half of the FDR (section 8) and the time-of-use and billing indexes. Everything else in it is also in the `0x40` reply: battery (`0x40` byte 31), leak threshold (16 to 17), counters (48 and 49), group (43) and 14 months of leak days (56 to 69; frame 8 puts the current month first, `0x40` puts it last).

- The apps always show the current month's leak days and hide a past month whose "stored" bit is clear.
- The enhanced alarms (yearly backflow, monthly and yearly leak, tamper, meter blocked and others) are not in frame 8 or in `0x40`. They are in frames 1 to 5, 7 and 9 and in block 20. The `0x40` reply has only the older 16-flag diagnostic word.
- From `0x40` alone a reader already has the leak threshold, 14 months of leak days and the "daily leak event" flag (byte 22 bit 7).

## 8. Full FDR (stored consumption history)

Status for this section: app-only, unless stated otherwise. Frames 7 and 8 were captured on one meter, first separately and then as a pair through the firmware's full FDR option (6.2).

### 8.1 What is stored

- Each module keeps one FDR history: 180 bytes of consumption per interval (not cumulative indexes) plus a 4-byte global index.
- The FDR settings (6.4) fix the period (monthly, weekly, daily or hourly), the start day and hour, the turn factor and the value width. A module has one period, chosen by whoever set it up. A read cannot change it.
- Value width and depth:

| Resolution code | Value type | Values in 180 bytes |
| ---: | --- | ---: |
| 0 | int32 LE | 45 |
| 1 | uint16 LE | 90 |
| 2 | int16 LE | 90 |
| 3 | uint8 | 180 |
| 4 | int8 | 180 |
| 5 | irrigation, not supported by the apps | |

- Reserved values: uint16 65535 overflow and 65534 "negative, cannot be shown"; uint8 255 overflow and 254 negative; int16 -32768 overflow; int8 -128 overflow; int32 none. A value of 0 means either no consumption or not recorded (8.3, step 6).
- The global index is the cumulative index, in pulses, at the end of the newest interval. The apps round it down to a multiple of the turn factor before applying the pulse weight.
- The PR #165 author reports that his meter is set to monthly with int32 values and returns 43 months of history [community claim]. Why 43 rather than 45 is [unconfirmed].

### 8.2 How it is read

| Read | FDR content |
| --- | --- |
| `0x70` frame 7 | Global index and the newest 88 bytes |
| `0x70` frame 8 | The older 92 bytes |
| `0x70` frame 1 or 2 | Global index and the newest 48 bytes |
| `0x70` frame 3 | Global index and the newest 24 bytes |
| `0x6A` blocks 25 to 28 | The same pieces by block |

The apps use frame 8's bytes only together with frame 7's. The FDR settings needed to split the bytes into values come from frame 7 (or frames 1 to 3).

### 8.3 Order and dating

Status: app-only. The PR #165 code orders the values the same way [community claim].

1. Join frame 8's 92 bytes and then frame 7's 88 bytes.
2. Cut into values of the configured width (little-endian) and reverse the list. Item 0 is now the newest completed interval (the last value of frame 7).
3. Multiply valid values by the turn factor, then by the pulse weight.
4. Find the newest interval boundary from the meter clock. Frames 7 and 8 have no clock, so it must come from another read (for example `0x40`). Monthly: the start day (clamped to the month length) at the start hour, this month if already passed, otherwise last month. Weekly: the most recent start weekday at the start hour. Daily: the most recent start hour. Hourly: the start of the current hour.
5. Item i covers the time from the boundary minus i + 1 periods to the boundary minus i periods.
6. For a zero value, find the calendar month in which its interval ends and check that month's "stored" bit in the 14-byte leak-day history (frame 8 bytes 23 to 36). Set means a real zero; clear means not recorded. A zero ending in the current month counts as a real zero. One ending more than 13 months back is unknown.

The apps' own date arithmetic differs from these rules at a few edges (inside the start hour, weekly boundaries with a non-zero minute and second, start days clamped in short months). PR #165 follows the plain rules above.

### 8.4 Daily and hourly history

- Daily or hourly FDR exists only on a module set up that way. The FDR settings (frame 7 bytes 23 to 25, frame 1 byte 35, frames 2 and 3 byte 31) show which period a module uses.
- At one byte per value an hourly history holds 7.5 days. With unsigned values, a x1 turn factor and 1 L per pulse, an hour is capped at 253 L.
- Whether a module with daily or hourly FDR fills the 13 monthly indexes of the `0x40` reply is [unconfirmed].

## 9. Current flow

- A 4-byte unsigned little-endian value in frame 6 (bytes 34 to 37) and in block 36 of a `0x6A` read [app-only]. It is not in the `0x40` reply or in frames 7 and 8.
- The apps label the raw number with the pulse weight's unit per hour, which is cubic metres per hour for every Cyble code, without scaling it by the pulse weight, unlike every other flow-like field [app-only]. Whether the meter's number really is in m³/h is [unconfirmed], as is whether it is instantaneous or averaged. No Itron app displays it.
- A block read of ID 36 alone gives a 5-byte payload (L = 23). A capture of frame 6 or block 36 while water runs at a known rate would settle the unit.

## 10. "Not available" markers and `0xFF`

| Field | Value | Meaning | Status |
| --- | --- | --- | --- |
| Battery lifetime | 0 to 250 | Months left | verified: apps, our captures |
| Battery lifetime | Above 255 - 12 x (current year - serial year), up to 255. On any module read after its serial year this includes `0xFF` | Past its expected life (below) | app-only: configuration tool |
| Battery alarm | Diagnostic word byte 0 bit 2; enhanced alarms byte 0 bit 1 | Set by the meter; the condition is not known | app-only |
| Interrogation counter | 0 to 255 | All ordinary counts; `0xFF` is followed by `0x00` (inferred, not captured) | app-only |
| Index | 0 and up | 0 is a valid reading | app-only |
| Monthly index (`0x40`) | 0 | Not recorded. The apps count a zero as a reading only in data rebuilt from frame 1 | app-only |
| Monthly index (`0x40`) | Arbitrary large values in the oldest entries, with year byte 0 in the clock | History never written | observed: 2016 capture, one module |
| Leak-day byte | bit 7 clear | Month not closed; its leak count is not valid. `0x80` is a recorded month with no leak days | app-only; observed: #32 |
| FDR value | 0 | Unknown until checked against the "stored" bit (8.3) | app-only |
| FDR value | 65535, 255, -32768, -128 | Overflow | app-only |
| FDR value | 65534, 254 | Negative consumption the unsigned form cannot hold | app-only |
| Time field | seven zero bytes | Do not set the clock | app-only |
| Clock weekday | 0 | Open every day, not "unknown"; with year byte 0 as well, the clock was never set | app-only; observed: 2016 capture |
| Meter ID | NUL bytes | Padding | app-only |
| Pulse value | not 0 to 7 or 11 to 18 | Unsupported; do not scale | app-only |
| Wake hours | above 23, or opening after closing | Invalid reply | app-only |

**Battery `0xFF` (#170).** Status: app-only (configuration tool). The Itron configuration tool decides how to show the battery byte from the byte, the module's year (the first two digits of the serial) and the current calendar year:

- Age in months = (current year - (2000 + serial year)) x 12, in whole calendar years.
- If the byte is greater than 255 minus that age, the tool shows the battery as past its expected life instead of a number.
- Otherwise it shows the byte as months below 24, or rounded to years from 24 up.
- Nothing is flagged in the module's year of manufacture, when the serial is shorter than 9 digits or when the serial year is later than the current year. The test is strict: a byte equal to the limit is shown as a number.

The byte falls by one each calendar month: one meter read 95 and then 92 three months later, another 174, 173 and then 171 [observed: our captures]. A byte that started no higher than 255 in the serial year cannot exceed the limit, so a higher value has passed zero and wrapped or has been rewritten. That is an inference: no capture shows the step [unconfirmed]. For a 2014 module read in 2026 the limit is 255 - 144 = 111, so `0xFF` shows as past its expected life. The #170 frame also has the battery-alarm bit set. It is the only capture with that bit and the only one the rule flags [observed: #170, of which only bytes 0 to 79 were posted].

So `0xFF` does not mean "not reported". It is one value of an age-dependent "past expected life" range.

## 11. Water and gas

- One Cyble family and one command set serve every medium, with product code `0x45` [verified: apps, #32]. There is no gas-specific frame or history [app-only].
- Frames 1, 2, 3, 7 and 9 and block 5 carry a medium type byte. The `0x40` reply does not [app-only].
- The diagnostic word's "neither cold nor hot water" flag (byte 23 bit 4) does not mean gas. It is set on 25 of 64 water modules in the 2016 capture [observed: 2016 capture].
- Units come from the pulse value (`0x40` byte 46): a gas Cyble counts pulses like a water Cyble [verified: apps, #32]. The one gas capture (#32) has pulse value 5 (10 L per pulse) and its index times 10 L is close to the meter's displayed reading. A fixed gas divisor of 100 (index / 100 = m³) is only right for pulse value 5 or 16.
- Leak, backflow, peaks and thresholds are in pulses for every medium [app-only]. In the gas capture they are all 0, so whether a gas module records them is [unconfirmed].

## 12. Open questions

- What bytes 1, 14 and 15 of the envelope mean beyond the values seen (4.1).
- Whether the meter checks the reader address (2.3) and whether a Pulse module answers a request addressed with `0x45` (2.2).
- Whether meters require 3 mark bits between request bytes or also accept 2 (section 3).
- What an older module does without the reader's final acknowledgement (section 3).
- Whether the reader's final acknowledgement has its own preamble and sync (section 3).
- The times between frames and how much slack the meter allows (needs a timed capture).
- Which RF tone is mark.
- The deviation and channel bandwidth from a primary document.
- Whether our meters answer on a Sunday, what window hours 0 and 0 mean and which five days the post-2010 schedule uses (section 3).
- Which modules return the 135-byte frame 7 variant and what the extra two bytes in the observed 137-byte variant mean (6.2).
- Whether the status byte of a normal reply uses the error-code table (5.5).
- How a meter treats a partly non-zero time field (5.2) and whether it checks the access field.
- Whether every new-generation Basic module answers `0x40` (5.6, #156).
- Which modules and blocks support `0x6A` beyond the two successful single-block reads on one meter (5.4).
- The current-flow unit and averaging period (section 9).
- What makes a day count as a leak day (6.4).
- Whether daily or hourly FDR modules fill the `0x40` monthly indexes (8.4) and why the PR #165 meter reports 43 months (8.1).
- What the watchdog counter, group, product generation and the two diagnostic flags described only by their expected values mean (6.1, 6.4).
- What the frame code byte in `0x41` and `0x43` replies means (5.3).
- Whether gas modules record leak, backflow and monthly history (section 11).

## Sources

Every public source is listed with its date in [SOURCES.md](SOURCES.md) (this folder) and in the radio-layer [SOURCES.md](../../research/2026-11-30_radio-layer-prior-art/SOURCES.md) (P, C, E, D and S IDs).
