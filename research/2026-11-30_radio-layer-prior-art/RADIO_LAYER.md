# Phase 6b: RADIAN radio layer against prior art

Date: 2026-11-30. Source IDs refer to [SOURCES.md](SOURCES.md). Our values are taken from `src/core/cc1101.cpp`, `src/core/utils.cpp` (`Make_Radian_Master_req`, `encode2serial_1_3`) and sections 2 and 3 of the project's protocol description ([RADIAN_READ_PROTOCOL.md](../../docs/protocol/RADIAN_READ_PROTOCOL.md), [#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)).

> **Editor's note (December 2026).** Julien's raw 2016 capture (`out_raw.zip`, listed as not retrievable in SOURCES.md) has since been recovered from the Wayback Machine and decoded three times independently. It overturns three points below. Bytes 14 and 15 of the real handheld's request are `00 0A`, followed by the command `40`, in all 88 requests; SigmaPic's `00 28` is the same bits read two positions off. So the `0x28` rows in the byte 15 table and the "Byte 14 and 15: (0x00 0x28)????" quote describe a misreading, not what the handheld sent. The handheld sends 3 stop bits per byte (the meter 2), so "We send 3 stop bits: confirmed as accepted, not as what the handheld sends" no longer holds: it is what the handheld sends. The handheld's own address in all 147 good frames it sent is `00 45 20 0A 50 14`, the reader address our firmware sends, so "The reader address appears to be arbitrary" in section 3 has no support: the other address in C1 is only a worked example. Details and links: [RADIAN_READ_PROTOCOL.md](../../docs/protocol/RADIAN_READ_PROTOCOL.md), sections 3 and 4. Separately, "2 channels" (section 5) is most likely a translation of P1's own "2 voies" (p.7), which P7 describes as symmetrical two-way communication: a two-way link, not a second channel. The text below is left as written.

Overall: no manufacturer document below the "FSK, 433.82 MHz, 10 mW, wakes every 2 s" level exists in public. The RADIAN association made the specification confidential to members (P5). Two independent captures matter most:

- the 2016 Maison Simon handheld capture (C1, C3), which is the true origin of every value our firmware uses;
- a 2025 rtl_433 capture of a Sontex RADIAN response (C2), which is the first independent RADIAN frame from a different manufacturer and which I decoded for this note.

Everything in GitHub projects (D1 to D6) descends from C1 and C3 and adds no independent evidence.

## 1. Wake-up

**Ours:** 616 bytes of `0x55` (4928 bits of `01`, about 2.05 s at 2400 bit/s), sent as one unbroken carrier, then the request. The meter is assumed to sniff every 2 s. The protocol description notes the Itron app offers 2.0, 2.5 and 3.0 s (default 2.0).

| Source | What it says | Tag |
| --- | --- | --- |
| P1, p.4 | "le produit est réveillé toutes les 2 sec"; diagram shows 10 ms awake every 2 s. "Le réveil n'est possible que du lundi au samedi." Listening window programmable: "module livré seul: valeur par défaut de 0h00 à 24h00", "Module livré sur compteur: valeur par défaut de 6h00 à 18h00", "Plage conseillée: 12h00 par jour". | primary |
| P2 | "Période de réveil: Toutes les 2 secondes". | primary |
| P3 | "wake-up signal => awaken mode / my address ? yes => let's communicate ! / no => back to stand by". | primary |
| P6 | Wake-up period "none for 433MHz (master)", "every 4 seconds for 921". The 10 ms every 4 s profile is the 921 MHz side. | primary |
| C1, wiki | "Long preamble for meter wake-up: 4928 bits (2464 x 01)", "Short preamble for other frames: 80 bit (40 x01)", "meter wakes-up every 2 seconds". | capture |
| C1 | "Master request to be predeced by 2s of 2464*01". | capture |
| C1, fred (04/2016) | "2.5s of 0/1 @1.2khz followed by a frame". 1.2 kHz is the fundamental of `01` at 2400 bit/s, so the pattern matches ours; the length is his estimate. | capture (hearsay figure) |
| C3, `cc1101.c` line 636 | "2s de WUP". | capture |
| E4 | A walkie-talkie hears "the 'long' beep around 2 seconds". | experiment |
| D6 | Uses a flat 3 s wake-up. | derived |

**Verdict: confirmed, with one new detail.**

- 4928 bits of `01` matches the only measured figure (C1) exactly. Our firmware's 616 bytes is that figure.
- The 2 s sniff period and the 10 ms awake time are now confirmed by the manufacturer (P1, P2). Previously they came only from the wiki.
- New detail: 4928 bits is only about 50 ms longer than one 2 s sniff period. The real handheld was estimated at about 2.5 s (fred) and the Itron app offers 2.5 and 3.0 s. If a module's sniff clock runs slow, or its 10 ms look falls at the very end of our burst, 2.05 s leaves little margin. No source gives a measured minimum.
- Days: P1 says wake-up is possible only Monday to Saturday. This is primary support for the protocol description's "closed on Sundays" (section 2.4). Field reports (E1, E4, E7) say weekdays only, so many utilities also close Saturday through the programmable window.

## 2. Line coding

**Ours:** 2-FSK, NRZ, 1 start bit (0), 8 data bits LSB first, 3 stop bits (1) per byte in the request. The meter sends 2 stop bits plus about 0.25 bit of idle. Transmit sync: `0101`, 34 zeros, 34 ones (bytes `50 00 00 00 03 FF FF FF FF` sent MSB first) after the wake-up.

| Source | What it says | Tag |
| --- | --- | --- |
| C1 | "Baudrate: 2400 bits/sec", "lsb first", "1 start bit / No parity / 2 or 2.5 stop bits". S2 adds "Modulation FSK, NRZ asynchrone". | capture |
| C1 | Request "encapsulated in 1 start bit / No parity / 2.5 stop bits (works also with 2bit and 3bit)". | capture |
| C1 | "Sync pattern starts with low level during 14.3ms followed by a high level during 14.3ms". 14.3 ms is 34.3 bit times. | capture |
| C1, fred (04/2016) | "we did not identify start + stop + parity bits, but we noticed that each byte was separated by 3 bits when it is the reading tool which speaks and 4 bits when it is the counter which speaks". | capture (interpretation unclear) |
| C2, my decode of bennesp's capture | NRZ, LSB first, start bit 0 and exactly 2 stop bits after each of the 208 inter-byte gaps (at 416 µs sampling, so a quarter-bit idle would not show). Preamble before the frame: 80 alternating bits, 37 zeros, 41 ones. | capture (Sontex, not Itron) |
| C3, lines 639-646 | Meter frames start with "34ms 0101...01", "14.25ms 000...000", "14ms 1111...11111". | capture |
| S1 | "UART 8N2: start=0, 8 data bits LSB-first, no parity, two stops=1". Built from C1 and C2. | secondary |
| E1, Cristian (03/2022) | Changed to `"0"byte"11"` instead of `"0"byte"111"` and raised deviation, then saw "a very weak response" that he could not decode. In 06/2022 he got stable reads with unmodified psykokwak code, which sends 3 stop bits. | experiment |
| S4 | Our own 2026-01-19 announcement says RADIAN "uses Manchester encoding". | secondary, wrong |

**Verdict:**

- **NRZ, LSB first, start bit 0: confirmed** by C1 and independently by C2.
- **Meter sends 2 stop bits: confirmed** by C1 ("2 or 2.5") and by C2. C2 is a different manufacturer, so 8N2 looks like a RADIAN link-layer rule, not an Itron detail.
- **We send 3 stop bits: confirmed as accepted, not as what the handheld sends.** The wiki says 2.5 is the reference and 2 and 3 both work. Every working project sends 3, including the Cyble Basic v1.1 read in E2. fred's "3 bits" between handheld bytes most simply reads as start plus 2 stop bits, so the real handheld probably sends 2 (or 2.5). His "4 bits" for the meter conflicts with our own captures and with C2, both of which show 2 stop bits; it may include the quarter-bit idle and rounding. Treat that half as unresolved.
- **Transmit sync: confirmed.** 34 zeros and 34 ones match the 14.3 ms and 14.25 ms figures. C2 shows a Sontex meter using 37 and 41, so receivers should not demand an exact count.
- **New detail:** non-wake-up frames start with a short 80-bit `01` preamble (C1, C2 and C3's "34ms 0101"). Section 2 of our protocol description can say so.
- **Correction for our own docs:** the "Manchester" claim in S4 is wrong.

## 3. The 16-byte envelope

**Ours (request):** `13 10 00 45 YY SS SS SS 00 45 20 0A 50 14 00 0A` then `40` and the CRC. Response bytes 14-15 = `00 01`. The protocol description calls bytes 1, 14 and 15 unexplained because the Itron apps never see them.

| Source | What it says | Tag |
| --- | --- | --- |
| C1, frame table | Columns "Length / Control / Spacer / Receiver Address / Spacer / Sender Address / Spacer / Data + Checksum". Request `13 10 00 45 10 01 E2 40 00 45 67 89 AB CD 00 0A 40 DA DC`; meter ACK `12 06 00 [master] 00 [meter] 00 0A 90 9E`; response `7C 11 00 [master] 00 [meter] 00 01 08 00 ...`; master ACK `12 06 00 [meter] 00 [master] 00 0A 23 93`. Master address `45 67 89 AB CD` is a placeholder. | capture plus worked example |
| C1, SigmaPic (04/2016) | From Julien's capture of a real handheld: request "Byte 14 and 15: (0x00 0x28)????", "Byte 16: ?", CRC at 17-18 (19 bytes, the same length as ours). The meter's first reply (18 bytes): "Byte 14 and 15: (0x00 0x28)????". The data reply: "Byte 14 to 121: Data", CRC at 122-123. | capture |
| C2, my decode | Response `D1 11 4D EE 14 00 1E A1 4D EE 12 0D AA 17 00 0B 68 B9 B9 68 ...`. L = 0xD1 = 209, the full frame length including the CRC. Control `0x11` = response. Two 6-byte address fields; each starts `4D EE`, which read big-endian is the M-Bus manufacturer code "SON" (Sontex). Bytes 14-15 = `00 0B`. A wired M-Bus long frame starts at byte 16. | capture (Sontex) |
| S1 | Control 0x10 request, 0x06 ack, 0x11 response. Treats the C2 frame as 5-byte addresses plus a "RADIAN-specific 4-byte prefix" that "isn't pinned down". | secondary |
| P3 | "Logical Link Layer: packet numbering". | primary, no detail |
| PR #165 (S5) | Robert's meter answered 0x70 requests built with the same envelope. | secondary |

**Byte 0 (length): confirmed.** L counts every byte including the CRC (C1 examples; C2 L = 209 for a 209-byte frame).

**Byte 1 (control): new detail.** C1 names `0x10` request, `0x06` acknowledge and `0x11` response. C2 shows a Sontex response with `0x11`, so these codes are shared across RADIAN manufacturers. They belong to the RADIAN link layer, which is why the Itron apps (above the RF Master) never see them. No source explains other values.

**Bytes 2-13 (addresses): confirmed, with a hypothesis.**

- C1 puts the receiver first and the sender second. Our working request does the same (meter, then reader). SigmaPic labels the handheld's bytes 2-7 as "sender", but that was a guess from unknown addresses; the working layout says receiver first.
- Each address is 6 bytes on air. C1 splits it as a `00` spacer plus 5 bytes. C2 shows a 2-byte manufacturer code plus 4 bytes. Hypothesis: Itron's `00 45` is the same 2-byte manufacturer or product field, not a spacer plus `0x45`. `0x0045` is not a valid M-Bus three-letter code, so it would be an MFD or RADIAN numbering. No source confirms this.
- Reader address: C1's `45 67 89 AB CD` and our `45 20 0A 50 14` both work. The reader address appears to be arbitrary. SigmaPic thought the real handheld's address "may include an id linked to the manufacturer".

**Byte 14: confirmed as `0x00` in every Itron frame**, called a spacer by C1. C2 also has `0x00`. Whether it is a spacer or the high byte of a 16-bit field (with byte 15) cannot be told apart from the data.

**Byte 15: new detail.** Known values:

| Frame | Byte 15 | Source |
| --- | --- | --- |
| Our request, C1 example request | `0x0A` | ours, C1 |
| C1 example meter ACK and master ACK | `0x0A` | C1 (worked example) |
| Real handheld request (2016) | `0x28` | C1 SigmaPic (capture) |
| Meter's ACK to that handheld | `0x28` | C1 SigmaPic (capture) |
| Itron 124-byte response | `0x01` | ours, C1 |
| Sontex 209-byte response | `0x0B` | C2 |

The real-handheld pair is the only captured request and ACK not made by our lineage. In it the meter's ACK repeats the request's byte 15. The wiki example does the same with `0x0A`. Two hypotheses fit: byte 15 is the "packet numbering" field of P3, which the ACK echoes, or it is a session or function code chosen by the reader. Either way, a real Itron handheld did not send `0x0A`. Byte 16 of that handheld request (our `0x40` read command) was not reported.

## 4. CRC-16/KERMIT

**Ours:** CRC-16/KERMIT (poly 0x1021 reflected as 0x8408, init 0, no final XOR) over bytes 0 to L-3, stored least significant byte first.

| Source | What it says | Tag |
| --- | --- | --- |
| C1 | "CRC-CCITT (Kermit)", polynomial 0x8408, init 0, little endian. Request vector ends `DA DC`. | capture |
| My check | Kermit over the C1 request, meter ACK and master ACK gives `DA DC`, `90 9E` and `23 93`, matching all three examples. | derived check |
| C2, my decode | Kermit over bytes 0..206 (0 to L-3) of the Sontex frame = 0x0B91, stored `91 0B` in bytes 207-208. Matches. | capture |
| S1 | "CRC-16/KERMIT over all bytes except the final two CRC bytes, stored little-endian". | secondary |

**Verdict: confirmed.** C2 is fully independent of our code and of Itron. It confirms the CRC covers the length and control bytes as well as the payload. No primary source names the CRC.

## 5. Timing and RF

**Ours:** 433.82 MHz, 2-FSK, DEVIATN 0x15 (5.157 kHz), 2.4 kbit/s. Receive filter 58 kHz. Receiver sync `0x5550` at 2.4 kbit/s, then `0xFFF0` at 9.6 kbit/s. ACK wait 150 ms, data wait 1000 ms. Protocol description: ACK ends about 190 ms after our transmission, data starts about 110 ms after the ACK and lasts about 582 ms.

| Source | What it says | Tag |
| --- | --- | --- |
| P1 p.7, P7 | "Fréquence de communication: 433.82 MHz (décalée par rapport à la fréquence 433.92 MHz...)", "Type de modulation: FSK", "Erp ≤ 10 mW", "Temps de relève théorique minimum: < 3 sec/interrogation". P1 p.3 also mentions "2 channels". | primary |
| P3 | "FSK modulation, narrow band", "time to get data from a node: 2-3 s". | primary |
| S2 | "Modulation shift 5 kHz", "Channel bandwidth 25 kHz", "2,400 baud", "+10 dBm", "-105 dBm". | secondary |
| C2 | 416 µs symbols decode cleanly, so 2400 bit/s also holds for Sontex. | capture |
| C3, lines 635-647 | "2s de WUP", "130ms : trame interrogation", "43ms de bruit", then "34ms 0101", "14.25ms 000", "14ms 1111", "83.5ms de data acquitement", "50ms de 111111", again 34 / 14.25 / 14 ms, "582ms de data avec l'index". | capture |
| C4 | Our own TX: two tones about 10 kHz apart, so ±5 kHz deviation on air. | capture (our TX) |
| E1 | "the code provided on this site had a very small deviation", no figure. Later reads worked with the unchanged 0x15. | experiment |
| E3 | "The meter has a very large tolerance for the weak up signal. (maybe 25kHz)". | experiment |
| E7 | Working meters answered at 433.76 to 433.79 MHz on users' CC1101 settings. | experiment |

**Verdict:**

- **Carrier 433.82 MHz and FSK: confirmed** by primary sources. "2 channels" (P1) is unexplained; nothing says what the second channel is.
- **Bit rate 2400: confirmed** by C1 and C2. No primary source states it.
- **Deviation about 5 kHz: no primary source.** S2's "5 kHz shift" agrees, but it does not say whether it means ±5 kHz or 5 kHz in total. The only complaint (E1) came from someone who then succeeded with 0x15. Keep 0x15.
- **Timing: confirmed. The protocol description's figures now have a second source.** Adding C3's figures:
  - 43 + 34 + 14.25 + 14 + 83.5 = about 189 ms from the end of the request to the end of the ACK (protocol description: about 190 ms);
  - 50 + 34 + 14.25 + 14 = about 112 ms from the end of the ACK to the start of data (protocol description: about 110 ms);
  - 582 ms of data (protocol description: 582 ms).
  C3 measured a real handheld session, so these gaps are what the meter does with an Itron tool, not only with our firmware.
- **Request length: weak hint.** C3 gives 130 ms for the handheld's request. With our 72-bit sync and 19 bytes, 2, 2.5 and 3 stop bits give 117, 121 and 125 ms, so the figure cannot separate them.
- **Total exchange:** 2.05 s wake-up plus about 1 s of frames is about 3 s, which matches P1's "< 3 sec/interrogation" and P3's "2-3 s".
- **Frequency tolerance: new detail (experiment only).** E3 suggests a meter accepts a wake-up about 25 kHz off-centre. That fits our frequency scan but is a single report.

## No source found

- What the first two bytes of the Itron address (`00 45`) mean.
- Any byte-1 value other than `0x10`, `0x06` and `0x11`.
- A measured minimum wake-up length.
- What the second channel in P1 is.
- Any primary document with bit-level, frame or CRC detail. P5 suggests none was ever published.
