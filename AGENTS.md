# AGENTS.md

Instructions for AI coding agents working in this repository. This file describes the current state only.

## Read first

The maintainer's machines have a private, git-ignored notes log at `private-notes/project-notes.md`. If it exists, read it before starting work. Record new lasting facts, decisions and changes there, following the rules at the top of that file, rather than in per-machine agent memory. Never copy secrets into it. If the file is not there (for example on a fork or a fresh clone), skip this section.

## Project overview

Reads Itron/Actaris EverBlu Cyble water and gas meters through a CC1101 433 MHz radio transceiver on an ESP8266 or ESP32. The readings go to Home Assistant. There are two deployment targets that share the same radio and protocol code:

- standalone PlatformIO/Arduino firmware that publishes over MQTT (`src/`)
- an ESPHome external component (`ESPHOME/components/everblu_meter/`)

## Repository layout

| Path | Purpose |
| --- | --- |
| `src/core/` | CC1101 driver, utils, logging, version (`version.h`) |
| `src/services/` | Meter reading, scheduling, history, frequency calibration |
| `src/adapters/` | Interfaces (`config_provider.h`, `data_publisher.h`, `time_provider.h`) and their MQTT, ESPHome and NTP implementations |
| `ESPHOME/components/everblu_meter/` | Source for the ESPHome external component (C++ and Python) |
| `ESPHOME/` | ESPHome YAML examples and the release-preparation scripts |
| `ESPHOME-release/` | Generated output. Never edit by hand |
| `.ci/esphome/` | ESPHome CI test configs and `prepare_examples.py` |
| `include/private.h` | Device credentials (Wi-Fi, MQTT, meter serial). Git-ignored; `private.example.h` is the template |
| `test/` | PlatformIO host (native) unit tests. See `test/README.md` |
| `tests/esphome/` | pytest tests for the ESPHome component |
| `.github/scripts/` | Python scripts the workflows run (CI gate, ESPHome release watch); tested by `tests/ci/` |
| `docs/` | Design notes, datasheets and analysis. Not shipped |

## Architecture

- Adapter pattern: `src/adapters/` hides platform differences so the same service layer builds for MQTT and ESPHome.
- The ESPHome component wraps the shared CC1101 and protocol code in an ESPHome `Component`/`Sensor` hierarchy. It does not duplicate `src/`.
- `FrequencyManager` tunes the CC1101 carrier frequency at runtime to compensate for crystal drift.
- Meters only answer during a daily time window; `ScheduleManager` aligns wake-ups to it.

## Commands

| Task | Command |
| --- | --- |
| Run the host tests, ESPHome config tests and firmware builds (no hardware needed) | `pip install -r scripts/requirements-dev.txt` once, then `./scripts/run-tests.ps1 -Build`. Add `-Esphome` for `esphome compile` and `-Lint` for ruff, or use `-All` |
| Build firmware | `pio run -e huzzah` (default, ESP8266) and `pio run -e esp32dev` |
| Host unit tests (need a host GCC) | `pio test -e native`, `pio test -e native_esphome`, `pio test -e native_cc1101` |
| ESPHome component tests | `pytest tests/esphome` |
| Validate or build an ESPHome config | `esphome config <file>.yaml`, `esphome compile <file>.yaml` |
| Lint and format | `pre-commit run --all-files` (ruff, yamllint, clang-format) |
| Regenerate `ESPHOME-release/` | `./ESPHOME/prepare-component-release.ps1` (Windows) or `bash ./ESPHOME/prepare-component-release.sh` |

## Branches and releases

- `main` is the default branch and holds released code. `develop` is the working branch for the next minor version. Patch releases can be cut from `main`.
- Tags are `vMAJOR.MINOR.PATCH`. Pushing a tag runs `.github/workflows/release.yml`, which waits for CI on the tagged commit and uses `release_notes/RELEASE_NOTES_vX.Y.Z.md` as the release body. Never tag, push a tag or publish a release without the maintainer's approval.
- `Closes #N` in a PR into `develop` does not close the issue, because the default branch is `main`. Close issues by hand or from the release PR into `main`.
- Push only to `origin`. Never push to the `b4dpxl` or `upstream` remotes.
- Before merging any PR, even one the maintainer has asked you to merge:
  1. Run the `review-pr` skill on its head commit and confirm each finding against the code. Commits pushed after the review need reviewing too.
  2. Run the tests for the areas it changes. `./scripts/run-tests.ps1 -Build` runs the host suites, the ESPHome config tests and both firmware builds. Add `-Esphome` when `src/` or the component changes and `-Lint` when Python changes. Check that no step shows SKIP or SKIPPED, in the output or the summary.
  3. Wait for every CI check to finish (`gh pr checks <N> --watch`, in a terminal of its own). Do not merge with a failing check. `CI passed` (`.github/workflows/ci-gate.yml`) is the required check: it waits for the other workflows and fails if any failed. After re-running a failed workflow, re-run the CI gate too. The maintainer can bypass it; never use `gh pr merge --admin` yourself. `codecov/patch` is the only exception, and only when every uncovered line is in test code.
  4. Tell the maintainer what the review found and what was fixed before merging.
- Use the GitHub CLI (`gh`) for issues, PRs, labels, milestones and releases.
- `.github/workflows/esphome-watch.yml` builds `main` and `develop` against each new ESPHome release and beta (and every Monday). A failure opens an issue labelled `esphome-compat`.
- `CHANGELOG.md` follows Keep a Changelog, with an `AI Metadata` YAML block per release. Curated notes go in `release_notes/RELEASE_NOTES_vX.Y.Z.md`. The full process is in `.github/skills/release/SKILL.md`.

## Rules and conventions

- Treat `ESPHOME-release/` as read-only. Change `src/` or `ESPHOME/components/everblu_meter/`, then regenerate it with the prepare script. CI fails if it is stale.
- Keep ESP8266 compatibility (Arduino framework, no `std::` threading) unless a change is explicitly ESP32-only.
- Do not treat a missing `include/private.h` as an error.
- In `ESPHOME/components/everblu_meter/`, follow the upstream [ESPHome AGENTS.md](https://github.com/esphome/esphome/blob/dev/AGENTS.md). Rename YAML keys with `cv.rename_key` (see `CONTRIBUTING.md`).
- General coding behaviour (surgical changes, simplicity first, verify before done): see [SKILL.md](SKILL.md).
- Writing style for docs, comments, commit messages and anything written for the maintainer:
  - UK English spelling (colour, behaviour, optimise, centre).
  - No em dashes. Use a colon, comma, parentheses or separate sentences.
  - Avoid the [signs of AI writing](https://en.wikipedia.org/wiki/Wikipedia:Signs_of_AI_writing): puffery, "not only... but also", "moreover", vague attributions, needless summaries.
  - Plain, direct language that matches the surrounding text.

## Working in a Google Drive checkout

The maintainer's main checkout is in Google Drive, which also syncs `.git`. Drive causes problems that look like git or build faults. Watch for these, and tell the maintainer when one recurs:

- Conflict copies named `<name> (1)`, in the working tree or in `.git/refs` (there they make `git fetch` fail with "bad object"). Compare each with the original and ask before deleting it.
- Files that still hold another branch's content after a checkout. Run `git status` after every branch switch.
- "Permission denied" on `.git/worktrees/<name>` folders: they are read-only, not locked. Clear the attribute, then remove them.
- File locks that make the prepare script or the pre-commit hook fail. Run it again.
- `esphome compile` failing with "Access is denied". Build outside Drive by setting `ESPHOME_BUILD_PATH` to a temp folder (`run-tests.ps1 -Esphome` does this).

Do parallel work in a worktree under `%TEMP%`, outside Drive.

## Tool-specific files

- `.github/copilot-instructions.md`: Copilot code review guidance (points back here).
- `.github/instructions/`: path-specific Copilot instructions.
- `.github/skills/`: the `release`, `apply-review` and `review-pr` agent skills, plus `code-review-and-quality` (copied from [addyosmani/agent-skills](https://github.com/addyosmani/agent-skills) at `702dac3` with only an origin note added, MIT licence in its folder). Use `review-pr` to review a PR locally: it runs `code-review-and-quality` in an independent review agent, adds this repo's checks and verifies the findings. Use it instead of requesting a Copilot review on GitHub.
- `.github/prompts/`: code review prompt files.
