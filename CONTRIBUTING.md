# Contributing

Thanks for contributing to EverBlu meters.

## Source of truth for ESPHome component

The source of truth is:

- `src/`
- `ESPHOME/components/everblu_meter/`

The `ESPHOME-release/` folder is generated output.

## Do not edit generated files directly

Do not manually edit files in `ESPHOME-release/`.
Any direct edits will be overwritten the next time the release preparation script runs.

If you need to change generated content, edit the source files and regenerate:

### Windows

```powershell
./ESPHOME/prepare-component-release.ps1
```

### Linux or macOS

```bash
bash ./ESPHOME/prepare-component-release.sh
```

## Renaming a YAML config key

If you rename a key in the ESPHome component schema, wrap `CONFIG_SCHEMA` in
[`cv.rename_key`](https://developers.esphome.io/contributing/code/) rather than letting the
old spelling fail validation:

```python
CONFIG_SCHEMA = cv.All(
    cv.rename_key(
        CONF_OLD, CONF_NEW, removed_in="<version>", component="everblu_meter"
    ),
    cv.Schema({...}),
)
```

ESPHome then accepts the old key, migrates it in memory and logs a deprecation warning
naming the replacement and the removal version. Users get a window to update their YAML
instead of a hard failure on upgrade. Announce the rename in [CHANGELOG.md](CHANGELOG.md)
and drop the validator once the removal version ships.

Note that this only covers one-to-one key renames. Structural changes (a new required key,
a block being restructured, stricter value validation) still need a documented manual
migration.

ESPHome Device Builder's one-click config migration does not apply here. Its rules come
from Device Builder's own hand-written set plus a generated index built by scanning the
upstream ESPHome package, so keys belonging to an external component are never discovered.
`cv.rename_key` is the mechanism available to us, and it works everywhere: CLI, the Home
Assistant add-on and Device Builder alike.

## Pull request expectations

Before opening a PR, run most of the checks CI runs:

```powershell
pip install -r scripts/requirements-dev.txt   # first time only
./scripts/run-tests.ps1 -Build
```

That runs the host test suites (`pio test -e native`, `-e native_esphome` and `-e native_cc1101`), the ESPHome
config tests, and compiles both firmware targets. None of it needs a board, a radio or a
meter. Steps whose tooling is missing are reported as skipped rather than failing. Add
`-Esphome` if you changed `src/` or the component (it regenerates `ESPHOME-release/` and runs
`esphome compile` on it) and `-Lint` if you changed Python (it runs ruff). CI also runs cppcheck,
clang-format, the `native_cc1101_debug`, `native_cc1101_esp32` and `native_cc1101_legacy` host suites, the
`ESPHOME-release/` sync check and builds for more boards. See
[test/README.md](test/README.md) for the individual commands and for how to add a test.

If your PR changes files under `src/` or `ESPHOME/components/everblu_meter/`, you should also run the release preparation script and commit updated files in `ESPHOME-release/`.

A CI workflow validates that `ESPHOME-release/` matches generated output.
If it fails, run the script again from repository root and commit regenerated files.

## Code style & linting (pre-commit)

Linting and formatting are handled by [pre-commit](https://pre-commit.com) and mirror the
[ESPHome project's toolchain](https://developers.esphome.io/contributing/code/):

| Tool | Scope | Config |
| --- | --- | --- |
| **ruff** (lint + format) | all Python | [`ruff.toml`](ruff.toml) (mirrors ESPHome's rules) |
| **yamllint** | all YAML | [`.yamllint`](.yamllint) |
| **clang-format** | ESPHome component C++ | [`ESPHOME/components/everblu_meter/.clang-format`](ESPHOME/components/everblu_meter/.clang-format) (verbatim ESPHome style) |
| **doctoc** | tables of contents in `README.md` and `ESPHOME/README.md` | [`.pre-commit-config.yaml`](.pre-commit-config.yaml) |
| trailing-whitespace, end-of-file, check-yaml, … | repo hygiene | [`.pre-commit-config.yaml`](.pre-commit-config.yaml) |

ruff, yamllint and clang-format are installed **unpinned** (latest) into isolated environments,
so there are no versions to track. The other hooks are pinned in `.pre-commit-config.yaml` and
pre-commit.ci bumps them monthly.

Set it up once, then it runs automatically on every commit:

```bash
pip install pre-commit
pre-commit install
```

If you installed the old hook with `scripts/install-hooks.ps1`, run `pre-commit install --overwrite`
instead so the two do not both run.

When a commit touches `src/` or `ESPHOME/components/everblu_meter/`, the `esphome-release-sync`
hook regenerates `ESPHOME-release/`. If that changes any files the commit stops: stage
`ESPHOME-release/` and commit again.

Run it across the whole repo at any time:

```bash
pre-commit run --all-files
```

markdownlint checks every `.md` in the working tree that `.gitignore` does not exclude,
untracked ones included (apart from `docs/`, `LICENSE.md`, generated files and third-party
copies), whenever a commit stages a `.md` file, and stops the commit if it finds an issue. It
reads `.gitignore` files only, not `.git/info/exclude` or a global excludes file. So a stray
untracked `.md` with an issue blocks the commit too: fix it, delete it or move it to a folder
listed in `.gitignore`, such as `temp/`. It only reports. To fix what it can in place, run the
fix hook and review its changes before committing them:

```bash
pre-commit run markdownlint-check --all-files
pre-commit run markdownlint-fix --hook-stage manual --all-files
```

For C++ only, you can also use the helper scripts (no pre-commit required):

```powershell
./ESPHOME/format-component.ps1 -Fix     # Windows / PowerShell
```

```bash
ESPHOME/format-component.sh --fix        # Linux / macOS
```

These hooks are **not** a hard merge gate. They run locally on every commit once you have run
`pre-commit install`, and on pull requests the [pre-commit.ci](https://pre-commit.ci) app (if
enabled for the repository) runs them and can auto-fix issues for you.

The ESPHome component additionally follows ESPHome's C++ conventions (leaf classes marked
`final`, `this->` member access, trailing-underscore members). ESPHome's `clang-tidy` checks
are **not** wired into this repo because they require a full ESPHome build environment; see
[ESPHome `.clang-tidy`](https://github.com/esphome/esphome/blob/dev/.clang-tidy) for reference.

## CI and branch protection

Every pull request into `main` or `develop` must pass the check named `CI passed`
([`.github/workflows/ci-gate.yml`](.github/workflows/ci-gate.yml)). Most workflows only run
when their files change, so instead of requiring each one, the gate waits for whichever
workflows started on the pull request's commit and fails if any of them failed. If you
re-run a failed workflow and it passes, re-run the gate as well.

Repository admins can bypass the rule. The same ruleset blocks deleting or force-pushing
`main` and `develop`.

New ESPHome releases and betas are tested against `main` and `develop` by
[`.github/workflows/esphome-watch.yml`](.github/workflows/esphome-watch.yml). A failure
opens an issue labelled `esphome-compat`.
