"""Tests for scripts/extract-meter-fixture.py: scan curves and the CRC check."""

from __future__ import annotations

import importlib.util
from pathlib import Path
import subprocess
import sys

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "extract-meter-fixture.py"


def _load():
    spec = importlib.util.spec_from_file_location("extract_meter_fixture", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    # dataclasses look the module up by name while the file executes
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


emf = _load()

ESPHOME_LOG = """\
[23:59:58.500][I][everblu_meter:159]: Acquisition 433.800018 - 433.839691 MHz, 1.190 kHz steps
[23:59:59.000][I][everblu_meter:243]: Scan 433.888489 MHz: reads=0 RSSI=-90 FREQEST=0
[00:00:02.250][I][everblu_meter:243]: Scan 433.898407 MHz: reads=158 RSSI=-59 FREQEST=-1
"""

MQTT_LOG = (
    "[02:55:07]\x1b[32m[I]\x1b[0m[everblu_meter] Scan 433.941650 MHz: reads=0 RSSI=-87 FREQEST=0\n"
    "[02:55:10]\x1b[32m[I]\x1b[0m[everblu_meter] Scan 433.951172 MHz: reads=3 RSSI=-61 FREQEST=4\n"
)

# Before NTP sync the MQTT build stamps lines with uptime instead.
MQTT_BOOT_LOG = "[boot+42s]\x1b[32m[I]\x1b[0m[everblu_meter] Scan 433.941650 MHz: reads=0 RSSI=-87 FREQEST=0\n"


def test_scan_steps_from_an_esphome_log_keep_order_and_time_across_midnight():
    steps = emf.collect_scan_steps(ESPHOME_LOG)[0]

    assert [(s.frequency_mhz, s.answered, s.rssi_dbm, s.freqest) for s in steps] == [
        (433.888489, 0, -90, 0),
        (433.898407, 1, -59, -1),
    ]
    assert [s.time_s for s in steps] == [0.0, 3.25]


def test_scan_steps_from_an_mqtt_log_read_through_the_colour_codes():
    steps = emf.collect_scan_steps(MQTT_LOG)[0]

    assert [(s.answered, s.time_s) for s in steps] == [(0, 0.0), (1, 3.0)]


def test_scan_steps_logged_before_the_clock_is_set_have_no_time():
    steps = emf.collect_scan_steps(MQTT_BOOT_LOG)[0]

    assert len(steps) == 1
    assert steps[0].time_s is None


def test_scan_curve_csv_has_the_columns_the_host_tests_read():
    csv = emf.to_scan_curve_csv(emf.collect_scan_steps(MQTT_LOG)[0])
    rows = [line for line in csv.splitlines() if not line.startswith("#")]

    assert rows[0] == "seq,time_s,frequency_mhz,answered,rssi_dbm,freqest"
    assert rows[1:] == ["1,0.000,433.941650,0,-87,0", "2,3.000,433.951172,1,-61,4"]


def test_a_truncated_frame_is_not_marked_crc_valid():
    # The length byte claims 124 bytes but only 120 arrived, so the CRC trailer
    # is missing. The firmware rejects this; the fixture must say so too.
    truncated = bytes([0x7C]) + bytes(119)
    assert emf.validate_crc(truncated) == 0


def test_a_complete_frame_passes_and_a_corrupted_one_fails():
    body = bytes([0x10]) + bytes(range(1, 14))
    crc = emf.crc_kermit(body)
    frame = body + bytes([crc >> 8, crc & 0xFF])

    assert emf.validate_crc(frame) == 1
    assert emf.validate_crc(frame[:5] + bytes([frame[5] ^ 1]) + frame[6:]) == 0


def test_a_log_with_only_scan_steps_writes_a_curve_and_will_not_overwrite_it(
    tmp_path,
):
    log = tmp_path / "scan.log"
    log.write_text(ESPHOME_LOG, encoding="utf-8")
    args = [
        sys.executable,
        str(SCRIPT),
        "--input",
        str(log),
        "--scan-output",
        str(tmp_path / "curves"),
        "--name-prefix",
        "meter_a",
        "--output",
        str(tmp_path / "fixtures.lst"),
    ]

    first = subprocess.run(args, check=False, capture_output=True, text=True)
    assert first.returncode == 0, first.stderr
    curve = (tmp_path / "curves" / "meter_a.csv").read_text(encoding="utf-8")
    assert "433.898407,1,-59,-1" in curve
    assert not (tmp_path / "fixtures.lst").exists()

    second = subprocess.run(args, check=False, capture_output=True, text=True)
    assert second.returncode != 0
    assert "already exists" in second.stderr


def test_frames_in_a_scan_log_never_overwrite_the_fixture_lists(tmp_path):
    # With debug_cc1101 on, a scan log also holds the frames of ordinary reads.
    # Without --append they must be left out, not written over the lists.
    frame = (
        "[I][everblu_meter:1]: [CC1101] Full hex dump of decoded frame (16 bytes):\n"
        "[I][everblu_meter:2]: [000-015]: 10 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\n"
    )
    log = tmp_path / "scan.log"
    log.write_text(ESPHOME_LOG + frame, encoding="utf-8")
    fixtures = tmp_path / "fixtures.lst"
    fixtures.write_text("# header\nexisting|00|1|2|3|4|5|0|1\n", encoding="utf-8")
    args = [
        sys.executable,
        str(SCRIPT),
        "--input",
        str(log),
        "--scan-output",
        str(tmp_path / "curves"),
        "--name-prefix",
        "meter_b",
        "--output",
        str(fixtures),
        "--raw-output",
        str(tmp_path / "raw.lst"),
    ]

    run = subprocess.run(args, check=False, capture_output=True, text=True)
    assert run.returncode == 0, run.stderr
    assert "--append" in run.stdout
    assert "existing|" in fixtures.read_text(encoding="utf-8")
    assert (tmp_path / "curves" / "meter_b.csv").exists()

    # With --append the frames are added after the existing ones.
    args[args.index("meter_b")] = "meter_c"
    run = subprocess.run(
        [*args, "--append"], check=False, capture_output=True, text=True
    )
    assert run.returncode == 0, run.stderr
    lines = fixtures.read_text(encoding="utf-8").splitlines()
    assert lines[1].startswith("existing|")
    assert lines[2].startswith("meter_c_001|10 01 02")


def test_a_scan_curve_does_not_record_the_log_file_name():
    csv = emf.to_scan_curve_csv(emf.collect_scan_steps(MQTT_LOG)[0])
    assert "scan.log" not in csv and "capture" not in csv


SWEEP_LOG = (
    "[13:44:01.100][I][everblu_meter:1084]: Scan 433.887695 MHz: reads=0 RSSI=-87 FREQEST=0\n"
    "[13:44:01.101][I][everblu_meter:1085]: Sweep down step 16/37 read 1/2 offset +4.761 kHz: CRC failed, LQI 127\n"
    "[13:44:05.000][I][everblu_meter:1084]: Scan 433.887695 MHz: reads=0 RSSI=-87 FREQEST=0\n"
    "[13:44:05.001][I][everblu_meter:1085]: Sweep down step 16/37 read 2/2 offset +4.761 kHz: no reply, LQI 0\n"
    "[13:44:09.000][I][everblu_meter:1084]: Scan 433.886108 MHz: reads=53 RSSI=-86 FREQEST=0\n"
    "[13:44:09.001][I][everblu_meter:1085]: Sweep down step 17/37 read 1/2 offset +3.174 kHz: decoded, LQI 127\n"
    "[13:44:13.000][I][everblu_meter:1084]: Scan 433.886108 MHz: reads=0 RSSI=-86 FREQEST=0\n"
    "[13:44:13.001][I][everblu_meter:1085]: Sweep down step 17/37 read 2/2 offset +3.174 kHz: rejected, LQI 127\n"
)


def test_sweep_outcomes_tell_a_lost_frame_from_silence():
    steps, recorded = emf.collect_scan_steps(SWEEP_LOG)

    assert recorded
    assert [s.answered for s in steps] == [2, 0, 1, 2]
    csv = emf.to_scan_curve_csv(steps, recorded)
    assert "# outcomes: recorded" in csv


def test_a_plain_scan_log_does_not_claim_recorded_outcomes():
    steps, recorded = emf.collect_scan_steps(ESPHOME_LOG)

    assert not recorded
    assert "# outcomes" not in emf.to_scan_curve_csv(steps, recorded)


def test_a_frame_that_decodes_to_nothing_is_not_paired_with_the_next_read():
    # A data frame can arrive and decode to 0 bytes. Its dump has no rows, so
    # the extractor must stop there, not run on and give this read's raw
    # buffer the next read's decoded bytes.
    log = (
        "[CC1101] Raw pre-decode RX buffer (2 oversampled bytes):\n"
        "0xAA, 0xAA,\n"
        "[CC1101] Full hex dump of decoded frame (0 bytes):\n"
        "Scan 433.897217 MHz: reads=0 RSSI=-87 FREQEST=0\n"
        "[CC1101] Raw pre-decode RX buffer (2 oversampled bytes):\n"
        "0xBB, 0xBB,\n"
        "[CC1101] Full hex dump of decoded frame (16 bytes):\n"
        "[000-015]: 10 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\n"
    )

    raw = emf.collect_raw_frames(log, "x")
    decoded = emf.collect_frames(log, "x")

    assert [f.raw for f in raw] == [bytes([0xBB, 0xBB])]
    assert len(decoded) == 1 and decoded[0].decoded[0] == 0x10
