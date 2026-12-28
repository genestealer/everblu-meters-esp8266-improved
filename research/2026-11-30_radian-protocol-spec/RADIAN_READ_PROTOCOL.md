# RADIAN read protocol for Itron EverBlu Cyble modules

Status: draft for review ([#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)). Researched on 30 November 2026 and checked again in a second, independent pass. Radio-layer details updated from a recovered 2016 capture in December 2026.

This note describes how an Itron EverBlu Cyble or Cyble Enhanced radio module is read over the 433 MHz RADIAN link: addressing, the read commands, frame layouts, field sizes, byte order and what "not available" values such as `0xFF` mean. It covers reading only. It is written in this project's own words (see [LEGAL_NOTICE.md](../../docs/LEGAL_NOTICE.md#protocol-research-in-this-repository)). The radio layer itself (wake-up, line coding, CRC and timing) is checked source by source in [RADIO_LAYER.md](../2026-11-30_radio-layer-prior-art/RADIO_LAYER.md); section 3 here summarises it.

## Evidence and status

Every fact carries a status and the kind of evidence behind it.

Status:

- **verified**: checked and found correct by a second, independent pass.
- **observed**: seen in radio captures or in what our firmware sends and meters accept, but not stated by any other source.
- **unconfirmed**: not settled by any source. Treat it as a question, not an answer.

Evidence:

- **apps**: a study of how Itron's Android meter-reading apps (a driver service and a configuration tool) build read requests and interpret replies. Nothing from the apps is reproduced here.
- **our captures**: frames received by this project's firmware, mainly the fixtures in [test/fixtures/meter_frames/](../../test/fixtures/meter_frames/) and frames posted in issues #32, #158 and #170.
- **2016 capture**: the raw recording of a real Itron handheld reading 74 meters, attached to the Maison Simon wiki in 2016 and recovered from the Wayback Machine (see [Sources](#sources)). It was decoded three times independently, with a UART decoder and CRC-16/KERMIT: 251 frames pass the CRC.
- **PR #165**: frames 7 and 8 read from a real meter in [PR #165](https://github.com/genestealer/everblu-meters-esp8266-improved/pull/165).
- IDs such as **C1** or **P1** refer to [SOURCES.md](../2026-11-30_radio-layer-prior-art/SOURCES.md) in the radio-layer folder.

A tag such as "[verified: apps]" or "[observed: 2016 capture]" follows each fact. Where a table has a status column or a status line, it applies to every row.

## Conventions

- "Byte n" counts from 0 in a decoded frame (after line decoding), so byte 0 is the length byte. These are the offsets used in `src/core/radian_parser.cpp`.
- "Payload offset p" counts from the first byte after the 16-byte envelope, so payload offset p is byte 16 + p.
- Integers inside payloads are little-endian (least significant byte first) unless stated otherwise [verified: apps; observed: our captures].
- Bit 0 is the least significant bit of a byte. A field that spans bytes continues from bit 7 of one byte into bit 0 of the next [verified: apps; observed: our captures].
- Meter codes in examples (`99-1234567`) are made up.

## 1. Where the Itron apps fit

The Itron apps do not drive a radio. They pass each request to a separate Itron radio unit over Bluetooth or a network socket and get the reply payload back [verified: apps]. They hand the radio unit the meter's 6-byte address, a wake-up duration (2.0, 2.5 or 3.0 s, default 2.0 s), an exchange time (default 1.4 s) and the command payload. The reader's own on-air address is not among them [verified: apps].

So the apps describe the commands and the reply payloads (sections 2 and 5 to 11) but not the on-air envelope, CRC, preamble or line coding. Those come from captures (sections 3 and 4).

## 2. Addressing

### 2.1 Meter address

A meter is addressed by six bytes built from its product code and serial number [verified: apps; observed: our captures]:

| Address byte | Content |
| --- | --- |
| 0 | `0x00` |
| 1 | Product code (2.2) |
| 2 | Year: the first two digits of the serial as a binary number (`99` gives `0x63`) |
| 3 to 5 | The remaining seven digits as a 24-bit binary number, **big-endian** |

- The serial is 9 digits: a 2-digit year and a 7-digit number. The printed meter code `YY-NNNNNNN-SSS` adds a check value `SSS` [verified: apps].
- `SSS` is a CRC-8 (polynomial `0x07`, initial value 0, no reflection) over address bytes 2, 3 and 4, XORed with address byte 5 and written as three decimal digits [verified: apps]. It reproduces every real meter code in this project's issues and docs. It is never sent on air. A reader can use it to catch a mistyped meter code.
- Big-endian is an exception here: integers inside payloads are little-endian.
- The apps match a reply to the meter they asked for by rebuilding the serial from address bytes 2 to 5 [verified: apps]. How a meter decides that a request is meant for it is [unconfirmed].

Example: meter code `99-1234567-174` gives address `00 45 63 12 D6 87` (`0x12D687` = 1234567). The check value is the CRC-8 of `63 12 D6` (`0x29`) XOR `0x87`, which is `0xAE` = 174.

### 2.2 Product codes

| Code | Family | Status |
| --- | --- | --- |
| `0x45` | Cyble RF: water and gas Cyble, Cyble Basic and Cyble Enhanced | verified: apps; observed: water and gas captures |
| `0x4A` | Pulse RF | verified: apps |
| `0x55` | UltraMaxx and Heat | verified: apps |
| `0x70` | Intelis | verified: apps |

Our firmware always sends `0x45`. Whether a Pulse module would answer a request addressed with `0x45` is [unconfirmed].

A Sontex RADIAN frame starts each address with the 2-byte M-Bus manufacturer code for Sontex [observed: C2]. Read the same way, Itron's `00 45` could be a 2-byte manufacturer or product field rather than a spacer followed by a product code. `0x0045` is not a valid M-Bus manufacturer code, so this is a hypothesis only [unconfirmed]. It does not change how addresses are built.

### 2.3 The reader's address

A request carries a second 6-byte address, the reader's. Our firmware sends `00 45 20 0A 50 14` and the meter echoes it as the first address of its reply [observed: our captures]. The real handheld in the 2016 capture used the same address in all 88 of its requests [observed: 2016 capture]. Whether a meter checks the reader address, or answers any value, is [unconfirmed].

### 2.4 Module generations

The apps choose how to read a module from its family and its serial [verified: apps]:

- A Cyble counts as "new generation" when its serial year is 11 or later, or when its serial falls in a short list of 2008 to 2010 ranges (the list is not reproduced here).
- A Pulse module counts as "enhanced" when its year is 13 or later, or when its year is 11 or 12 and the last six digits of its serial are 100000 or more.
- For new-generation Cybles the apps always include the 7-byte time field (5.2) in a read request, set to zero unless the user asks otherwise. For older Cybles they leave it out of `0x40`, `0x41` and `0x43` and never send `0x70` or `0x6A`.

### 2.5 Groups and broadcast

Each module stores a one-byte group number (`0x40` reply byte 43). The radio unit can send one request naming up to eight meters and collect their replies in turn [verified: apps]. Whether the group number decides which meters answer is [unconfirmed]. No broadcast or wildcard meter address appears in the apps [verified: apps].

## 3. Radio layer (summary)

Details and every source are in [RADIO_LAYER.md](../2026-11-30_radio-layer-prior-art/RADIO_LAYER.md).

| Item | Value | Status |
| --- | --- | --- |
| Carrier | 433.82 MHz nominal, FSK, radiated power 10 mW or less. Meters and CC1101 boards both drift: offsets of over 100 kHz have been needed (#158) | verified: P1, P7; observed: our captures |
| Deviation | About ±5 kHz (CC1101 `DEVIATN` = `0x15`, 5.16 kHz). No primary source gives it | observed: our firmware; S2 |
| Bit rate | 2400 bit/s both ways | observed: C1, C2, our captures |
| Line coding | NRZ, with no Manchester coding or whitening | observed: C1, C2, our captures |
| Character framing | 1 start bit (0), 8 data bits least significant bit first, then stop bits (1) | observed: C1, C2, 2016 capture |
| Stop bits from the reader | 3, as the real handheld sends and as our firmware sends. C1 says 2 and 2.5 also work | observed: 2016 capture, C1 |
| Stop bits from the meter | 2, plus about a quarter of a bit of idle | observed: our captures, 2016 capture, C2 |
| Short preamble | About 80 alternating bits, then about 34 zero bits and 34 one bits, then the first start bit. A Sontex meter used 80, 37 and 41, so a receiver should not insist on exact counts | observed: C1, C2, C3 |

The exchange:

1. **Wake-up.** The reader sends continuous `0x55` (alternating bits) for about 2 s. Our default is 616 bytes (4928 bits, about 2.05 s), the figure given in C1. The module listens for 10 ms every 2 s [verified: P1]. The Itron radio unit can be told to use 2.0, 2.5 or 3.0 s [verified: apps].
2. **Request.** Straight after the wake-up comes the synchronisation sequence (`0101`, 34 zeros, 34 ones), then the request frame (section 4) [observed: our firmware, C1].
3. **Meter acknowledgement.** An 18-byte frame (envelope and CRC, no payload, control byte `0x06`) [observed: 2016 capture, C1]. Our firmware waits for it but never decodes it, so its contents on our meters are [unconfirmed]. It ends about 190 ms after the request ends [observed: our captures, C3].
4. **Data.** About 110 ms later the meter sends the reply. A 124-byte reply lasts about 582 ms [observed: our captures, C3].
5. **Reader acknowledgement.** The real handheld sends an 18-byte acknowledgement (control byte `0x06`, bytes 14 and 15 `00 0A`) after the data frame [observed: 2016 capture]. Our firmware does not. Reads work without it [observed: our captures]. Whether leaving it out has any effect on the meter is [unconfirmed].

Listening window:

- **Daily hours.** Two bytes give the opening and closing hour (0 to 23, meter time). They are bytes 44 and 45 of the `0x40` reply and the first two bytes of the wake-up profile in frames 1 and 10 [verified: apps]. Every capture that includes them shows 6 and 18 [observed: our captures]. The manufacturer's 2007 technical file says the window is programmable, by default 6h00 to 18h00 on a module fitted to a meter [verified: P1].
- **Weekly mask.** Newer frames carry a one-byte weekday mask: bit 0 Monday to bit 6 Sunday open, bit 7 unused [verified: apps]. It is not in the `0x40` reply.
- **Weekday byte of the `0x40` clock.** The apps read 0 there as "open all week" and any other value (the weekday, 1 = Monday to 7 = Sunday) as "open Monday to Saturday" [verified: apps]. Every capture carries the real weekday [observed: our captures]. The manufacturer also says wake-up is possible only Monday to Saturday [verified: P1]. Several users report no replies at weekends at all (E1, E4). Whether our meters answer on a Sunday has not been tested [unconfirmed].
- **Meter clock.** The meter keeps its own clock. One meter's clock read an hour behind local time in August and September and matched it in November [observed: #158 logs], which fits a clock kept in local standard time. The apps' time handling uses standard time too [verified: apps].

## 4. Frame envelope and CRC

The Itron radio unit builds and checks the envelope, so the apps never see bytes 0 to 15 or the CRC [verified: apps]. The layout below comes from captures.

### 4.1 Layout

| Byte | Size | Request (reader to meter) | Reply (meter to reader) | Status |
| --- | --- | --- | --- | --- |
| 0 | 1 | Length L: every byte including this one and the CRC | Same | observed: C1, C2, our captures |
| 1 | 1 | Control: `0x10` | `0x11` for data, `0x06` for an acknowledgement | observed: C1, 2016 capture; C2 (`0x11` only) |
| 2 to 7 | 6 | Meter address (2.1) | Reader address, echoed | observed |
| 8 to 13 | 6 | Reader address (2.3) | Meter address | observed |
| 14 | 1 | `0x00` | `0x00` | observed |
| 15 | 1 | `0x0A` | Varies, see below | observed |
| 16 to L-3 | L-18 | Command payload (section 5) | Reply payload (section 6) | verified: apps (payload starts at byte 16); observed |
| L-2, L-1 | 2 | CRC, least significant byte first | Same | observed |

- **Byte 15.** All 88 handheld requests in the 2016 capture have `00 0A` in bytes 14 and 15, followed by the command `0x40`, as our firmware sends [observed: 2016 capture]. An earlier description of that capture gave `00 28`: that is the same bits read two positions off (`0x0A` shifted left by two). In replies byte 15 varies: `0x0A` in most 2016 data frames and acknowledgements, `0x01` in every data frame from our meters and in five 2016 data frames from newer serials, `0x06` in four 2016 acknowledgements and `0x0B` in a Sontex reply [observed: 2016 capture, our captures, C2]. What byte 15 means is [unconfirmed]. A reader should not check it.
- **Byte 1.** C1 calls it a control byte. The 2016 capture shows `0x10` in requests, `0x06` in acknowledgements and `0x11` in data frames. A Sontex reply also carries `0x11` (C2), so these look like RADIAN link-layer codes rather than Itron's own. No other value is known [unconfirmed].
- **Lengths.** `0x40` request 19 bytes (`0x13`); `0x70` request 29 bytes (`0x1D`); acknowledgement 18 bytes (`0x12`); full `0x40` reply 124 bytes (`0x7C`); frame 8 reply 139 bytes (`0x8B`). Other reply lengths are in 6.3.

### 4.2 CRC

| Property | Value |
| --- | --- |
| Algorithm | CRC-16/KERMIT (polynomial `0x1021`, processed reflected as `0x8408`) |
| Initial value, final XOR | `0x0000`, `0x0000` |
| Input and output reflected | Yes |
| Check value | ASCII `123456789` gives `0x2189` |
| Coverage | Bytes 0 to L-3, length and control bytes included |
| Order on air | Least significant byte first (`0x2189` is sent as `89 21`) |

Status: observed. It checks on every complete frame we have (8 replies from 3 meters), on the three worked frames in C1, on a Sontex reply (C2) and on 251 frames of the 2016 capture. The apps contain no CRC-16/KERMIT code. The CRC is computed on the bytes before line coding.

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
| `0x40` | Full legacy reading: index, alarms, clock, battery, identity, wake hours, counters and an optional tail with backflow, leak days and 13 monthly indexes | 1 byte, or 8 with the time field | 34 bytes, or 106 with the tail | 52 to 124 | verified: apps; observed: our captures (124 bytes only) |
| `0x41` | Index and diagnostic word only | 1 or 8 | 7 | 25 | verified: apps |
| `0x43` | Meter clock only | 1 or 8 | 8 | 26 | verified: apps |
| `0x6A` | Selected data blocks (5.4) | 11 + number of blocks | 1 + the blocks' sizes, at most 126 | 18 + payload | verified: apps |
| `0x70` | One predefined frame, 0 to 10 (6.2) | 11 | See 6.3 | See 6.3 | verified: apps; observed: frames 7 and 8 (PR #165) |

- The four tail items of the `0x40` reply are optional in the apps' frame definition, so shorter replies between 34 and 106 payload bytes would also be valid. No capture shows one [unconfirmed].
- A full FDR read (section 8) is two separate exchanges, frame 7 then frame 8, each with its own wake-up [verified: apps; observed: PR #165].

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
| 8 | 2 | Access field, zero |
| 10 | 1 | Frame number, 0 to 10 |

`0x6A`:

| Payload offset | Size | Field |
| --- | --- | --- |
| 0 | 1 | `0x6A` |
| 1 | 7 | Time field, all zero |
| 8 | 2 | Access field, zero |
| 10 | 1 | Number of blocks n |
| 11 | n | Block IDs, one byte each (5.4) |

Status of all three layouts: verified: apps. Our firmware sends the `0x40` form without the time field to every meter and they answer [observed: our captures]. The `0x70` form with zero time and access fields worked for frames 7 and 8 [observed: PR #165].

**Time field.** Seven bytes. All zero means "do not set the clock" [verified: apps]. Any non-zero byte asks the meter to set its clock. A reader must therefore always send seven zero bytes in `0x70` and `0x6A`. In `0x40`, `0x41` and `0x43` it must either leave the field out or send it as zeros. How a meter treats a partly non-zero field has not been tested [unconfirmed]: treat any non-zero byte as a clock change.

**Access field.** Two bytes. This project always sends zero. Frames 7 and 8 read with zero [observed: PR #165]. Whether other frames or blocks need anything else is [unconfirmed]. The field is not described further here.

### 5.3 Short replies (`0x41`, `0x43`)

`0x41` reply [verified: apps]:

| Byte | Size | Field |
| --- | --- | --- |
| 16 | 1 | Frame code, meaning [unconfirmed] |
| 17 to 20 | 4 | Index, uint32 LE (6.4) |
| 21 to 22 | 2 | Diagnostic word with its two bytes swapped compared with `0x40`: byte 21 holds bits 8 to 15, byte 22 bits 0 to 7 |

`0x43` reply [verified: apps]:

| Byte | Size | Field |
| --- | --- | --- |
| 16 | 1 | Frame code, meaning [unconfirmed] |
| 17 to 23 | 7 | Meter clock, in the same format as `0x40` bytes 24 to 30 |

### 5.4 Block IDs for `0x6A`

The reply payload is a one-byte status followed by the requested blocks in the order requested, back to back with no headers. The whole reply payload, status included, must not exceed 126 bytes for a Cyble [verified: apps]. Neither this project nor PR #165 has ever sent a block read to a meter, so whether a meter accepts one is [unconfirmed]. IDs are decimal and sizes are in bytes. Status for the table: verified: apps.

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

On a Pulse module blocks 20 to 39 are numbered from the top down instead (255 for enhanced alarms down to 236). IDs 20 and 21 mean other things there [verified: apps]. The same ID can mean different things on a Cyble and a Pulse.

### 5.5 Error replies

For `0x70` and `0x6A` a meter can answer with a one-byte payload instead of the frame. The apps read that byte as an error code [verified: apps]:

| Code | Meaning |
| ---: | --- |
| 0 | Success |
| 1 | Frame length error |
| 2 | Block reference error |
| 3 | Unknown |
| 4 | Predefined frame not found |
| 5 | Product type error |
| 6 | State error |
| 7, 8 | Access refused |
| 9 | Empty frame |

No capture shows a meter sending one of them [unconfirmed]. The first byte of every normal `0x70` and `0x6A` reply is a status byte, which the apps store without checking. Whether it uses the same table, with 0 for success, is [unconfirmed]. PR #165 rejects any non-zero status and frames 7 and 8 passed [observed: PR #165].

### 5.6 What the Itron tools read

Status: verified: apps.

| Module type | Read |
| --- | --- |
| Cyble or Pulse (older types) | `0x40` |
| Cyble Basic, older serial | `0x40` |
| Cyble Basic, new-generation serial (2.4) | `0x70` frame 1, then frame 0 |
| Cyble Enhanced and Pulse Enhanced | `0x70` frame 0, then frame 3 |
| On request, for the event log or FDR history | `0x70` frame 6, or frames 7 then 8 |

The apps never send `0x40` to a module they class as new generation: they read frame 1 and build the `0x40` data from it [verified: apps]. Enhanced modules do answer `0x40` [observed: our captures]. Whether new-generation Basic modules answer it is [unconfirmed] (#156).

### 5.7 Commands this project never sends

The apps also define commands that write to a meter or change its state. They are deliberately not described here. This project only reads: the firmware sends only `0x40`, without the time field. Any future change that sends another command must be limited to the read commands in 5.1, with the time and access fields zero, frame 0 left out and only the block IDs listed in 5.4. Every other command code must never be sent.

## 6. Reply layouts

Offsets are frame bytes (envelope included). Field types are in 6.4.

### 6.1 `0x40` reply

Status: verified: apps; observed: our captures (every offset matches the 124-byte frames).

| Bytes | Size | Field | Type |
| --- | --- | --- | --- |
| 16 to 17 | 2 | Leak threshold | uint16 LE, pulses per hour |
| 18 to 21 | 4 | Index | uint32 LE, pulses |
| 22 to 23 | 2 | Diagnostic word | 16 flags (6.4) |
| 24 to 30 | 7 | Meter clock | day, month, year - 2000, weekday, hour, minute, second |
| 31 | 1 | Battery lifetime | months left (6.4, section 10) |
| 32 to 41 | 10 | Meter ID | ASCII, stored reversed |
| 42 | 1 | Watchdog counter | 0 in every capture; no other meaning is known |
| 43 | 1 | Group | 2.5 |
| 44 | 1 | Opening hour | 0 to 23 |
| 45 | 1 | Closing hour | 0 to 23 |
| 46 | 1 | Pulse value | pulse weight code (6.4) |
| 47 | 1 | Product generation | 1 on every meter seen; the apps expect 1 |
| 48 | 1 | Interrogation counter | radio reads, wraps from 255 to 0 |
| 49 | 1 | Configuration counter | count of radio configurations |
| *Optional tail* | | | |
| 50 to 53 | 4 | Backflow index | uint32 LE, pulses |
| 54 to 55 | 2 | Backflow monthly flags | 14 flags, 2 unused bits |
| 56 to 68 | 13 | Leak days, 13 down to 1 months ago | one byte per month (6.4) |
| 69 | 1 | Leak days, current month | as above |
| 70 to 121 | 52 | Monthly indexes, 13 down to 1 months ago | 13 x uint32 LE, pulses |
| 122 to 123 | 2 | CRC | 4.2 |

- Without the tail the payload is 34 bytes (L = 52). With it the payload is 106 bytes (L = 124).
- Ordering check [observed: our captures]: on one meter a month with four leak days is the current-month byte (69) in an April capture and the "3 months ago" byte (66) in a July capture. Its monthly indexes shift by the same three positions.
- The apps treat a `0x40` reply as implausible unless the clock is a valid date and time, the wake hours are 0 to 23 and the product generation is 1 [verified: apps].

### 6.2 Predefined frames (`0x70`)

Every predefined frame starts with the status byte at byte 16 (5.5). Only frames 7 and 8 have been read from a real meter [observed: PR #165]. All other layouts come from the apps alone [verified: apps]. The frame names are our own descriptions.

**Frame 0, module settings.** L = 102 (104 on a Pulse). It holds the module's full settings, including a credential, so it is not described here and this project never reads it.

**Frame 1, reading with FDR.** L = 129.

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

**Frame 7, full FDR first part.** The apps define L = 135. A real meter sent L = 137 (`0x89`) with two extra bytes before the CRC [observed: PR #165]. Nothing explains those two bytes [unconfirmed].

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
| 133 | 2 | Extra bytes seen on a real meter, meaning [unconfirmed] |

**Frame 8, full FDR second part.** L = 139 (`0x8B`), the same on a real meter [observed: PR #165].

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

| Frame | Description | Payload | L (apps) | L seen on a meter |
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

All but frames 0, 4, 5 and 6 are longer than the 124 bytes our receiver captures today.

### 6.4 Field dictionary

Status for the table: verified: apps, unless a row says otherwise. Bit fields are numbered from bit 0 of the first byte upwards (see Conventions). This is the only order under which the integer fields give the index the meter displays and only the gas capture sets the "other medium" flag [observed: our captures].

| Field | Size | Encoding and meaning |
| --- | --- | --- |
| Index | 4 | uint32 LE, pulses. Volume = index x pulse weight. The apps do not range-check a received index |
| Pulse value | 1 | Pulse weight code. 0 to 7 and 11 to 18 are valid; each run means 0.0001, 0.001, 0.01, 0.1, 1, 10, 100 and 1000 L per pulse in turn (so 4 and 15 both mean 1 L). Any other value is unsupported |
| Medium type | 1 | 0 other, 3 gas, 4 and 10 to 13 heat and cooling, 6 hot water, 7 water, 22 cold water |
| Leak threshold | 2 | uint16 LE, pulses per hour. 0 turns leak detection off. How the meter decides that a day is a leak day is [unconfirmed] |
| Diagnostic word | 2 | Byte 0: bit 0 radio wake-up alarm, 1 memory alarm, 2 battery alarm, 3 stored removal alarm, 4 detection alarm, 5 current removal alarm, 6 module state flag (not described here), 7 daily leak event. Byte 1: bit 0 magnetic tamper alarm, 1 option flag (meaning not known), 2 fixed-network (EverBlu) capable, 3 daylight-saving handling, 4 other medium type, 5 hot-water medium, 6 fixed-network mode on, 7 daily backflow event |
| Meter clock, 7 bytes | 7 | Day, month, year (add 2000), weekday, hour, minute, second, all binary. Weekday 0 means "open all week"; otherwise 1 = Monday to 7 = Sunday (section 3) |
| Meter clock, packed | 5 | The first 4 bytes as one LE word: bits 0 to 5 second, 6 to 11 minute, 12 to 16 hour, 17 to 21 day, 22 to 24 weekday, 25 to 28 month, 29 to 31 unused. Byte 4 is the year (add 2000) |
| Packed date | 2 | Bits 0 to 4 day, 5 to 7 the low 3 bits of the year, 8 to 11 month, 12 to 15 the high 4 bits of the year (year = 2000 + the 7-bit value) |
| Event-log date | 2 | Bits 0 to 4 day, 5 to 8 month, 9 to 15 year (add 2000) |
| Peak date | 3 | Hour, then a packed date |
| Battery lifetime | 1 | Months of battery life left, falling by one each calendar month [also observed: our captures]. The apps treat 0 to 250 as months. Higher values: section 10 |
| Meter ID | 10 or 12 | ASCII, stored reversed: reverse the bytes, read NUL as a space and trim. A byte above `0x7F` makes the field invalid |
| Extended meter ID | 17 | As meter ID |
| Wake-up profile | 3 | Opening hour, closing hour, weekday mask (bit 0 Monday to bit 6 Sunday open) |
| Interrogation counter | 1 | Count of radio reads; wraps from 255 to 0 [also observed: our captures] |
| Configuration counter | 1 | Count of radio configurations |
| Product generation | 1 | 1 on every meter seen |
| Backflow | 6 | uint32 LE backflow index in pulses, then 14 monthly flags (flag 0 current month, flag k = k months ago), then 2 unused bits |
| Leak days, 14-byte form | 14 | One byte per month: bits 0 to 6 the number of days with a leak, bit 7 "stored" (the month has been closed and recorded). Byte 0 is the current month, then 13, 12 down to 1 months ago |
| Leak days, `0x40` form | 13 + 1 | The same per-month byte: 13 bytes for 13 down to 1 months ago, then the current month. The apps ignore bit 7 of the current-month byte, which is set in every capture [observed: our captures] |
| Monthly indexes (`0x40`) | 52 | 13 x uint32 LE cumulative index in pulses, oldest month first. A non-zero value is always a reading. A zero is "not recorded" on a plain `0x40` read (section 10) |
| Enhanced alarms | 3 | Byte 0: bit 0 corrupt data, 1 battery, 2 stored removal, 3 detection, 4 current removal, 5 magnetic tamper, 6 checksum, 7 settings changed. Byte 1: bit 0 backflow this year, 1 leak this month, 2 leak this year, 3 this year's index below threshold, 4 this year's index above threshold, 5 last year's below, 6 last year's above, 7 peak this year. Byte 2: bit 0 meter blocked, 1 meter reversed, 2 clock changed, 3 radio wake-up alarm, 4 fixed-network mode on, 5 to 7 unused |
| Water-intelligence flags | 6 | Three 2-byte groups (volume above threshold, volume below threshold, peaks above threshold), each with 13 monthly flags (flag k = k + 1 months ago) then 3 unused bits |
| FDR settings | 3 | Byte 0 start hour (0 to 23). Byte 1 bits 0 to 4 start day (1 to 31; for weekly, 1 = Monday to 7 = Sunday), bits 5 and 6 period (0 monthly, 1 weekly, 2 daily, 3 hourly), bit 7 unused. Byte 2 bits 0 to 3 turn factor (0 to 4 = x1, x10, x100, x1000, x10000), bits 4 to 7 resolution (8.1) |
| Peak threshold, highest peak | 2 | uint16 LE, pulses per minute |
| Peak values | 2 each | uint16 LE, pulses per minute |
| Volume above or below threshold reading | 7 | uint32 LE index, then a turn-factor code, a threshold and a rate |
| Time-of-use and billing indexes | 4 each | uint32 LE, pulses |
| Status byte | 1 | 5.5 |

## 7. Leak data and frame 8

Frame 8 adds the older half of the FDR (section 8) and the time-of-use and billing indexes. Everything else in it is also in the `0x40` reply: battery (`0x40` byte 31), leak threshold (16 to 17), counters (48 and 49), group (43) and 14 months of leak days (56 to 69; frame 8 puts the current month first, `0x40` puts it last) [verified: apps].

- The apps always show the current month's leak days and hide a past month whose "stored" bit is clear [verified: apps].
- The enhanced alarms (yearly backflow, monthly and yearly leak, tamper, meter blocked and others) are not in frame 8 or in `0x40`. They are in frames 1 to 5, 7 and 9 and in block 20 [verified: apps]. The `0x40` reply has only the older 16-flag diagnostic word.
- From `0x40` alone a reader already has the leak threshold, 14 months of leak days and the "daily leak event" flag (byte 22 bit 7).

## 8. Full FDR (stored consumption history)

### 8.1 What is stored

- Each module keeps one FDR history: 180 bytes of consumption per interval (not cumulative indexes) plus a 4-byte global index [verified: apps].
- The FDR settings (6.4) fix the period (monthly, weekly, daily or hourly), the start day and hour, the turn factor and the value width. A module has one period, chosen by whoever set it up. A read cannot change it [verified: apps].
- Value width and depth [verified: apps]:

| Resolution code | Value type | Values in 180 bytes |
| ---: | --- | ---: |
| 0 | int32 LE | 45 |
| 1 | uint16 LE | 90 |
| 2 | int16 LE | 90 |
| 3 | uint8 | 180 |
| 4 | int8 | 180 |
| 5 | irrigation, not supported by the apps | |

- Reserved values [verified: apps]: uint16 65535 overflow and 65534 "negative, cannot be shown"; uint8 255 overflow and 254 negative; int16 -32768 overflow; int8 -128 overflow; int32 none. A value of 0 means either no consumption or not recorded (8.3, step 6).
- The global index is the cumulative index, in pulses, at the end of the newest interval. The apps round it down to a multiple of the turn factor before applying the pulse weight [verified: apps].
- The meter read in PR #165 is set to monthly with int32 values [observed: PR #165]. Why the PR reports 43 months of history rather than 45 is [unconfirmed].

### 8.2 How it is read

| Read | FDR content |
| --- | --- |
| `0x70` frame 7 | Global index and the newest 88 bytes |
| `0x70` frame 8 | The older 92 bytes |
| `0x70` frame 1 or 2 | Global index and the newest 48 bytes |
| `0x70` frame 3 | Global index and the newest 24 bytes |
| `0x6A` blocks 25 to 28 | The same pieces by block |

The apps use frame 8's bytes only together with frame 7's [verified: apps]. The FDR settings needed to split the bytes into values come from frame 7 (or frames 1 to 3).

### 8.3 Order and dating

Status: verified: apps; observed: PR #165 (steps 1 to 3 give the same result).

1. Join frame 8's 92 bytes and then frame 7's 88 bytes.
2. Cut into values of the configured width (little-endian) and reverse the list. Item 0 is now the newest completed interval (the last value of frame 7).
3. Multiply valid values by the turn factor, then by the pulse weight.
4. Find the newest interval boundary from the meter clock. Frames 7 and 8 have no clock, so it must come from another read (for example `0x40`). Monthly: the start day (clamped to the month length) at the start hour, this month if already passed, otherwise last month. Weekly: the most recent start weekday at the start hour. Daily: the most recent start hour. Hourly: the start of the current hour.
5. Item i covers the time from the boundary minus i + 1 periods to the boundary minus i periods.
6. For a zero value, find the calendar month in which its interval ends and check that month's "stored" bit in the 14-byte leak-day history (frame 8 bytes 23 to 36). Set means a real zero; clear means not recorded. A zero ending in the current month counts as a real zero. One ending more than 13 months back is unknown.

The apps' own date arithmetic differs from these rules at a few edges (inside the start hour, weekly boundaries with a non-zero minute and second, start days clamped in short months). PR #165 follows the plain rules above.

### 8.4 Daily and hourly history

- Daily or hourly FDR exists only on a module set up that way. The FDR settings (frame 7 bytes 23 to 25, frame 1 byte 35, frames 2 and 3 byte 31) show which period a module uses.
- At one byte per value an hourly history holds 7.5 days. With unsigned values, a x1 turn factor and 1 L per pulse, an hour is capped at 253 L [verified: apps].
- Whether a module with daily or hourly FDR fills the 13 monthly indexes of the `0x40` reply is [unconfirmed].

## 9. Current flow

- A 4-byte unsigned little-endian value in frame 6 (bytes 34 to 37) and in block 36 of a `0x6A` read [verified: apps]. It is not in the `0x40` reply or in frames 7 and 8.
- The apps label the raw number as cubic metres per hour without scaling it by the pulse weight, unlike every other flow-like field [verified: apps]. Whether the meter's number really is in m³/h is [unconfirmed], as is whether it is instantaneous or averaged. No Itron app displays it.
- A block read of ID 36 alone gives a 5-byte payload (L = 23). A capture of frame 6 or block 36 while water runs at a known rate would settle the unit.

## 10. "Not available" markers and `0xFF`

| Field | Value | Meaning | Status |
| --- | --- | --- | --- |
| Battery lifetime | 0 to 250 | Months left | verified: apps |
| Battery lifetime | Above 255 - 12 x (current year - serial year), up to 255. On any module read after its serial year this includes `0xFF` | Past its expected life (below) | verified: apps |
| Battery alarm | Diagnostic word byte 0 bit 2; enhanced alarms byte 0 bit 1 | Set by the meter; the condition is not known | verified: apps |
| Interrogation counter | 0 to 255 | All ordinary counts; `0xFF` is followed by `0x00` | verified: apps; observed: our captures |
| Index | 0 and up | 0 is a valid reading | verified: apps |
| Monthly index (`0x40`) | 0 | Not recorded. The apps count a zero as a reading only in data rebuilt from frame 1 | verified: apps |
| Leak-day byte | bit 7 clear | Month not closed; its leak count is not valid. `0x80` is a recorded month with no leak days | verified: apps |
| FDR value | 0 | Unknown until checked against the "stored" bit (8.3) | verified: apps |
| FDR value | 65535, 255, -32768, -128 | Overflow | verified: apps |
| FDR value | 65534, 254 | Negative consumption the unsigned form cannot hold | verified: apps |
| Time field | seven zero bytes | Do not set the clock | verified: apps |
| Clock weekday | 0 | Open all week, not "unknown" | verified: apps |
| Meter ID | NUL bytes | Padding | verified: apps |
| Pulse value | not 0 to 7 or 11 to 18 | Unsupported; do not scale | verified: apps |
| Wake hours | above 23 | Invalid reply | verified: apps |

**Battery `0xFF` (#170).** The Itron configuration tool decides how to show the battery byte from the byte, the module's year (the first two digits of the serial) and the current calendar year [verified: apps]:

- Age in months = (current year - (2000 + serial year)) x 12, in whole calendar years.
- If the byte is greater than 255 minus that age, the tool shows the battery as past its expected life instead of a number.
- Otherwise it shows the byte as months below 24, or rounded to years from 24 up.
- Nothing is flagged in the module's year of manufacture, when the serial is shorter than 9 digits or when the serial year is later than the current year. The test is strict: a byte equal to the limit is shown as a number.

The byte falls by one each calendar month: one meter read 95 and then 92 three months later, another 174, 173 and then 171 [observed: our captures]. A byte that started no higher than 255 in the serial year cannot exceed the limit, so a higher value has passed zero and wrapped or has been rewritten. That is an inference: no capture shows the step [unconfirmed]. For a 2014 module read in 2026 the limit is 255 - 144 = 111, so `0xFF` shows as past its expected life. The #170 frame also has the battery-alarm bit set. It is the only capture with that bit and the only one the rule flags [observed: our captures].

So `0xFF` does not mean "not reported". It is one value of an age-dependent "past expected life" range.

## 11. Water and gas

- One Cyble family and one command set serve every medium, with product code `0x45` [verified: apps]. There is no gas-specific frame or history.
- Frames 1, 2, 3, 7 and 9 and block 5 carry a medium type byte. The `0x40` reply does not; it has only the "other medium" and "hot water" flags (byte 23 bits 4 and 5) [verified: apps].
- Units come from the pulse value (`0x40` byte 46): a gas Cyble counts pulses like a water Cyble [verified: apps]. The one gas capture (#32) has pulse value 5 (10 L per pulse) and the "other medium" flag set, which agrees [observed: our captures]. A fixed gas divisor of 100 (index / 100 = m³) is only right for pulse value 5 or 16.
- Leak, backflow, peaks and thresholds are in pulses for every medium. In the gas capture they are all 0, so whether a gas module records them is [unconfirmed].

## 12. Open questions

- What bytes 1, 14 and 15 of the envelope mean beyond the values seen (4.1).
- What the meter's acknowledgement contains on our meters (section 3).
- Whether the meter checks the reader address (2.3) and whether a Pulse module answers a request addressed with `0x45` (2.2).
- How much timing slack the meter allows between the end of a request and the start of its reply.
- Whether leaving out the reader's final acknowledgement has any effect on the meter (section 3).
- Whether our meters answer on a Sunday (section 3).
- The two extra bytes in a real frame 7 (6.2).
- Whether the status byte of a normal reply uses the error-code table (5.5).
- How a meter treats a partly non-zero time field (5.2).
- Whether new-generation Basic modules answer `0x40` (5.6, #156).
- Whether a meter accepts a `0x6A` block read (5.4).
- The current-flow unit and averaging period (section 9).
- What makes a day count as a leak day (6.4).
- Whether daily or hourly FDR modules fill the `0x40` monthly indexes (8.4) and why PR #165 reports 43 months (8.1).
- What increments the watchdog counter (6.1) and what the frame code byte in `0x41` and `0x43` replies means (5.3).
- Whether gas modules record leak and backflow data (section 11).

## Sources

Every public source is listed with its date in [SOURCES.md](SOURCES.md) (this folder) and in the radio-layer [SOURCES.md](../2026-11-30_radio-layer-prior-art/SOURCES.md) (P, C, E, D and S IDs).
