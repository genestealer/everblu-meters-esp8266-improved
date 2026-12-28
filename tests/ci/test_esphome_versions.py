"""Tests for .github/scripts/esphome_versions.py, the ESPHome release watch matrix."""

from __future__ import annotations

import importlib.util
from pathlib import Path

from packaging.version import Version

SCRIPT = (
    Path(__file__).resolve().parents[2] / ".github" / "scripts" / "esphome_versions.py"
)


def _load():
    spec = importlib.util.spec_from_file_location("esphome_versions", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


esphome_versions = _load()

FILE = [{"yanked": False}]


def versions_of(releases):
    return sorted(str(v) for v in esphome_versions.released_versions(releases))


def test_skips_yanked_empty_dev_and_invalid_versions():
    releases = {
        "2026.12.2": FILE,
        "2027.1.0b1": FILE,
        "2027.1.0b2": [{"yanked": True}],
        "2027.1.0b3": [],
        "2027.2.0.dev1": FILE,
        "not-a-version": FILE,
    }
    assert versions_of(releases) == ["2026.12.2", "2027.1.0b1"]


def test_a_version_with_one_unyanked_file_counts():
    assert versions_of({"2026.12.2": [{"yanked": True}, {"yanked": False}]}) == [
        "2026.12.2"
    ]


def test_beta_is_tested_only_when_newer_than_stable():
    channels = esphome_versions.choose_channels(
        [Version("2026.12.2"), Version("2026.12.0b3")]
    )
    assert channels == [("stable", Version("2026.12.2"))]


def test_newest_beta_is_tested_alongside_stable():
    channels = esphome_versions.choose_channels(
        [
            Version("2026.12.2"),
            Version("2027.1.0b1"),
            Version("2027.1.0b2"),
            Version("2026.11.0"),
        ]
    )
    assert channels == [
        ("stable", Version("2026.12.2")),
        ("beta", Version("2027.1.0b2")),
    ]


def test_matrix_has_one_entry_per_channel_and_branch():
    channels = [("stable", Version("2026.12.2")), ("beta", Version("2027.1.0b1"))]
    matrix = esphome_versions.build_matrix(channels, ["main", "develop"])
    assert matrix["include"] == [
        {"channel": "stable", "version": "2026.12.2", "branch": "main", "ref": "main"},
        {
            "channel": "stable",
            "version": "2026.12.2",
            "branch": "develop",
            "ref": "develop",
        },
        {"channel": "beta", "version": "2027.1.0b1", "branch": "main", "ref": "main"},
        {
            "channel": "beta",
            "version": "2027.1.0b1",
            "branch": "develop",
            "ref": "develop",
        },
    ]


def test_matrix_without_branches_tests_the_checked_out_commit():
    matrix = esphome_versions.build_matrix([("stable", Version("2026.12.2"))], [])
    assert matrix["include"] == [
        {
            "channel": "stable",
            "version": "2026.12.2",
            "branch": "this pull request",
            "ref": "",
        }
    ]
