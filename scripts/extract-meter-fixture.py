#!/usr/bin/env python3
"""
Extract decoded meter frame dumps from firmware logs and generate fixture lines.

Works with logs from BOTH MQTT standalone firmware and ESPHome builds.

MQTT standalone (raw Serial) format:
  [CC1101] Full hex dump of decoded frame (122 bytes):
  [000-015]: 7C 44 2D ...
  [016-031]: ...

ESPHome logger format (with component prefix):
  [I][everblu_meter:123]: [CC1101] Full hex dump of decoded frame (122 bytes):
  [I][everblu_meter:124]: [000-015]: 7C 44 2D ...
  [D][everblu_meter:125]: [016-031]: ...

Collect ESPHome logs with: esphome logs your-device.yaml > logs_water_meter_logs.txt
Collect MQTT logs with:    pio device monitor --baud 115200 | Tee-Object capture.log

Frequency scans log one line per step, in both builds:
  Scan 433.898407 MHz: reads=158 RSSI=-59 FREQEST=-1
With --scan-output these become a scan-curve CSV (one row per step, in the
order the scan asked) that the host tests replay as a simulated meter. See
test/fixtures/scan_curves/README.md.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import pathlib
import re
import sys

# Matches hex dump offset lines in both formats:
#   MQTT:     [000-015]: 7C 44 ...
#   ESPHome:  [10:53:27.465][I][everblu_meter:123]: [000-015]: 7C 44 ...
HEX_LINE_RE = re.compile(r"\[(\d+)-(\d+)\]:\s+(.*)$")
HEX_BYTE_RE = re.compile(r"\b[0-9A-Fa-f]{2}\b")

# Matches the raw pre-decode dump header emitted before decoding, e.g.
#   [CC1101] Raw pre-decode RX buffer (748 oversampled bytes):
RAW_HEADER_RE = re.compile(r"Raw pre-decode RX buffer \((\d+) oversampled bytes\)")
# Raw dump rows are comma-separated 0x-prefixed samples: 0x00, 0xFF, 0xF0, ...
RAW_BYTE_RE = re.compile(r"0x([0-9A-Fa-f]{2})")

# ESPHome logger format: [timestamp][level][component:line]: message
# Strip all leading [...][ groups to expose the bare message.
_ESPHOME_PREFIX_RE = re.compile(r"^(?:\[[^\]]*\]\s*)+:\s*")

# One frequency-scan step, logged by FrequencyManager::readAt().
SCAN_STEP_RE = re.compile(
    r"Scan (\d+\.\d+) MHz: reads=(\d+) RSSI=(-?\d+) FREQEST=(-?\d+)"
)
# ESPHome lines start with the time of day, e.g. [09:18:30.707]
_TIME_OF_DAY_RE = re.compile(r"^\[(\d{2}):(\d{2}):(\d{2})(?:\.(\d{1,3}))?\]")


def _strip_esphome_prefix(line: str) -> str:
    """Remove an ESPHome-style log prefix while preserving raw MQTT dump lines."""
    if HEX_LINE_RE.match(line):
        return line
    m = _ESPHOME_PREFIX_RE.match(line)
    return line[m.end() :] if m else line


def _ends_dump(line: str) -> bool:
    """True for a line that belongs to the next read, not to a dump's header."""
    return bool(
        "Full hex dump of decoded frame" in line
        or RAW_HEADER_RE.search(line)
        or SCAN_STEP_RE.search(line)
        or "Waiting for ACK frame" in line
    )


def crc_kermit(data: bytes) -> int:
    crc = 0x0000
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 0x0001:
                crc = (crc >> 1) ^ 0x8408
            else:
                crc >>= 1
    low = (crc & 0xFF00) >> 8
    high = (crc & 0x00FF) << 8
    return (low | high) & 0xFFFF


@dataclass
class ParsedFrame:
    name: str
    decoded: bytes
    volume: int
    battery: int
    counter: int
    time_start: int
    time_end: int
    history_available: int
    crc_valid: int


@dataclass
class RawFrame:
    """A raw (pre-decode) oversampled capture paired with its decoded fields."""

    name: str
    raw: bytes
    volume: int
    battery: int
    counter: int
    time_start: int
    time_end: int
    history_available: int
    crc_valid: int


def parse_fields(decoded: bytes) -> tuple[int, int, int, int, int, int]:
    volume = 0
    battery = 0
    counter = 0
    time_start = 0
    time_end = 0
    history_available = 0

    if len(decoded) >= 22:
        volume = (
            decoded[18] | (decoded[19] << 8) | (decoded[20] << 16) | (decoded[21] << 24)
        )

    if len(decoded) >= 49:
        battery = decoded[31]
        counter = decoded[48]
        time_start = decoded[44]
        time_end = decoded[45]

    if len(decoded) >= 118:
        history_available = 1

    return volume, battery, counter, time_start, time_end, history_available


def validate_crc(decoded: bytes) -> int:
    if len(decoded) < 4:
        return 0

    expected_len = decoded[0] or len(decoded)

    if expected_len > len(decoded):
        # The CRC trailer was never received, so the frame cannot be checked.
        # radian_validate_crc() in the firmware rejects these, and so must the
        # fixture, or the replay test expects a pass the firmware never gives.
        return 0

    if expected_len < 4:
        return 0

    crc_offset = expected_len - 2
    received = (decoded[crc_offset] << 8) | decoded[crc_offset + 1]
    # CRC-16/KERMIT covers bytes [0 .. expected_len-3], INCLUDING the length
    # byte, matching the RADIAN reference and radian_validate_crc() in the
    # firmware. The trailer at [expected_len-2, expected_len-1] is big-endian.
    computed = crc_kermit(decoded[0 : expected_len - 2])
    return 1 if computed == received else 0


def collect_frames(log_text: str, prefix: str) -> list[ParsedFrame]:
    lines = log_text.splitlines()
    frames: list[ParsedFrame] = []
    i = 0
    idx = 1

    while i < len(lines):
        if "Full hex dump of decoded frame" not in lines[i]:
            i += 1
            continue

        i += 1
        bytes_out: list[int] = []
        while i < len(lines):
            stripped = _strip_esphome_prefix(lines[i].strip())
            m = HEX_LINE_RE.match(stripped)
            if not m:
                # Skip header/separator lines before the first hex row (e.g. "Offset : Hex Data"),
                # but never into the next read: a dump of 0 bytes has no rows at all.
                if not bytes_out and not _ends_dump(stripped):
                    i += 1
                    continue
                break
            hex_part = m.group(3)
            bytes_out.extend(int(hb, 16) for hb in HEX_BYTE_RE.findall(hex_part))
            i += 1

        if bytes_out:
            decoded = bytes(bytes_out)
            volume, battery, counter, time_start, time_end, history_available = (
                parse_fields(decoded)
            )
            crc_valid = validate_crc(decoded)
            name = f"{prefix}_{idx:03d}"
            frames.append(
                ParsedFrame(
                    name=name,
                    decoded=decoded,
                    volume=volume,
                    battery=battery,
                    counter=counter,
                    time_start=time_start,
                    time_end=time_end,
                    history_available=history_available,
                    crc_valid=crc_valid,
                )
            )
            idx += 1

    return frames


def collect_raw_frames(log_text: str, prefix: str) -> list[RawFrame]:
    """Pair each raw pre-decode dump with the decoded frame that follows it.

    The firmware prints the raw oversampled RX buffer, then decodes it and
    prints the decoded frame. Pairing the two lets the native tests replay the
    *decoder* against a real capture (raw -> decode -> CRC -> parse), not just
    the parser.
    """
    lines = log_text.splitlines()
    frames: list[RawFrame] = []
    i = 0
    idx = 1
    pending_raw: bytes | None = None

    while i < len(lines):
        stripped = _strip_esphome_prefix(lines[i].strip())

        if RAW_HEADER_RE.search(stripped):
            i += 1
            raw_out: list[int] = []
            while i < len(lines):
                row = _strip_esphome_prefix(lines[i].strip())
                tokens = RAW_BYTE_RE.findall(row)
                if not tokens:
                    break
                raw_out.extend(int(t, 16) for t in tokens)
                i += 1
            pending_raw = bytes(raw_out) if raw_out else None
            continue

        if "Full hex dump of decoded frame" in stripped:
            i += 1
            bytes_out: list[int] = []
            while i < len(lines):
                row = _strip_esphome_prefix(lines[i].strip())
                m = HEX_LINE_RE.match(row)
                if not m:
                    if not bytes_out and not _ends_dump(row):
                        i += 1
                        continue
                    break
                bytes_out.extend(int(hb, 16) for hb in HEX_BYTE_RE.findall(m.group(3)))
                i += 1

            if bytes_out and pending_raw is not None:
                decoded = bytes(bytes_out)
                volume, battery, counter, time_start, time_end, history_available = (
                    parse_fields(decoded)
                )
                frames.append(
                    RawFrame(
                        name=f"{prefix}_{idx:03d}",
                        raw=pending_raw,
                        volume=volume,
                        battery=battery,
                        counter=counter,
                        time_start=time_start,
                        time_end=time_end,
                        history_available=history_available,
                        crc_valid=validate_crc(decoded),
                    )
                )
                idx += 1
            pending_raw = None
            continue

        i += 1

    return frames


def to_fixture_line(frame: ParsedFrame) -> str:
    decoded_hex = " ".join(f"{b:02X}" for b in frame.decoded)
    return (
        f"{frame.name}|{decoded_hex}|{frame.volume}|{frame.battery}|{frame.counter}|"
        f"{frame.time_start}|{frame.time_end}|{frame.history_available}|{frame.crc_valid}"
    )


def to_raw_fixture_line(frame: RawFrame) -> str:
    raw_hex = " ".join(f"{b:02X}" for b in frame.raw)
    return (
        f"{frame.name}|{raw_hex}|{frame.volume}|{frame.battery}|{frame.counter}|"
        f"{frame.time_start}|{frame.time_end}|{frame.history_available}|{frame.crc_valid}"
    )


@dataclass
class ScanStep:
    """One step of a frequency scan: where it asked and what came back."""

    time_s: float | None
    frequency_mhz: float
    answered: int
    rssi_dbm: int
    freqest: int


SCAN_CURVE_COLUMNS = "seq,time_s,frequency_mhz,answered,rssi_dbm,freqest"

# The capture sweep build (#230) logs the outcome of each read straight after
# its scan step, e.g.
#   Sweep down step 16/37 read 1/2 offset +4.761 kHz: CRC failed, LQI 127
SWEEP_OUTCOME_RE = re.compile(
    r"Sweep (?:down|up) step \d+/\d+ read \d+/\d+ offset [+-]?[\d.]+ kHz: "
    r"(decoded|no reply|CRC failed|rejected|not attempted),"
)
# answered values: no frame, a frame that decoded, a frame that arrived but
# failed the CRC or the parser. The last needs the sweep's outcome lines.
ANSWERED_SILENT = 0
ANSWERED_DECODED = 1
ANSWERED_LOST = 2


def collect_scan_steps(log_text: str) -> tuple[list[ScanStep], bool]:
    """Every scan step in the log, in the order the scan asked.

    `answered` is 1 when a frame decoded (the log shows the meter's read
    counter, which is 0 for no reply). A real reply whose counter has just
    wrapped to 0 shows as unanswered: 1 read in 256. Times are seconds from
    the first step, and only present when the line starts with a time of day
    (ESPHome always; MQTT once NTP has set the clock, to the second).

    Logs from the capture sweep build also say what each read got. Then
    `answered` is 2 for a frame that arrived but failed, and the second return
    value is True so the curve can say its outcomes were recorded.
    """
    steps: list[ScanStep] = []
    first_time: float | None = None
    outcome_pending = False
    outcomes_recorded = False
    for line in log_text.splitlines():
        o = SWEEP_OUTCOME_RE.search(line)
        if o and outcome_pending:
            outcome = o.group(1)
            if outcome == "decoded":
                steps[-1].answered = ANSWERED_DECODED
            elif outcome in ("CRC failed", "rejected"):
                steps[-1].answered = ANSWERED_LOST
            else:
                steps[-1].answered = ANSWERED_SILENT
            outcome_pending = False
            outcomes_recorded = True
            continue
        m = SCAN_STEP_RE.search(line)
        if not m:
            continue
        time_s: float | None = None
        t = _TIME_OF_DAY_RE.match(line.strip())
        if t:
            ms = int((t.group(4) or "0").ljust(3, "0"))
            seconds = (
                int(t.group(1)) * 3600 + int(t.group(2)) * 60 + int(t.group(3))
            ) + ms / 1000.0
            if first_time is None:
                first_time = seconds
            elapsed = seconds - first_time
            if elapsed < 0:  # the log crossed midnight
                elapsed += 24 * 3600
            time_s = round(elapsed, 3)
        steps.append(
            ScanStep(
                time_s=time_s,
                frequency_mhz=float(m.group(1)),
                answered=ANSWERED_DECODED if int(m.group(2)) != 0 else ANSWERED_SILENT,
                rssi_dbm=int(m.group(3)),
                freqest=int(m.group(4)),
            )
        )
        outcome_pending = True
    return steps, outcomes_recorded


def to_scan_curve_csv(steps: list[ScanStep], outcomes_recorded: bool = False) -> str:
    lines = [
        "# source: who the meter belongs to (GitHub handle), where the log was posted",
        "# firmware: version or commit",
        "# Note anything unusual, then see test/fixtures/scan_curves/README.md for",
        "# the optional silent_below_last_khz / silent_above_last_khz keys.",
    ]
    if outcomes_recorded:
        lines.append("# outcomes: recorded")
    lines.append(SCAN_CURVE_COLUMNS)
    for i, s in enumerate(steps, start=1):
        time_s = "" if s.time_s is None else f"{s.time_s:.3f}"
        lines.append(
            f"{i},{time_s},{s.frequency_mhz:.6f},{s.answered},{s.rssi_dbm},{s.freqest}"
        )
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Extract meter fixtures from firmware logs"
    )
    parser.add_argument(
        "--input",
        required=True,
        help="Path to firmware log file (.log or .txt)",
    )
    parser.add_argument(
        "--output",
        default="test/fixtures/meter_frames/fixtures.lst",
        help="Fixture list output path",
    )
    parser.add_argument(
        "--raw-output",
        default="test/fixtures/meter_frames/raw_frames.lst",
        help="Raw (pre-decode) fixture list output path",
    )
    parser.add_argument(
        "--name-prefix",
        default="capture",
        help="Prefix used for generated fixture names",
    )
    parser.add_argument(
        "--append",
        action="store_true",
        help="Append to existing fixture list instead of overwriting",
    )
    parser.add_argument(
        "--scan-output",
        default=None,
        help="Directory for a scan-curve CSV (<name-prefix>.csv) built from the "
        "frequency-scan steps in the log, e.g. test/fixtures/scan_curves. Frame "
        "dumps in the same log are only added to the fixture lists with --append",
    )
    args = parser.parse_args()

    input_path = pathlib.Path(args.input)
    if not input_path.exists():
        raise SystemExit(f"Input log file not found: {input_path}")

    # Accept both serial capture files and ESPHome web-exported text logs.
    allowed_suffixes = {".log", ".txt"}
    suffix = input_path.suffix.lower()
    if suffix and suffix not in allowed_suffixes:
        raise SystemExit(
            f"Unsupported input extension '{suffix}'. Use a .log or .txt file."
        )

    log_text = input_path.read_text(encoding="utf-8", errors="ignore")
    frames = collect_frames(log_text, args.name_prefix)
    scan_steps, outcomes_recorded = (
        collect_scan_steps(log_text) if args.scan_output else ([], False)
    )
    if not frames and not scan_steps:
        raise SystemExit(
            "No decoded frame dumps found in input log"
            + (" and no frequency-scan steps" if args.scan_output else "")
        )

    if scan_steps:
        scan_path = pathlib.Path(args.scan_output) / f"{args.name_prefix}.csv"
        if scan_path.exists():
            raise SystemExit(
                f"{scan_path} already exists; choose another --name-prefix"
            )
        scan_path.parent.mkdir(parents=True, exist_ok=True)
        scan_path.write_text(
            to_scan_curve_csv(scan_steps, outcomes_recorded), encoding="utf-8"
        )
        decoded = sum(s.answered == ANSWERED_DECODED for s in scan_steps)
        lost = sum(s.answered == ANSWERED_LOST for s in scan_steps)
        print(
            f"Extracted {len(scan_steps)} scan step(s), {decoded} decoded"
            + (f", {lost} lost after arriving" if outcomes_recorded else "")
            + f", into {scan_path}"
        )
    elif args.scan_output:
        print(
            "WARNING: no frequency-scan steps ('Scan ... MHz: reads=...') in the log; "
            "no scan curve written",
            file=sys.stderr,
        )

    if not frames:
        return 0

    # A scan log taken with debug_cc1101 also holds the frames of ordinary
    # reads. Writing those over the committed fixture lists would quietly
    # replace them, so with --scan-output they are only ever appended.
    if args.scan_output and not args.append:
        print(
            f"Found {len(frames)} decoded frame(s) as well; not written. "
            "Run again with --append to add them to the fixture lists."
        )
        return 0

    out_path = pathlib.Path(args.output)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    mode = "a" if args.append and out_path.exists() else "w"
    with out_path.open(mode, encoding="utf-8") as f:
        if mode == "w":
            f.write(
                "# fixture_name|decoded_hex|volume|battery|counter|time_start|time_end|history_available|crc_valid\n"
            )
        for frame in frames:
            f.write(to_fixture_line(frame) + "\n")

    print(f"Extracted {len(frames)} frame(s) into {out_path}")

    # Raw pre-decode captures are optional: only emitted when the log contains
    # the "Raw pre-decode RX buffer" dump (debug_cc1101 builds). These replay
    # the decoder itself against real RF, not just the parser.
    raw_frames = collect_raw_frames(log_text, args.name_prefix)
    if raw_frames:
        raw_out_path = pathlib.Path(args.raw_output)
        raw_out_path.parent.mkdir(parents=True, exist_ok=True)
        raw_mode = "a" if args.append and raw_out_path.exists() else "w"
        with raw_out_path.open(raw_mode, encoding="utf-8") as f:
            if raw_mode == "w":
                f.write(
                    "# fixture_name|raw_oversampled_hex|volume|battery|counter|time_start|time_end|history_available|crc_valid\n"
                )
            for raw_frame in raw_frames:
                f.write(to_raw_fixture_line(raw_frame) + "\n")
        print(f"Extracted {len(raw_frames)} raw capture(s) into {raw_out_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
