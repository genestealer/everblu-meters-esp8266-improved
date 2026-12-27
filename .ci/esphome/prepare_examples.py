"""Copy ESPHOME/example-*.yaml into .ci/esphome/examples/ so CI can run `esphome config` on them.

The examples are written for users: they fetch the component from GitHub and carry
placeholder secrets. This rewrites each copy to use the checked-out ESPHOME-release/
bundle and a valid dummy API key, and writes a secrets.yaml for any !secret lookups.
"""

import base64
from pathlib import Path
import re
import sys

REPO_ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = REPO_ROOT / ".ci" / "esphome" / "examples"

# Bytes 0x01..0x20: the 32-byte shape ESPHome requires for api.encryption.key
# (it rejects the all-zeros key). Built at runtime so secret scanners stay quiet.
DUMMY_API_KEY = base64.b64encode(bytes(range(1, 33))).decode()

GIT_SOURCE = re.compile(
    r"type: git\n(?P<indent>[ \t]+)url: \S+\n[ \t]+ref: \S+\n[ \t]+path: ESPHOME-release[^\n]*"
)
REFRESH = re.compile(r"^[ \t]+refresh: .*\n", re.MULTILINE)
API_KEY = re.compile(r'^(?P<prefix>[ \t]+key: )"[^"\n]*"', re.MULTILINE)
# Some examples ship a deliberately invalid placeholder so users must fill it in.
METER_CODE_PLACEHOLDER = '"XX-XXXXXXX-XXX"'
DUMMY_METER_CODE = '"21-1234567-800"'

SECRETS = "wifi_ssid: CI-WIFI\nwifi_password: CI-PASSWORD\n"


def rewrite(text: str, name: str) -> str:
    text, count = GIT_SOURCE.subn(
        r"type: local\n\g<indent>path: ../../../ESPHOME-release", text
    )
    if count != 1:
        raise SystemExit(
            f"{name}: expected one git external_components source, found {count}"
        )
    text = REFRESH.sub("", text)
    text = text.replace(METER_CODE_PLACEHOLDER, DUMMY_METER_CODE)
    return API_KEY.sub(rf'\g<prefix>"{DUMMY_API_KEY}"', text)


def main() -> int:
    examples = sorted((REPO_ROOT / "ESPHOME").glob("example-*.yaml"))
    if not examples:
        raise SystemExit("no ESPHOME/example-*.yaml files found")
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    (OUT_DIR / "secrets.yaml").write_text(SECRETS, encoding="utf-8")
    for example in examples:
        out = OUT_DIR / example.name
        out.write_text(
            rewrite(example.read_text(encoding="utf-8"), example.name), encoding="utf-8"
        )
        print(out.relative_to(REPO_ROOT).as_posix())
    return 0


if __name__ == "__main__":
    sys.exit(main())
