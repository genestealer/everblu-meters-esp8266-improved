"""Print the job matrix for esphome-watch.yml.

Reads ESPHome's release list from PyPI and emits one entry per channel and
branch: the newest stable release, plus the newest beta when one is newer than
that stable release. BRANCHES is a space-separated list of branches to test;
when it is empty the job tests the commit it checked out (a pull request).
"""

import json
import os
import sys
import urllib.request

from packaging.version import InvalidVersion, Version

PYPI_URL = "https://pypi.org/pypi/esphome/json"


def released_versions(releases: dict) -> list[Version]:
    versions = []
    for text, files in releases.items():
        # A version with no files, or only yanked files, cannot be installed.
        if not files or all(f.get("yanked") for f in files):
            continue
        try:
            version = Version(text)
        except InvalidVersion:
            continue
        if not version.is_devrelease:
            versions.append(version)
    return versions


def choose_channels(versions: list[Version]) -> list[tuple[str, Version]]:
    """The newest stable release, plus the newest beta if it is newer."""
    stable = max(v for v in versions if not v.is_prerelease)
    channels = [("stable", stable)]
    betas = [v for v in versions if v.is_prerelease and v > stable]
    if betas:
        channels.append(("beta", max(betas)))
    return channels


def build_matrix(channels: list[tuple[str, Version]], branches: list[str]) -> dict:
    """One entry per channel and branch; no branches means the checked-out commit."""
    targets = [(b, b) for b in branches] or [("this pull request", "")]
    return {
        "include": [
            {"channel": channel, "version": str(version), "branch": name, "ref": ref}
            for channel, version in channels
            for name, ref in targets
        ]
    }


def main() -> None:
    with urllib.request.urlopen(PYPI_URL, timeout=30) as response:
        releases = json.load(response)["releases"]

    channels = choose_channels(released_versions(releases))
    matrix = build_matrix(channels, os.environ.get("BRANCHES", "").split())
    for channel, version in channels:
        print(f"ESPHome {channel}: {version}", file=sys.stderr)
    print("matrix=" + json.dumps(matrix))


if __name__ == "__main__":
    main()
