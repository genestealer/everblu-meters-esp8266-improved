# run-tests.ps1
# Runs the host tests, the ESPHome config tests and (with -Build) the firmware
# builds, without any hardware. -Esphome and -Lint add the ESPHome compile and
# ruff checks that CI also runs. CI runs more than this script: cppcheck,
# clang-format, the native_cc1101_debug, native_cc1101_esp32 and native_cc1101_legacy host suites
# (run here only with -Coverage), the ESPHOME-release/ sync check and builds for more boards.
#
#   ./scripts/run-tests.ps1              # host test suites only (fast)
#   ./scripts/run-tests.ps1 -Build       # also compile both firmware targets
#   ./scripts/run-tests.ps1 -Esphome     # also esphome compile the component (slow)
#   ./scripts/run-tests.ps1 -Lint        # also ruff check and ruff format --check
#   ./scripts/run-tests.ps1 -Coverage    # also produce a gcovr summary
#   ./scripts/run-tests.ps1 -All         # everything
#   ./scripts/run-tests.ps1 -Serial      # mirror firmware log output to stdout
#
# Nothing here needs a board, a radio or a meter.
#
# First time: pip install -r scripts/requirements-dev.txt
# Steps whose tooling is missing are reported as SKIPPED rather than failing,
# so a partial environment still gets useful results.

[CmdletBinding()]
param(
    # Compile the ESP8266 and ESP32 firmware. Host tests cannot catch a
    # board-only compile break, so run this before pushing.
    [switch]$Build,

    # Regenerate ESPHOME-release/ and compile it with `esphome compile`. The
    # config tests only validate YAML, so a C++ break in the component needs this.
    [switch]$Esphome,

    # Run ruff over the Python, as the code-quality workflow does.
    [switch]$Lint,

    # Collect coverage over the host-tested sources, as the CI coverage job does
    # (it also runs the native_cc1101_debug, _esp32 and _legacy suites).
    [switch]$Coverage,

    # Equivalent to -Build -Esphome -Lint -Coverage.
    [switch]$All,

    # Show the firmware's own log output, which the suites suppress by default.
    [switch]$Serial
)

$ErrorActionPreference = "Stop"

if ($All) {
    $Build = $true
    $Esphome = $true
    $Lint = $true
    $Coverage = $true
}

$results = [ordered]@{}
$failed = @()

function Invoke-Step {
    param(
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)][scriptblock]$Action
    )

    Write-Host ""
    Write-Host "==> $Name" -ForegroundColor Cyan

    $code = 0
    $previous = $ErrorActionPreference

    # Several of these tools write progress to stderr even on success (gcovr
    # logs "(INFO) Reading coverage data..." there). Under a Stop preference
    # PowerShell turns that into a terminating NativeCommandError, so the step
    # would be reported as failed despite a zero exit code. Judge success by the
    # exit code alone.
    $ErrorActionPreference = "Continue"
    try {
        $global:LASTEXITCODE = 0
        & $Action
        $code = $LASTEXITCODE
    }
    catch {
        Write-Host "    $($_.Exception.Message)" -ForegroundColor Red
        $code = 1
    }
    finally {
        $ErrorActionPreference = $previous
    }

    if ($code -eq 0) {
        $script:results[$Name] = "PASS"
        Write-Host "    $Name : PASS" -ForegroundColor Green
    }
    else {
        $script:results[$Name] = "FAIL"
        $script:failed += $Name
        Write-Host "    $Name : FAIL (exit $code)" -ForegroundColor Red
    }
}

function Write-SkippedStep {
    param(
        [Parameter(Mandatory)][string]$Name,
        [Parameter(Mandatory)][string]$Reason
    )

    Write-Host ""
    Write-Host "==> $Name" -ForegroundColor Cyan
    $script:results[$Name] = "SKIP"
    Write-Host "    $Name : SKIPPED - $Reason" -ForegroundColor Yellow
}

function Test-PythonModule {
    param([Parameter(Mandatory)][string]$Module)

    # Probe the interpreter the script will actually invoke, which is not
    # necessarily the one that installed the package. All streams are discarded:
    # a failed import writes a traceback to stderr, which PowerShell would
    # otherwise turn into a terminating NativeCommandError.
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & python -c "import $Module" *> $null
        return ($LASTEXITCODE -eq 0)
    }
    catch {
        return $false
    }
    finally {
        $ErrorActionPreference = $previous
    }
}

$installHint = "install the dev dependencies: pip install -r scripts/requirements-dev.txt"

# Run from the repository root regardless of where the script was invoked.
Push-Location (Join-Path $PSScriptRoot "..")

$hadSerial = Test-Path Env:\EVERBLU_NATIVE_SERIAL
if ($Serial) {
    $env:EVERBLU_NATIVE_SERIAL = "1"
}

try {
    if (-not (Get-Command pio -ErrorAction SilentlyContinue)) {
        Write-Host "PlatformIO ('pio') is not on PATH. Please $installHint" -ForegroundColor Red
        exit 1
    }

    # Host test suites. -e native covers the MQTT-mode code; -e native_esphome
    # rebuilds the shared sources with USE_ESPHOME so the ESPHome publisher,
    # which is otherwise compiled out entirely, is exercised too; -e native_cc1101
    # links the real CC1101 driver against a simulated SPI bus, which the other
    # two replace with FakeRadio.
    Invoke-Step "Host tests (native)" { pio test -e native }
    Invoke-Step "Host tests (native_esphome)" { pio test -e native_esphome }
    Invoke-Step "Host tests (native_cc1101)" { pio test -e native_cc1101 }
    # The native suites again under sanitisers: ASan and UBSan on Linux, UBSan
    # only on Windows, where MinGW has no ASan runtime.
    Invoke-Step "Host tests (native_asan)" { pio test -e native_asan }

    # Tests for the Python helper scripts (fixture extractor). pytest only.
    if (-not (Test-PythonModule "pytest")) {
        Write-SkippedStep "Script tests" "pytest is not available to '$((Get-Command python).Source)'. Please $installHint"
    }
    else {
        Invoke-Step "Script tests" { python -m pytest tests/scripts -q }
    }

    # ESPHome YAML schema validation. These import the real ESPHome validators,
    # so they need both esphome and pytest.
    if (-not (Test-PythonModule "pytest")) {
        Write-SkippedStep "ESPHome config tests" "pytest is not available to '$((Get-Command python).Source)'. Please $installHint"
    }
    elseif (-not (Test-PythonModule "esphome")) {
        Write-SkippedStep "ESPHome config tests" "esphome is not available to '$((Get-Command python).Source)'. Please $installHint"
    }
    else {
        Invoke-Step "ESPHome config tests" { python -m pytest tests/esphome -q }
    }

    if ($Build) {
        Invoke-Step "Firmware build (huzzah)" { pio run -e huzzah }
        Invoke-Step "Firmware build (esp32dev)" { pio run -e esp32dev }
    }

    if ($Esphome) {
        # Every option on ESP8266, two meters on one radio, the build without
        # api:, ESP32 and every option on ESP32 (gas). CI compiles more on each
        # PR; these cover the #ifdef paths the component has.
        $esphomeConfigs = @(
            "test.esp8266-full",
            "test.esp8266-multi",
            "test.esp8266-no-api",
            "test.esp32-ard",
            "test.esp32-full"
        )

        if (-not (Test-PythonModule "esphome")) {
            foreach ($config in $esphomeConfigs) {
                Write-SkippedStep "ESPHome compile ($config)" "esphome is not available to '$((Get-Command python).Source)'. Please $installHint"
            }
        }
        else {
            # The test configs load the component from ESPHOME-release/, so
            # regenerate it first or the compile checks a stale copy. This is
            # what the pre-commit hook does too; commit any changes it makes.
            Invoke-Step "Regenerate ESPHOME-release" { & ./ESPHOME/prepare-component-release.ps1 }

            # ESPHome builds under the config's folder by default, which fails
            # with "Access is denied" when the checkout is in a synced folder
            # such as Google Drive. Build in the temp folder unless told
            # otherwise, in a folder per checkout so parallel worktrees do not
            # share build output.
            $hadBuildPath = Test-Path Env:\ESPHOME_BUILD_PATH
            if (-not $hadBuildPath) {
                $sha1 = [Security.Cryptography.SHA1]::Create()
                $rootBytes = [Text.Encoding]::UTF8.GetBytes((Get-Location).Path.ToLowerInvariant())
                $checkoutId = ([BitConverter]::ToString($sha1.ComputeHash($rootBytes)) -replace "-", "").Substring(0, 8)
                $env:ESPHOME_BUILD_PATH = Join-Path ([IO.Path]::GetTempPath()) "esphome-build-$checkoutId"
            }
            try {
                foreach ($config in $esphomeConfigs) {
                    $path = ".ci/esphome/everblu_meter/$config.yaml"
                    Invoke-Step "ESPHome compile ($config)" { python -m esphome compile $path }
                }
            }
            finally {
                if (-not $hadBuildPath) {
                    Remove-Item Env:\ESPHOME_BUILD_PATH -ErrorAction SilentlyContinue
                }
            }
        }
    }

    if ($Lint) {
        if (-not (Test-PythonModule "ruff")) {
            Write-SkippedStep "ruff" "ruff is not available to '$((Get-Command python).Source)'. Please $installHint"
        }
        else {
            Invoke-Step "ruff check" { python -m ruff check . }
            Invoke-Step "ruff format --check" { python -m ruff format --check . }
        }
    }

    if ($Coverage) {
        # The coverage job also runs the other three CC1101 driver builds, whose
        # #ifdef arms (debug output, ESP32 pins, GDO2 opted out) the report needs.
        Invoke-Step "Host tests (native_cc1101_debug)" { pio test -e native_cc1101_debug }
        Invoke-Step "Host tests (native_cc1101_esp32)" { pio test -e native_cc1101_esp32 }
        Invoke-Step "Host tests (native_cc1101_legacy)" { pio test -e native_cc1101_legacy }

        # .pio/build/ spans every native environment run above, which compile
        # several of these sources more than once under different preprocessor
        # settings. gcovr merges the runs per source file, so the line totals are
        # sound but per-line figures in #ifdef-heavy files read as the union of
        # all of them. Same builds and command as the CI coverage job
        # (.github/workflows/coverage.yml).
        $gcovrArgs = @(
            "--root", ".",
            "--object-directory", ".pio/build/",
            "--print-summary",
            "--filter", "src/",
            "--exclude-throw-branches"
        )

        # Prefer the console script, but fall back to the module: a virtual
        # environment's Scripts directory is not always on PATH in the shell
        # that installed into it.
        if (Get-Command gcovr -ErrorAction SilentlyContinue) {
            Invoke-Step "Coverage" { gcovr @gcovrArgs }
        }
        elseif (Test-PythonModule "gcovr") {
            Invoke-Step "Coverage" { python -m gcovr @gcovrArgs }
        }
        else {
            Write-SkippedStep "Coverage" "gcovr is not available. Please $installHint"
        }
    }

    Write-Host ""
    Write-Host "================ SUMMARY ================" -ForegroundColor Cyan
    foreach ($entry in $results.GetEnumerator()) {
        $colour = switch ($entry.Value) {
            "PASS" { "Green" }
            "SKIP" { "Yellow" }
            default { "Red" }
        }
        Write-Host ("  {0,-40} {1}" -f $entry.Key, $entry.Value) -ForegroundColor $colour
    }
    Write-Host "=========================================" -ForegroundColor Cyan

    if ($failed.Count -gt 0) {
        Write-Host ""
        Write-Host "$($failed.Count) step(s) failed: $($failed -join ', ')" -ForegroundColor Red
        exit 1
    }

    $skipped = @($results.GetEnumerator() | Where-Object { $_.Value -eq "SKIP" })

    Write-Host ""
    Write-Host "All checks passed." -ForegroundColor Green
    if ($skipped.Count -gt 0) {
        Write-Host "$($skipped.Count) step(s) skipped for missing tools. To $installHint" -ForegroundColor Yellow
    }
    if (-not $Build) {
        Write-Host "Firmware was not compiled. Run with -Build before pushing." -ForegroundColor Yellow
    }
    exit 0
}
finally {
    if ($Serial -and -not $hadSerial) {
        Remove-Item Env:\EVERBLU_NATIVE_SERIAL -ErrorAction SilentlyContinue
    }
    Pop-Location
}
