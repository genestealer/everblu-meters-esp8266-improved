"""Write the ESPHome configs that CI checks with `esphome config` into .ci/esphome/examples/.

- example-*.yaml: copies of ESPHOME/example-*.yaml.
- packages/*.yaml: copies of ESPHOME/packages/*.yaml.
- example-get-started-*.yaml: what a beginner ends up with by following
  docs/getting-started/esphome.md, for every board and meter type: the YAML that
  ESPHome's Device Builder writes for a new device, the one-word change the page
  asks for and the lines the page says to paste.

The examples and packages are written for users and fetch the component from GitHub,
so every copy is pointed at the checked-out ESPHOME-release/ bundle instead. A
secrets.yaml with dummy values is written for the !secret lookups.
"""

import base64
from pathlib import Path
import re
import sys

REPO_ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = REPO_ROOT / ".ci" / "esphome" / "examples"
PACKAGES_DIR = REPO_ROOT / "ESPHOME" / "packages"
GET_STARTED = REPO_ROOT / "docs" / "getting-started" / "esphome.md"
REPO_URL = "https://github.com/genestealer/everblu-meters-esp8266-improved"

# Bytes 0x01..0x20: the 32-byte shape ESPHome requires for api.encryption.key
# (it rejects the all-zeros key). Built at runtime so secret scanners stay quiet.
DUMMY_API_KEY = base64.b64encode(bytes(range(1, 33))).decode()

GIT_SOURCE = re.compile(
    r"type: git\n(?P<indent>[ \t]+)url: \S+\n[ \t]+ref: \S+\n[ \t]+path: ESPHOME-release[^\n]*"
)
LOCAL_SOURCE = r"type: local\n\g<indent>path: ../../../ESPHOME-release"
REFRESH = re.compile(r"^[ \t]+refresh: .*\n", re.MULTILINE)
# Some examples ship a deliberately invalid placeholder so users must fill it in.
METER_CODE_PLACEHOLDER = '"XX-XXXXXXX-XXX"'
DUMMY_METER_CODE = '"21-1234567-180"'

SECRETS = (
    "wifi_ssid: CI-WIFI\n"
    "wifi_password: CI-PASSWORD\n"
    f"api_encryption_key: {DUMMY_API_KEY}\n"
    "ap_password: CI-AP-PASSWORD\n"
)

# Board file: (chip family, Device Builder's default board, the line Device Builder
# writes, the line the Get Started page asks the reader to change it to, the heading
# of the page's wiring diagram for the board).
BOARDS = {
    "esp32-devkit": (
        "ESP32",
        "esp32dev",
        "    type: esp-idf\n",
        "    type: arduino\n",
        "ESP32 DevKit",
    ),
    "d1-mini": (
        "ESP8266",
        "esp01_1m",
        "  board: esp01_1m\n",
        "  board: d1_mini\n",
        "Wemos D1 Mini",
    ),
}
METERS = ("water-meter", "gas-meter")

# A YAML block on the Get Started page, marked for CI with an HTML comment.
SNIPPET = re.compile(
    r"<!-- ci: (?P<name>[a-z-]+) -->\n+```yaml\n(?P<yaml>.*?)```", re.DOTALL
)
REMOTE_PACKAGE = re.compile(
    r"^packages:\n  everblu:\n    url: (?P<url>\S+)\n    files:\n"
    r"(?P<files>(?:      - [^\n]*\n)+)",
    re.MULTILINE,
)
PACKAGE_FILE = re.compile(r"- ESPHOME/packages/(?P<name>[a-z0-9-]+)\.yaml")
# A row of a wiring diagram, such as "| CSN           |------| GPIO 25        |".
DIAGRAM_ROW = re.compile(
    r"^ *\| (?P<pin>SCK|MISO|MOSI|CSN|GDO0|GDO2) +\|-+\|[^|\n]*?GPIO (?P<gpio>\d+)",
    re.MULTILINE,
)
# The same pins in a board file, keyed by the CC1101 pin name.
PACKAGE_PINS = {
    "SCK": "clk_pin",
    "MISO": "miso_pin",
    "MOSI": "mosi_pin",
    "CSN": "everblu_cs_pin",
    "GDO0": "everblu_gdo0_pin",
    "GDO2": "everblu_gdo2_pin",
}


def to_local_source(text: str, name: str, expected: int) -> str:
    text, count = GIT_SOURCE.subn(LOCAL_SOURCE, text)
    if count != expected:
        raise SystemExit(
            f"{name}: expected {expected} git external_components source, found {count}"
        )
    return REFRESH.sub("", text)


def rewrite_example(text: str, name: str) -> str:
    text = to_local_source(text, name, 1)
    return text.replace(METER_CODE_PLACEHOLDER, DUMMY_METER_CODE)


def get_started_snippets() -> dict[str, str]:
    page = GET_STARTED.read_text(encoding="utf-8")
    check_page_matches_boards(page)
    snippets = {m["name"]: m["yaml"] for m in SNIPPET.finditer(page)}
    for name in ("packages", "extend"):
        if name not in snippets:
            raise SystemExit(
                f"{GET_STARTED.name}: no YAML block marked <!-- ci: {name} -->"
            )
    return snippets


def check_page_matches_boards(page: str) -> None:
    """The page must ask for the edit BOARDS applies and wire the pins the board files use."""
    for board_file, (_, _, written, changed, heading) in BOARDS.items():
        edit = f"find `{written.strip()}` and change it to `{changed.strip()}`"
        if edit not in page:
            raise SystemExit(f"{GET_STARTED.name}: no step that says to {edit}")
        section = re.search(
            rf"^### {re.escape(heading)}\n.*?```text\n(?P<diagram>.*?)```",
            page,
            re.DOTALL | re.MULTILINE,
        )
        if not section:
            raise SystemExit(
                f"{GET_STARTED.name}: no wiring diagram under '### {heading}'"
            )
        drawn = {m["pin"]: m["gpio"] for m in DIAGRAM_ROW.finditer(section["diagram"])}
        package = (PACKAGES_DIR / f"{board_file}.yaml").read_text(encoding="utf-8")
        configured = {}
        for pin, key in PACKAGE_PINS.items():
            match = re.search(rf"^ *{key}: GPIO(\d+)", package, re.MULTILINE)
            configured[pin] = match[1] if match else None
        if drawn != configured:
            raise SystemExit(
                f"{GET_STARTED.name}: the {heading} diagram ({drawn}) does not match"
                f" ESPHOME/packages/{board_file}.yaml ({configured})"
            )


def with_local_packages(snippet: str, board: str, meter: str) -> str:
    """Swap the page's remote `packages:` block for local copies of the chosen files."""
    match = REMOTE_PACKAGE.search(snippet)
    if not match or match["url"] != REPO_URL:
        raise SystemExit(
            f"{GET_STARTED.name}: the packages block does not load {REPO_URL}"
        )
    listed = PACKAGE_FILE.findall(match["files"])
    if listed != ["esp32-devkit", "water-meter"]:
        raise SystemExit(
            f"{GET_STARTED.name}: expected the packages block to list esp32-devkit.yaml"
            f" then water-meter.yaml, found {listed}"
        )
    local = f"packages:\n  board: !include packages/{board}.yaml\n  meter: !include packages/{meter}.yaml\n"
    return snippet[: match.start()] + local + snippet[match.end() :]


def device_builder_yaml(name: str, board_file: str) -> str:
    """The YAML Device Builder writes for a new device, after the page's one-word change."""
    from esphome.wizard import wizard_file

    platform, board, written, changed, _ = BOARDS[board_file]
    text = wizard_file(
        name=name,
        friendly_name=name.replace("-", " ").title(),
        platform=platform,
        board=board,
        ssid="!secret wifi_ssid",
        psk="!secret wifi_password",
        api_encryption_key=DUMMY_API_KEY,
    )
    if text.count(written) != 1:
        raise SystemExit(
            f"Device Builder no longer writes {written.strip()!r} for {platform}:"
            f" update the Get Started page and BOARDS in {Path(__file__).name}"
        )
    return text.replace(written, changed)


def main() -> int:
    examples = sorted((REPO_ROOT / "ESPHOME").glob("example-*.yaml"))
    if not examples:
        raise SystemExit("no ESPHOME/example-*.yaml files found")
    packages = sorted(PACKAGES_DIR.glob("*.yaml"))
    untested = {p.stem for p in packages} ^ {*BOARDS, *METERS}
    if untested:
        raise SystemExit(
            f"ESPHOME/packages/ and BOARDS/METERS differ: {sorted(untested)}"
        )

    (OUT_DIR / "packages").mkdir(parents=True, exist_ok=True)
    (OUT_DIR / "secrets.yaml").write_text(SECRETS, encoding="utf-8")
    written = []

    for example in examples:
        out = OUT_DIR / example.name
        out.write_text(
            rewrite_example(example.read_text(encoding="utf-8"), example.name),
            encoding="utf-8",
        )
        written.append(out)

    for package in packages:
        text = package.read_text(encoding="utf-8")
        out = OUT_DIR / "packages" / package.name
        out.write_text(
            to_local_source(text, package.name, 1 if package.stem in METERS else 0),
            encoding="utf-8",
        )
        written.append(out)

    snippets = get_started_snippets()
    for board in BOARDS:
        for meter in METERS:
            name = f"gs-{board}-{meter.removesuffix('-meter')}"
            text = (
                device_builder_yaml(name, board)
                + "\n"
                + with_local_packages(snippets["packages"], board, meter)
            )
            out = OUT_DIR / f"example-get-started-{board}-{meter}.yaml"
            out.write_text(text, encoding="utf-8")
            written.append(out)

    # The page's "change a setting" block, on top of the ESP32 water meter.
    text = device_builder_yaml("gs-extend", "esp32-devkit")
    text += "\n" + with_local_packages(
        snippets["packages"], "esp32-devkit", "water-meter"
    )
    text += "\n" + snippets["extend"]
    out = OUT_DIR / "example-get-started-extend.yaml"
    out.write_text(text, encoding="utf-8")
    written.append(out)

    for out in written:
        print(out.relative_to(REPO_ROOT).as_posix())
    return 0


if __name__ == "__main__":
    sys.exit(main())
