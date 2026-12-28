# Phase 6b sources: EverBlu RADIAN radio layer prior art

Search date: 2026-11-30. Read-only: nothing was posted, no meter was transmitted to and no code was copied.

Tags:

- **primary**: manufacturer, RADIAN association, regulator or standard.
- **capture**: independent on-air capture by someone other than us.
- **experiment**: a user's field test or observation, not a capture.
- **derived**: code or text descended from the Maison Simon `radian_trx` work. Count all of these as one source.
- **secondary**: summary, hearsay or a decoder built from the sources above.

IDs are used in [RADIO_LAYER.md](RADIO_LAYER.md).

## Primary

| ID | Source | Date | Tag | Summary |
| --- | --- | --- | --- | --- |
| P1 | "Dossier technique Produit Cyble RF", Actaris Marketing France. Live copy: <https://na.itron.com/o/commerce-media/accounts/-1/attachments/3826212> (also fr.doczz.net/doc/411472). Local: `docs/datasheets/itron/cyble-rf-maj-2007-dossier-technique-en.md` | 06/2007 (some page headers 09/2004) | primary | Tender technical file marked "Confidentiel". p.4: "le produit est réveillé toutes les 2 sec", 10 ms awake per 2 s, "Le réveil n'est possible que du lundi au samedi", listening window default 0h00-24h00 (module alone) or 6h00-18h00 (on meter). p.7: 433.82 MHz, FSK, 2 voies, ERP ≤ 10 mW, 600 m, "< 3 sec/interrogation". p.8: EN 300 220-3, 12 h/day Monday to Saturday lifetime basis. No bit-level detail. |
| P2 | Actaris Cyble RF brochure F5943, <http://mbrochand.free.fr/PPE_0506/Compteur_eau/F5943_cybleRFVACATRIS.pdf> | c. 2005-06 | primary | Search snippet only: "Période de réveil: Toutes les 2 secondes", "Temps de relève <3 sec/interrogation". |
| P3 | "The Radian Protocol", <https://web.archive.org/web/20010604094756/http://www.radianprotocol.com/protocol.htm>. Local: `docs/datasheets/radian-association/` | archived 2001-06-04 | primary | Slide-level: "physical layer: FSK modulation, narrow band", "Logical Link Layer: packet numbering", half duplex, relaying up to 7 nodes, "wake-up signal => awaken mode / my address ? yes => let's communicate ! / no => back to stand by", "time to get data from a node: 2-3 s". |
| P4 | "The Association" and "Marketing and Technical Achievements", <https://web.archive.org/web/20010223175532id_/http://www.radianprotocol.com:80/association.htm> and <https://web.archive.org/web/20010224062010id_/http://www.radianprotocol.com:80/achievments.htm> | archived 2001-02 | primary | Association created 1998. "Version 1.0 of the Radian protocol - based on the MFD radio protocol originally developed by founder member ITRON - has already been published for members". Interfaces to M-BUS and DLMS. Member of CEN TC 294 WG5. Founders include Itron, Schlumberger, EDF, Gaz de France, Aquametro, Sontex and Viterra. |
| P5 | "Rules", <https://web.archive.org/web/20010604100510/http://www.radianprotocol.com/rules.htm> (local copy: `docs/datasheets/radian-association/radianprotocol-intern-rules.md`) | archived 2001-06-04 | primary | By-laws Article 4 keep MFD and RADIAN protocol information confidential to members. This is why no public specification exists. |
| P6 | "EverBlu Collector Technical Information", Itron. Local: `docs/datasheets/itron/everblu-collector-technical-information.md` | undated | primary | 433 MHz side is "MFD (RADIAN user group)" with "Same specifications as for the EverBlu Cyble". Wake-up period "none for 433MHz (master)", "every 4 seconds for 921". |
| P7 | "EverBlu Cyble Enhanced" brochure, <https://na.itron.com/documents/44647/3810184/EverBlu_Cyble_Enhanced_pb_EN_09-11.pdf> (403 when fetched; local copy `docs/datasheets/itron/everblu-cyble-enhanced-brochure-en.md`) | 09/2011 | primary | "Frequency carrier 433.82 MHz", "Radiated power ≤ 10 mW", "Symmetrical 2-way", radio on duty during working hours. |
| P8 | Itron France EU declaration of conformity, ref 801-1026-00-(AB). Local: `docs/datasheets/itron/cyble-eu-declaration-of-conformity-2021-11.md` | 2021-11-02 | primary | RED 2014/53/EU, EN 300 220-1 v3.1.1, notified body LCIE. Lists Cyble NRF and OMS wM-Bus 434 variants. No radio parameters beyond the standard. |

## Independent captures

| ID | Source | Date | Tag | Summary |
| --- | --- | --- | --- | --- |
| C1 | Maison Simon wiki, "Cyble RF 433Mhz", <https://www.lamaisonsimon.fr/wiki/doku.php?id=maison2:compteur_d_eau:compteur_d_eau> (dead, 404). Wayback: <http://web.archive.org/web/20240225161438/https://www.lamaisonsimon.fr/wiki/doku.php?id=maison2:compteur_d_eau:compteur_d_eau>. Local: `docs/datasheets/maison-simon/water-counter-wiki.md` | main text 2011-2017, comments 2015-2022 | capture (Julien's SDR captures of a real handheld, 2016) plus secondary text | Long preamble 4928 bits, short preamble 80 bits, sync 14.3 ms low then 14.3 ms high, UART 2400 LSB first, "2 or 2.5 stop bits", request "2.5 stop bits (works also with 2bit and 3bit)", frame table with spacers, CRC Kermit. Comments by fred and SigmaPic (04/2016) describe the real handheld capture. No licence stated. |
| C2 | rtl_433 issue #3408 "Add 8n2 decoding option in flex decoders", <https://github.com/merbanan/rtl_433/issues/3408>, comment by bennesp | 2025-11-20 | capture | 2490-bit RTL-SDR capture of one RADIAN response from a Sontex heat cost allocator (address prefix `4D EE` = M-Bus code "SON"). I decoded it myself: 13 idle bits, 80 alternating bits, 37 zeros, 41 ones, then 209 bytes with exactly 2 stop bits after every byte, CRC-16/KERMIT over bytes 0..L-3 matches (0x0B91, little-endian), bytes 14-15 = `00 0B`, then a wired M-Bus `68 B9 B9 68` telegram. |
| C3 | `radian_trx` original source, 2017, from the Maison Simon wiki. Local: `docs/datasheets/maison-simon/radian_trx/cc1101.c` lines 635-647 | 2017-07-29 | capture (timings measured from Julien's handheld capture), code is the ancestor of all derived projects | Timing comment `scenario_releve`: "2s de WUP", "130ms : trame interrogation", "43ms de bruit", "34ms 0101...01", "14.25ms 000...000", "14ms 1111...11111", "83.5ms de data acquitement", "50ms de 111111", "582ms de data avec l'index". No licence stated. |
| C4 | Enalil, "Cyble Basic v1.1: TX verified on-channel with an SDR, meter still never ACKs", <https://community.home-assistant.io/t/cyble-basic-v1-1-tx-verified-on-channel-with-an-sdr-meter-still-never-acks/1023683>, plus our issue #156 | 2026-09-02 and 2026-08-05 to 2026-10-11 | capture (of our own transmitter, not the meter) | After -103.7 ppm correction our TX sits on 433.820 MHz; two FSK tones about 10 kHz apart before correction; 123 attempts, no ACK. |

## Experiments and field reports

| ID | Source | Date | Tag | Summary |
| --- | --- | --- | --- | --- |
| E1 | C1 comments by Cristian, local wiki copy | 03/2022 and 06/2022 | experiment | 03/2022: on an AnyQuest Cyble Enhanced that never answered, "I increased deviation and I changed the encode2serial_1_3 code to encode bytes by adding 2 "1"s in the end instead of 3" and saw "a very weak response". 06/2022: stable reads came only after switching to the unmodified psykokwak ESP code; "my Anyquest-Cyble does NOT respond in weekends". |
| E2 | psykokwak-com/everblu-meters-esp8266 issue #19, "Itron AnyQuest Cyble", floreabogdan, <https://github.com/psykokwak-com/everblu-meters-esp8266/issues/19> | 2023-10-30 | experiment | "confirming that it works with Itron AnyQuest Cyble Basic v1.1. You have to be really close to the meter (2 meters) but it does read it." NodeMCU, "no adjustments to pins or code". |
| E3 | psykokwak issue #2, "Questions et Suggestions", GSzabados comments, <https://github.com/psykokwak-com/everblu-meters-esp8266/issues/2> | 2022-06-17 | experiment | "The meter has a very large tolerance for the weak up signal. (maybe 25kHz)"; RTL-SDR showed the meter replying before the reply was decoded. |
| E4 | psykokwak issue #3, "Water counter EverBlu Cyble does not answer", <https://github.com/psykokwak-com/everblu-meters-esp8266/issues/3> | 2022-06 to 2022-07 | experiment | Walkie-talkie hears only the ~2 s wake-up burst; meter on from about 5:49; no replies seen at weekends on an RTL-SDR. |
| E5 | psykokwak issue #15, NickD9 comment, <https://github.com/psykokwak-com/everblu-meters-esp8266/issues/15> | 2023-07-12 | experiment | Logic analyser showed the meter replying while the CC1101 missed it; the cause was reception, not the request. |
| E6 | neutrinus/everblu-meters issue #7 (TRIROG), reported by research agent, not re-read | 2023-04-21 | experiment | A 12/2022 meter answered only with year 23 from the serial prefix. |
| E7 | Home Assistant community threads 358347 (pages 1-3) and 833180 (page 4); forum.hacf.fr thread 81773 | 2021-11 to 2026-07 | experiment / secondary | Working meters found at 433.76 to 433.79 MHz; weekday-only replies reported; ibrtdlo97 (2026-06-23) has a second AnyQuest Cyble Basic V1.1 that never answered. |

## Derived code (one lineage, all from `radian_trx`)

| ID | Repository | Date | Licence | Notes |
| --- | --- | --- | --- | --- |
| D1 | neutrinus/everblu-meters, <https://github.com/neutrinus/everblu-meters> | 2022-02-08 | unknown ("The license is unknown") | Same 616-byte wake-up, `encode2serial_1_3`, DEVIATN 0x15, sync 0x5550 / 0xFFF0. |
| D2 | psykokwak-com/everblu-meters-esp8266 | 2022-05 | none found | ESP port of D1; ancestor of this repository. |
| D3 | hallard/everblu-meters-pi and -esp32 | 2025-2026 | none found | Same registers. |
| D4 | reidys/Itron-EverBlu-Cyble, Sirus10/consoEAU, amof/everblu-meters-esp8266, haade.fr guide | 2022-2026 | none found | amof notes TX FIFO underflow from fixed 30 ms refills (our firmware already prefills and uses GDO2). |
| D5 | jonnyry/everblu-cyble-reader-rpi-python | 2026-04 to 06 | none found | Python port of D1; keeps 3 stop bits. |
| D6 | dredzik/esp32-cc1101-cyble-micropython | 2025-11-23 | MIT | Uses a flat 3 s wake-up. |

## Secondary

| ID | Source | Date | Tag | Summary |
| --- | --- | --- | --- | --- |
| S1 | rtl_433 RADIAN decoder, commit dd7ac20 "Add RADIAN/RADIAN0 meter transport decoder", `src/devices/m_bus.c`, <https://github.com/merbanan/rtl_433/commit/dd7ac204aff9616d0dd890e17433f104042fc6a5> | 2026-07-19 | secondary (built from C1 and C2); GPL-2.0-or-later, notes read, no code copied | "FSK PCM at 2400 baud", "UART 8N2: start=0, 8 data bits LSB-first, no parity, two stops=1", CRC-16/KERMIT little-endian, body wraps a wired M-Bus telegram. Uses 5-byte addresses and calls bytes 12-15 a "RADIAN-specific 4-byte prefix". |
| S2 | La Maison Simon wiki "sonde_eau_radio" page, PDF attached to C2 (<https://github.com/user-attachments/files/23654401/la-maison-simon-wiki.pdf>). Local: `docs/datasheets/maison-simon/water-counter-wiki-summary.md` | before 2025 | secondary (possibly copied from a reader-tool manual, unproven) | "Modulation shift 5 kHz", "Channel bandwidth 25 kHz", 2400 baud, +10 dBm, -105 dBm sensitivity. |
| S3 | rtl_433 #1954, flipperzero-firmware #2404, wmbusmeters #508 | 2022-2023 | secondary | No decoder; meter only talks when polled; RADIAN is not wM-Bus. |
| S4 | Home Assistant topic 976752, ESPHome announcement by Richard.Huish | 2026-01-19 | secondary (our own post) | States CRC-16/KERMIT, but also says RADIAN "uses Manchester encoding", which contradicts every capture (NRZ). |
| S5 | PR #165 (mnbf9rca) and issue #166 | 2026-09 | secondary; #166 is ChatGPT output | #165 reuses our radio layer unchanged. #166 has no radio-layer content. |
| S6 | Adrian Thomas blog, <https://www.adrian-thomas.com/blog/2025-03-17/reading-my-water-meter-in-home-assistant/> and MarkLabs pointer page | 2025-03-17 | secondary | Setup only. |

## Searched, nothing relevant

- Patents: Google Patents searches for Actaris, Schlumberger Industries and Itron France wake-up and walk-by patents returned only unrelated AMR patents (US5451938A, US4614945A, US8203463B2). Espacenet was not searched interactively.
- EN 13757-4 and ETSI EN 300 220: abstracts only; RADIAN is not mentioned.
- FCC: not applicable at 433.82 MHz. No ANFR or tender documents with bit-level detail were found.
- Jeedom, Domoticz, elektroda.pl, forum-raspberrypi.fr, Italian and Spanish forums: no hits through web search. They were not searched with their own search engines.
- Not retrievable: Julien's `out_raw.zip` and Excel captures (ouinouin.net), tpacri/cyble_reader (404).
