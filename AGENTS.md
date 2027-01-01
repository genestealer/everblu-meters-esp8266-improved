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
| `scripts/agents/` | Claims, git-guard and worktree scripts for agents working in parallel (Node 22.18+). Settings in `parallel-agents.json` |
| `docs/` | User guides and technical reference. Not shipped. Index: `docs/README.md` |
| `docs/archive/` | Old reviews, reports and superseded guides, kept as a record. They do not describe the current code |
| `docs/datasheets/` | Reference material by source: originals in each `source/`, generated Markdown beside them (`scripts/convert_references.py`). Not covered by the MIT licence |
| `website/` | Docusaurus documentation website. Reads the pages listed in `website/site-pages.js` in place (no copies) and the blog from `release_notes/`. See `website/README.md` |
| `THIRD_PARTY_NOTICES.md` | Third-party material and the `radian_trx`-derived parts of `src/core/` |
| `research/` | Notes on the meters and the RADIAN protocol, with sources. Index: `research/README.md` |
| `research-data/` | Raw and private research (vendor apps, downloads, correspondence, working notes). Git-ignored; may not exist |

## Reading the documentation

- Start at `docs/README.md` and open only the pages the task needs.
- For CC1101 or meter details, search the Markdown in `docs/datasheets/` and check figures against the original in `source/`.
- Open `docs/archive/` only for history (why something was done). Do not treat it as describing the current code.
- For how the radio protocol works and why, search `research/`; each note names its sources and how well supported it is.
- Never copy anything from `research-data/` into a tracked file. Notes move to `research/` only after the maintainer has reviewed them for publication: no code or text from vendor software and no commands that write to a meter.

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
| Host unit tests (need a host GCC) | `pio test -e native`, `pio test -e native_esphome`, `pio test -e native_cc1101`; `pio test -e native_asan` runs the `native` suites under sanitisers (full ASan only on Linux) |
| Fixture extractor tests | `pytest tests/scripts` |
| ESPHome component tests | `pytest tests/esphome` |
| Validate or build an ESPHome config | `esphome config <file>.yaml`, `esphome compile <file>.yaml` |
| Lint and format | `pre-commit run --all-files` (ruff, yamllint, clang-format) |
| Regenerate `ESPHOME-release/` | `./ESPHOME/prepare-component-release.ps1` (Windows) or `bash ./ESPHOME/prepare-component-release.sh` |
| Regenerate the Markdown copies in `docs/datasheets/` | `pip install -r scripts/requirements-docs.txt` once (large: includes PyTorch), then `python scripts/convert_references.py`. `--check` fails if any copy is out of date |
| Git guard tests | `node --test scripts/agents/git-guard.test.ts` |
| Build the docs website (fails on broken links) | `cd website`, `npm ci`, `npm run build`. In Google Drive, build in a copy outside Drive |

## Branches and releases

- `main` is the default branch and holds released code. `develop` is the working branch for the next minor version. Patch releases can be cut from `main`.
- Tags are `vMAJOR.MINOR.PATCH`. Pushing a tag runs `.github/workflows/release.yml`, which waits for CI on the tagged commit and uses `release_notes/RELEASE_NOTES_vX.Y.Z.md` as the release body. Never tag, push a tag or publish a release without the maintainer's approval.
- `Closes #N` in a PR into `develop` does not close the issue, because the default branch is `main`. Close issues by hand or from the release PR into `main`.
- Push only to `origin`. Never push to the `b4dpxl` or `upstream` remotes.
- Before merging any PR, even one the maintainer has asked you to merge:
  1. Run the `review-pr` skill on its head commit and confirm each finding against the code. Commits pushed after the review need reviewing too. Also deal with every review and inline comment on the PR on GitHub (Copilot still reviews some PRs there); `review-pr` collects them.
  2. Run the tests for the areas it changes. `./scripts/run-tests.ps1 -Build` runs the host suites, the ESPHome config tests and both firmware builds. Add `-Esphome` when `src/` or the component changes and `-Lint` when Python changes. Check that no step shows SKIP or SKIPPED, in the output or the summary.
  3. Wait for every CI check to finish (`gh pr checks <N> --watch`, in a terminal of its own). Do not merge with a failing check. `CI passed` (`.github/workflows/ci-gate.yml`) is the required check: it waits for the other workflows and fails if any failed. After re-running a failed workflow, re-run the CI gate too. The maintainer can bypass it; never use `gh pr merge --admin` yourself. `codecov/patch` is the only exception, and only when every uncovered line is in test code.
  4. Tell the maintainer what the review found and what was fixed before merging.
- Use the GitHub CLI (`gh`) for issues, PRs, labels, milestones and releases.
- `.github/workflows/esphome-watch.yml` builds `main` and `develop` against each new ESPHome release and beta (and every Monday). A failure opens an issue labelled `esphome-compat`.
- `.github/workflows/docs-site.yml` publishes the website to GitHub Pages on every push to `main` and only builds it on pull requests. A release's notes become its blog post once `CHANGELOG.md` has the dated version heading.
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

## Parallel agents

Several agents may work in this repository at the same time. The scripts are in `scripts/agents/` and the settings in `parallel-agents.json`.

- Before editing, run `node scripts/agents/claim.ts` and keep off other agents' files. A hook also lists the claims when a chat starts. If you need one of their files, ask the maintainer.
- Claim your files before editing: `node scripts/agents/claim.ts add <name> "<task>" <files or folders>`. Claim specific files or narrow folders, not whole source trees. If it warns about an overlap, stop and ask the maintainer. Release the claim once your work is committed: `node scripts/agents/claim.ts release <name>`.
- Big or long tasks, or when another agent is busy in the main folder: `node scripts/agents/worktree.ts new <name> "<task>"` makes a separate folder on branch `agent/<name>`, started from local `develop`, with `include/private.h` copied in. Work and commit there. Then `git fetch origin`, `git rebase origin/develop`, push the branch and open a PR into `develop`; the merge checklist above applies. Do not use `worktree.ts finish`: it fast-forwards local `develop`, which then no longer matches the squash merge on GitHub. Once the PR is merged, `node scripts/agents/worktree.ts remove <name>` deletes the folder and releases the claim. It keeps the branch, because git does not count a squash merge as merged, so delete it with `git branch -D agent/<name>`. Never delete a worktree by hand.
- Stage only your own files; never `git add -A` or `git add .`. The git-guard hook asks the maintainer before git commands that could take in or throw away someone else's uncommitted work. It lets everything through in Copilot cloud agent jobs, which run alone in a throwaway sandbox where an "ask" would count as a refusal.
- Commit as soon as your checks pass, so a stale copy of a file (for example, restored by a closed chat) cannot silently undo your work.
- If `git status` shows changes you did not make, stop and ask before committing or restoring.

## Working in a Google Drive checkout

The maintainer's main checkout is in Google Drive, which also syncs `.git`. Drive causes problems that look like git or build faults. Watch for these, and tell the maintainer when one recurs:

- Conflict copies named `<name> (1)`, in the working tree or in `.git/refs` (there they make `git fetch` fail with "bad object"). Compare each with the original and ask before deleting it.
- Files that still hold another branch's content after a checkout. Run `git status` after every branch switch.
- "Permission denied" on `.git/worktrees/<name>` folders: they are read-only, not locked. Clear the attribute, then remove them.
- File locks that make the prepare script or the pre-commit hook fail. Run it again.
- `esphome compile` failing with "Access is denied". Build outside Drive by setting `ESPHOME_BUILD_PATH` to a temp folder (`run-tests.ps1 -Esphome` does this).

`worktree.ts` puts worktrees next to the main checkout (`..\GIT_everblu-meters-esp8266-improved-wt\<name>`), inside Drive, so the problems above apply there too. Claims in `.git/agent-claims/` sync as well, so claims made in chats on the maintainer's other machines show up here.

## Tool-specific files

- `.github/copilot-instructions.md`: Copilot code review guidance (points back here).
- `.github/instructions/`: path-specific Copilot instructions.
- `.github/hooks/`: Copilot hooks (VS Code agent mode and Copilot CLI). `agent-claims.json` lists the claims when a chat starts; `git-guard.json` asks before risky git commands. Both run `node`, so Node must be on `PATH`.
- `.github/skills/`: the `release`, `apply-review` and `review-pr` agent skills, plus `code-review-and-quality` (copied from [addyosmani/agent-skills](https://github.com/addyosmani/agent-skills) at `702dac3` with only an origin note added, MIT licence in its folder). Use `review-pr` to review a PR locally: it runs `code-review-and-quality` in an independent review agent, adds this repo's checks and verifies the findings. Use it instead of requesting a Copilot review on GitHub.
- `.github/prompts/`: code review prompt files.
