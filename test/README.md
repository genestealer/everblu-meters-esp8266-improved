# Unit Tests

Unit tests for the EverBlu Meters ESP8266/ESP32 project, using the Unity test
framework. Every suite runs on the host: no board, no radio, no meter needed.

## Suites

### `test_native_meter_fixtures/`

End-to-end replay of real radio captures.

- Raw oversampled CC1101 receive buffers from `test/fixtures/meter_frames/raw_frames.lst`
  are pushed through the RADIAN decoder, then the parser, then checked against
  the expected meter reading.
- Fully decoded 124-byte frames from `test/fixtures/meter_frames/fixtures.lst`
  are parsed and checked field by field.
- Also covers CRC validation, framing errors, glitch tolerance, buffer
  truncation, history bounds and read-failure classification.
- `test_transmit_frame.cpp` covers the other direction: the interrogation frame
  built by `Make_Radian_Master_req()` is pushed back through the receiver and
  checked to recover the original payload, identity and CRC.
- `test_mutation.cpp` corrupts the captures the way a radio link does (bit
  errors, bursts, wrong length bytes, sample slips, truncation, pure noise) with
  a fixed-seed PRNG. Errors CRC-16 is guaranteed to catch must all be caught;
  heavier damage may only pass at the CRC's chance rate; nothing may write
  outside the decoder's buffer; and the decoder must keep recovering most
  single-sample faults (floors at 90% and 95%, measured at 94% and 98%).
  It enters through the public decode, CRC and parse functions only, so it
  carries over to a rewritten decoder or parser.
- `test_send_guard.cpp` checks the send allow-list. Of all 256 command codes
  only 0x40 passes in the 19-byte form, only 0x70 in the 29-byte form and only
  0x6A in the 30-byte form. Only frames 1, 7 and 8 and blocks 3 and 36 pass. A
  request of any other length, with a non-zero time or access byte, with any
  other fixed field changed, with a wrong CRC, with any bit of its line coding
  flipped or with other stop bits is refused. `test_native_cc1101_link` checks
  that a refused request never reaches the radio.
- `test_requests.cpp` checks every request the firmware can build byte for byte
  against the protocol description, CRC included, and that each passes the
  allow-list. `test_reply_frames.cpp` parses 0x70 and 0x6A replies built field
  by field from the description. One water meter answered each of these
  requests on 1 January 2027 with the layouts described; those replies are not
  stored as fixtures. The synthetic frames from PR #165 in
  `test/fixtures/full_fdr/pr165_synthetic.h` are used only to check that the
  parser agrees with that work.
- `test_field_parser.cpp` compares the field-table parser with a frozen copy of
  the fixed-offset parser it replaced (#195) on every capture, at every
  truncated length and with single bytes changed. Changing what the parser
  returns on purpose means updating that copy.

To add a fixture from a firmware log:

```bash
python scripts/extract-meter-fixture.py --input meter-capture.log --append --name-prefix capture
```

### `test_embedded_unit/`

Pure logic tests for the platform-neutral parts of the firmware.

- `test_config_validation.cpp` - meter code parsing, schedule string validation
- `test_schedule_manager.cpp` - reading days, UTC/local conversion, clamping, auto-alignment to the meter wake window
- `test_utils.cpp` - CRC-16/KERMIT correctness, determinism and bit-flip detection
- `test_meter_history.cpp` - monthly usage maths, meter-reset handling, the history JSON payload
- `test_delayed_calls.cpp` - the MQTT build's delayed call queue: firing on time across the `millis()` wrap, order, calls that queue themselves again
- `test_runner.cpp` - the single Unity entry point; every test case is registered here

### `test_native_meter_reader/`

Behaviour of the two stateful services, driven against fake hardware.

- `test_meter_reader.cpp` - retry sequence and backoff, post-failure cooldown,
  schedule gating and edge detection, failure classification, publish ordering,
  the manual stop path and the automatic scan after a failure streak
- `test_frequency_manager.cpp` - deep scan lock and abort paths, the calibration
  quality guard, persistence round-trips and adaptive FREQEST tracking
- `test_simulated_meter.cpp` - deep and recovery scans against meters modelled
  on recorded scans (see [Simulated meters](#simulated-meters)), over 20 seeds
  each, including band drift of up to 95 kHz between days

### `test_native_cc1101_link/`

The boot-time SPI link self-test in `cc1101_init()`.

This is the only suite that links the real `src/core/cc1101.cpp`. It runs under
`[env:native_cc1101]`, where `test/native_shims/SPI.h` stands in for the bus and
`native_cc1101_device.h` stands in for the radio, so the driver's own SPI
handling is exercised rather than replaced by `FakeRadio`.

Covers the healthy path, a MISO line stuck at any constant (including 0x0F and
0x14, values the old identity-only check would have accepted), an absent radio,
an unknown silicon revision, an unstable bus, and re-running the self-test on
the repeated `cc1101_init()` calls a frequency scan makes.

### `test_native_esphome_publisher/`

ESPHomeDataPublisher, built the way the shipped external component builds it.

Runs under `[env:native_esphome]` rather than `[env:native]`, because the whole
publisher is wrapped in `#ifdef USE_ESPHOME` and the ESPHome build needs a
flattened include path. The recording sensor stubs live in
`test/native_esphome/esphome/`, on that environment's include path only, so
`__has_include("esphome/core/log.h")` stays false for the MQTT-mode suites.

Covers sensor population and formatting, the history payload and its
"unavailable" fallbacks, null-argument handling, unit conversions, and the
"first non-null registration wins" rule for the sensors that describe the one
shared radio.

## Fakes and the virtual clock

`test/native_fakes.{h,cpp}` provides the test doubles. It sits in the test root
rather than in a suite folder because PlatformIO compiles everything listed in
`build_src_filter` into *every* host test binary, so all suites have to be able
to resolve the same symbols.

It replaces three things at link time:

| Replaced | Why |
| --- | --- |
| CC1101 free functions (`cc1101_init`, `get_meter_data_for_meter`, ...) | No radio on the host |
| `StorageAbstraction` | No EEPROM or NVS on the host |
| `WifiSerialStream` / `WiFiSerial` | No network stack; log output goes to stdout. Only compiled when `WIFI_SERIAL_MONITOR_ENABLED` is `1`, which `env:native` sets so the mirror path stays covered on the host |

The CC1101 replacement is skipped when `EVERBLU_NATIVE_REAL_CC1101` is defined,
which `[env:native_cc1101]` sets so the real driver can be linked instead.
That environment simulates the layer below the driver rather than the driver
itself: `test/native_shims/SPI.h` routes every transfer to a handler, and
`test/test_native_cc1101_link/native_cc1101_device.h` answers as a CC1101 whose
MISO line can be made to stick, float or misbehave on demand.

The fake radio answers in one of two modes. Scripted mode consumes a queue of
`tmeter_data` outcomes, repeating the last entry once the script runs out.
Frequency-selective mode places a simulated carrier at a chosen offset and only
answers while the radio is tuned inside the response window, reporting a FREQEST
proportional to the tuning error. That is what makes the deep frequency scan
testable in milliseconds instead of the minutes a real sweep takes.

The shim clock is virtual and starts at a fixed value. Tests move time with
`nativeClockAdvance(ms)`, and `delay()` advances it too, so retry delays and
cooldowns are exercised instantly and deterministically. Nothing ever sleeps.

## Simulated meters

The frequency-selective fake radio has an assumed shape: a 10 kHz window and a
FREQEST that grows with the tuning error. Recorded scans look different. Meters
answer over bands of 30 to 60 kHz, lose some frames inside them and may report
the same FREQEST everywhere. Some stop answering when a request comes too far
below (or above) the frequency they last answered on.

`test/simulated_meter.h` builds a meter from a recorded scan in
`test/fixtures/scan_curves/`: the band, the decode rate inside it, RSSI,
FREQEST and the optional silence rules. A test replays each capture through the
model step by step and checks it transmits exactly where the meter did.
`test_simulated_meter.cpp` runs the
real scans against every curve in that folder, so a new capture becomes a new
scenario without any code. How to record and add a curve is in
[`fixtures/scan_curves/README.md`](fixtures/scan_curves/README.md).

## Running

```powershell
# One-off: install the tooling (platformio, pytest, esphome, gcovr, ruff)
pip install -r scripts/requirements-dev.txt

# Most of what CI runs
./scripts/run-tests.ps1            # host suites only (a few seconds)
./scripts/run-tests.ps1 -Build     # also compile both firmware targets
./scripts/run-tests.ps1 -Esphome   # also regenerate ESPHOME-release/ and esphome compile it (minutes)
./scripts/run-tests.ps1 -Lint      # also run ruff
./scripts/run-tests.ps1 -All       # all of the above, plus coverage
./scripts/run-tests.ps1 -Serial    # show the firmware log output
```

Or drive PlatformIO directly:

```bash
# All MQTT-mode host suites
pio test -e native

# The ESPHome-mode suite
pio test -e native_esphome

# The CC1101 driver suite
pio test -e native_cc1101

# The [env:native] suites under sanitisers. Linux gets ASan and UBSan; Windows
# gets UBSan only, as MinGW ships no ASan runtime (see scripts/native_sanitizers.py)
pio test -e native_asan

# One suite
pio test -e native -f test_embedded_unit

# Verbose
pio test -e native -v
```

`pio test -e huzzah` (or any board environment) deliberately runs nothing:
`test_ignore` in `platformio.ini` excludes every suite, because none of them
needs hardware and all are already covered on the host in CI.

## Native Arduino shim

`test/native_shims/Arduino.h` is a small stand-in for the Arduino core, added to
the include path only by `[env:native]`. It supplies `millis()`, `delay()`,
`constrain()`, `map()`, the `Print`/`Stream` base classes and a `Serial` object,
so that shared service code such as `src/services/schedule_manager.cpp` compiles
on a desktop host.

Serial output from the firmware under test is discarded by default. Set
`EVERBLU_NATIVE_SERIAL=1` to mirror it to stdout when debugging a failure.

Keep the shim minimal. Extend it when a newly host-tested source needs a symbol,
rather than trying to emulate the whole Arduino API.

## Adding a test

1. Add the test function to the relevant `test_*.cpp` file, or create a new one
   in the same suite directory.
2. Declare it and register it with `RUN_TEST(...)` in that suite's runner
   (`test_runner.cpp` for `test_embedded_unit`, `test_native_meter_reader` and
   `test_native_esphome_publisher`, `main()` for `test_native_meter_fixtures`).
3. Do not define `setUp`, `tearDown` or `main` in the individual test files:
   Unity allows only one of each per suite binary.
4. If the code under test is not already compiled for the host, add its `.cpp`
   to `build_src_filter` under `[env:native]` in `platformio.ini`.

## Assertions

Commonly used Unity assertions:

- `TEST_ASSERT_TRUE(condition)`
- `TEST_ASSERT_FALSE(condition)`
- `TEST_ASSERT_EQUAL_INT(expected, actual)`
- `TEST_ASSERT_EQUAL_UINT32(expected, actual)`
- `TEST_ASSERT_EQUAL_HEX16(expected, actual)`
- `TEST_ASSERT_NOT_EQUAL(expected, actual)`
- `TEST_ASSERT_FLOAT_WITHIN(delta, expected, actual)`
- `TEST_ASSERT_NULL(pointer)` / `TEST_ASSERT_NOT_NULL(pointer)`

See the [Unity assertion reference](https://github.com/ThrowTheSwitch/Unity/blob/master/docs/UnityAssertionsReference.md)
for the full list.

## Coverage

CI collects coverage over every file under `src/` that a host test builds, with
gcovr, and uploads only that report to Codecov. Locally:

```bash
pio test -e native
pio test -e native_esphome
pio test -e native_cc1101
pio test -e native_cc1101_debug
pio test -e native_cc1101_esp32
pio test -e native_cc1101_legacy
gcovr --root . --object-directory .pio/build/ --print-summary \
  --filter src/ --exclude-throw-branches
```

The coverage builds use `-fno-exceptions`, as the ESP8266 build does, so calls carry no
exception edges that no test could take. `--exclude-throw-branches` is a safeguard
that would drop any left in code inlined from library headers; it drops nothing today.
