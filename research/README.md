# Research

Notes on how the EverBlu Cyble meters and their RADIAN radio protocol work, kept so they can be checked and built on. They are evidence for the code and the docs, not user guides: for those, start at [docs/README.md](../docs/README.md).

Each folder is dated and covers one piece of work. Every statement in a note names its source, and each note says how well supported its statements are.

| Folder | Contents |
| --- | --- |
| [2026-11-30_radian-protocol-spec/](2026-11-30_radian-protocol-spec/) | The read-only protocol: [RADIAN_READ_PROTOCOL.md](2026-11-30_radian-protocol-spec/RADIAN_READ_PROTOCOL.md) covers addressing, the read commands, frame layouts, field sizes, byte order and the meaning of `0xFF` and other "not available" values ([#194](https://github.com/genestealer/everblu-meters-esp8266-improved/issues/194)), [SOURCES.md](2026-11-30_radian-protocol-spec/SOURCES.md) lists the sources |
| [2026-11-30_radio-layer-prior-art/](2026-11-30_radio-layer-prior-art/) | The radio layer (wake-up, line coding, envelope, CRC, timing) checked against every public source found: [RADIO_LAYER.md](2026-11-30_radio-layer-prior-art/RADIO_LAYER.md) gives a verdict per item, [SOURCES.md](2026-11-30_radio-layer-prior-art/SOURCES.md) lists the sources |

Raw material (third-party apps and downloads, correspondence, captures and working notes) is kept out of Git in `research-data/`. Notes in this folder never include code or text copied from vendor software, and never describe commands that write to a meter: see [LEGAL_NOTICE.md](../docs/LEGAL_NOTICE.md#protocol-research-in-this-repository).
