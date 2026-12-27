# Copilot instructions

Follow [AGENTS.md](../AGENTS.md) for the project overview, layout, commands and conventions.

The review guidance below stays here because Copilot code review in VS Code and Copilot Chat on GitHub.com read only this file.

## Review guidance

- `ESPHOME-release/` is generated: never suggest changes there. Raise them against the source in `ESPHOME/components/everblu_meter/` instead.
- `include/private.h` is git-ignored and holds real credentials. Do not flag its absence as an error.
- The project targets both ESP8266 (Arduino framework, no `std::` threading) and ESP32 with ESPHome. Avoid suggestions that break ESP8266 compatibility unless the change is explicitly scoped to ESP32.
- PlatformIO environments are defined in `platformio.ini`. The default build target is `huzzah` (Adafruit HUZZAH ESP8266).
- Docs and comments use UK English and no em dashes.
- `docs/archive/` is a record of past work: do not raise findings against it. The generated Markdown in `docs/datasheets/` comes from `scripts/convert_references.py`; raise problems against the script, not the output, and never against the originals in `source/` or `docs/datasheets/maison-simon/radian_trx/`.
