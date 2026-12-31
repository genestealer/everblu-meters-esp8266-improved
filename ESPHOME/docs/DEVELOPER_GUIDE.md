# ESPHome Integration - Developer Guide

> **📚 For end-users**: See [Get started with ESPHome](../../docs/getting-started/esphome.md) to set up a meter and the [ESPHome reference](../README.md) for every option and sensor. For Home Assistant integration details, see [Home Assistant Integration](ESPHOME_HOME_ASSISTANT_INTEGRATION.md).

This document contains technical architecture details for developers who want to understand or extend the ESPHome integration. The [component structure](#component-structure), [extending the component](#extending-the-component) and [code style](#code-style-and-formatting) sections at the end describe the component as it is now.

## Architecture Overview

The refactored codebase is designed for **maximum reusability** across different projects, especially ESPHome custom components. The key design principle is **dependency injection** - platform-specific implementations are injected rather than hard-coded.

## Why This Matters

The original 91JJ ESPHome fork had to make huge changes because the frequency management code was tightly coupled to specific implementations. This refactoring eliminates those barriers.

## Architecture

### Modular Components

The codebase is split into three independent layers:

1. **Storage Abstraction** (`storage_abstraction.h/cpp`)
   - Platform-independent persistent storage
   - Works on both ESP8266 (EEPROM) and ESP32 (Preferences)
   - No external dependencies

2. **Frequency Manager** (`frequency_manager.h/cpp`)
   - Frequency calibration and optimization logic
   - **Uses dependency injection** - no hard CC1101 dependencies
   - Can work with ANY CC1101 wrapper implementation

3. **Application Layer** (`main.cpp`)
   - MQTT, WiFi, Home Assistant integration
   - Injects CC1101 functions into FrequencyManager
   - Shows example usage pattern

### Key Feature: Dependency Injection

The `FrequencyManager` class does NOT directly call CC1101 functions. Instead, it accepts **function pointers** (callbacks) that you inject:

```cpp
// Function pointer types
typedef bool (*RadioInitCallback)(float freq);
typedef tmeter_data (*MeterReadCallback)();
typedef void (*StatusCallback)(const char *state, const char *message);

// Setter methods
FrequencyManager::setRadioInitCallback(your_radio_init_function);
FrequencyManager::setMeterReadCallback(your_meter_read_function);
```

This means:

- ✅ ESPHome can inject its own CC1101 wrapper methods
- ✅ Arduino projects can inject raw CC1101 calls
- ✅ Other frameworks can inject their own implementations
- ✅ **Same frequency logic works everywhere**

## ESPHome Integration Pattern

### Step 1: Copy Core Modules

Copy these files to your ESPHome custom component:

```text
components/your_component/
├── storage_abstraction.h
├── storage_abstraction.cpp
├── frequency_manager.h
└── frequency_manager.cpp
```

These files have **no MQTT or Arduino-specific dependencies** (just Arduino.h for Serial, which ESPHome provides).

### Step 2: Create Your Component

```cpp
// your_component.h
#include "esphome/core/component.h"
#include "frequency_manager.h"
#include "storage_abstraction.h"

class YourComponent : public Component {
public:
    void setup() override;
    void loop() override;

    // Your CC1101 wrapper methods
    bool init_radio(float freq);
    tmeter_data read_meter();

private:
    // CC1101 instance (ESPHome's CC1101 component)
    CC1101 *cc1101_;
};
```

### Step 3: Inject Callbacks in setup()

```cpp
// your_component.cpp
void YourComponent::setup() {
    // Inject THIS component's methods into FrequencyManager
    FrequencyManager::setRadioInitCallback([this](float freq) {
        return this->init_radio(freq);
    });

    FrequencyManager::setMeterReadCallback([this]() {
        return this->read_meter();
    });

    // Now initialize - FrequencyManager will use YOUR functions
    FrequencyManager::begin(433.82f);

    // Optionally perform frequency scan
    if (FrequencyManager::shouldPerformAutoScan()) {
        auto status_cb = [](const char *state, const char *msg) {
            ESP_LOGI("freq", "Status: %s - %s", state, msg);
        };
        FrequencyManager::performWideInitialScan(status_cb);
    }
}

bool YourComponent::init_radio(float freq) {
    // Use ESPHome's CC1101 component methods here
    this->cc1101_->set_frequency(freq);
    this->cc1101_->begin();
    return this->cc1101_->is_connected();
}

tmeter_data YourComponent::read_meter() {
    // Call your meter reading logic using ESPHome's CC1101
    tmeter_data result;
    // ... your implementation ...
    return result;
}
```

### Step 4: Use FrequencyManager Features

```cpp
void YourComponent::loop() {
    // Get current optimal frequency
    float freq = FrequencyManager::getTunedFrequency();

    // After successful meter read, adapt frequency
    if (meter_read_successful) {
        FrequencyManager::adaptiveFrequencyTracking(freqest_value);
    }

    // Manual frequency scan if needed
    if (should_scan) {
        FrequencyManager::performFrequencyScan(nullptr);
    }
}
```

## Complete Example: ESPHome Custom Component

### esphome_meter.h

```cpp
#pragma once

#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "frequency_manager.h"
#include "storage_abstraction.h"

namespace esphome {
namespace everblu_meter {

class EverbluMeter : public PollingComponent {
public:
    void setup() override;
    void update() override;

    void set_frequency(float freq) { base_frequency_ = freq; }
    void set_cc1101(/* ESPHome CC1101 component */) { /* ... */ }

protected:
    bool init_radio_at_frequency(float freq);
    tmeter_data read_meter_data();

    float base_frequency_{433.82f};
    // CC1101 reference...
};

} // namespace everblu_meter
} // namespace esphome
```

### esphome_meter.cpp

```cpp
#include "esphome_meter.h"
#include "esphome/core/log.h"

namespace esphome {
namespace everblu_meter {

static const char *TAG = "everblu_meter";

void EverbluMeter::setup() {
    ESP_LOGI(TAG, "Setting up EverBlu meter component...");

    // Inject our methods into FrequencyManager using lambdas
    FrequencyManager::setRadioInitCallback([this](float freq) -> bool {
        return this->init_radio_at_frequency(freq);
    });

    FrequencyManager::setMeterReadCallback([this]() -> tmeter_data {
        return this->read_meter_data();
    });

    // Initialize frequency management
    float stored_offset = FrequencyManager::begin(this->base_frequency_);
    ESP_LOGI(TAG, "Frequency offset loaded: %.6f MHz", stored_offset);

    // Perform initial scan if no stored offset
    if (FrequencyManager::shouldPerformAutoScan()) {
        ESP_LOGW(TAG, "No frequency offset found - performing initial scan...");

        auto status = [](const char *state, const char *msg) {
            ESP_LOGI(TAG, "[SCAN] %s: %s", state, msg);
        };

        FrequencyManager::performWideInitialScan(status);
        ESP_LOGI(TAG, "Initial scan complete!");
    }
}

void EverbluMeter::update() {
    // Called every polling interval
    float freq = FrequencyManager::getTunedFrequency();

    // Initialize radio at optimal frequency
    if (!init_radio_at_frequency(freq)) {
        ESP_LOGE(TAG, "Failed to initialize radio at %.6f MHz", freq);
        return;
    }

    // Read meter data
    tmeter_data data = read_meter_data();

    if (data.reads_counter > 0) {
        ESP_LOGI(TAG, "Meter read successful - RSSI: %d dBm", data.rssi_dbm);

        // Adaptive tracking: let FrequencyManager optimize frequency
        FrequencyManager::adaptiveFrequencyTracking(data.freqest);

        // Publish to sensors...
    } else {
        ESP_LOGW(TAG, "No meter data received");
    }
}

bool EverbluMeter::init_radio_at_frequency(float freq) {
    // Use ESPHome's CC1101 component to initialize radio
    ESP_LOGD(TAG, "Initializing CC1101 at %.6f MHz", freq);

    // Example (adapt to your CC1101 component):
    // this->cc1101_->set_frequency(freq);
    // this->cc1101_->set_modulation(...);
    // return this->cc1101_->begin();

    return true; // Replace with actual implementation
}

tmeter_data EverbluMeter::read_meter_data() {
    tmeter_data result = {};

    // Your meter reading logic here using ESPHome's CC1101
    // Example:
    // this->cc1101_->receive_mode();
    // ... wait for data ...
    // result.reads_counter = 1;
    // result.rssi_dbm = this->cc1101_->get_rssi();

    return result;
}

} // namespace everblu_meter
} // namespace esphome

```

### YAML Configuration

```yaml
external_components:
  - source: github://yourusername/everblu-esphome
    components: [ everblu_meter ]

everblu_meter:
  frequency: 433.82  # Base meter frequency in MHz

sensor:
  - platform: everblu_meter
    name: "Water Consumption"
    update_interval: 60s
```

## Benefits of This Approach

### ✅ No Code Duplication

- Core frequency logic stays in one place
- Bug fixes benefit all projects
- Improvements are portable

### ✅ Clean Separation

- Storage abstraction handles platform differences
- Frequency manager handles calibration logic
- Your component handles CC1101 specifics

### ✅ Easy Testing

- Can inject mock functions for unit tests
- Can test frequency logic without hardware
- Can validate algorithms independently

### ✅ Framework Agnostic

- Works with Arduino (current main.cpp)
- Works with ESPHome (shown above)
- Works with PlatformIO, ESP-IDF, etc.

## Migration from 91JJ Fork

If you're currently using the 91JJ ESPHome fork:

1. **Keep your CC1101 component** - no need to change it
2. **Copy the new modules** - storage_abstraction, frequency_manager
3. **Inject your CC1101 methods** - use the callback pattern shown above
4. **Remove old frequency code** - the new modules handle it all

### Before (91JJ Pattern)

```cpp
// Had to rewrite everything in cc1101_component
void CC1101Component::perform_frequency_scan() {
    // Duplicated frequency logic here
    // Tightly coupled to ESPHome
}
```

### After (New Pattern)

```cpp

// Reuse existing FrequencyManager
FrequencyManager::setRadioInitCallback([this](float f) {
    return this->cc1101_init(f);
});
FrequencyManager::performFrequencyScan(nullptr);

```

## Advanced: Customizing Frequency Behavior

### Disable Auto-Scan

```cpp
FrequencyManager::setAutoScanEnabled(false);
```

### Adjust Adaptive Threshold

```cpp
// Adapt after 20 reads instead of default 10
FrequencyManager::setAdaptiveThreshold(20);
```

### Manual Frequency Scan

```cpp
// With status updates
auto status = [](const char *state, const char *msg) {
    ESP_LOGI(TAG, "%s: %s", state, msg);
};
FrequencyManager::performFrequencyScan(status);

// Without status updates
FrequencyManager::performFrequencyScan(nullptr);
```

### Direct Offset Control

```cpp
// Get current offset
float offset = FrequencyManager::getOffset();

// Set new offset
FrequencyManager::setOffset(-0.005f);  // -5 kHz


// Save to storage
FrequencyManager::saveFrequencyOffset(offset);
```

## Storage Behavior

The `StorageAbstraction` module automatically handles:

- **ESP8266**: Uses EEPROM with automatic commit
- **ESP32**: Uses Preferences with namespace "everblu"
- **Validation**: Magic number (0xABCD) prevents reading garbage
- **Range checking**: Rejects offsets outside ±100 kHz

Storage keys:

- `freq_offset`: Frequency offset in MHz (validated)

## Testing Your Integration

### Verify Callbacks Are Set

```cpp
// FrequencyManager will print errors if callbacks not set
FrequencyManager::begin(433.82);
// Should log: "> FrequencyManager: Radio init callback registered"
//             "> FrequencyManager: Meter read callback registered"
//             "> FrequencyManager initialized: base=433.820000 MHz, offset=0.000000 MHz"
```

### Test Frequency Scan

```cpp
// Run a narrow scan (±30 kHz)

FrequencyManager::performFrequencyScan([](const char *s, const char *m) {
    ESP_LOGI(TAG, "Scan: %s - %s", s, m);
});

```

### Test Adaptive Tracking

```cpp

// After each successful meter read:
FrequencyManager::adaptiveFrequencyTracking(freqest_register_value);
// Watch logs for automatic frequency adjustments
```

## Troubleshooting

### "ERROR: Radio init callback not set"

- Call `FrequencyManager::setRadioInitCallback()` **before** `begin()`

### "ERROR: Meter read callback not set"

- Call `FrequencyManager::setMeterReadCallback()` **before** `begin()`

### Frequency scans fail

- Verify your `RadioInitCallback` returns `true` on success
- Check your CC1101 is properly initialized
- Ensure antenna is connected

### Adaptive tracking not working

- Verify `freqest` register is being read from CC1101
- Check `freqest` value is not always 0
- Increase adaptive threshold if reads are noisy

## Summary

This refactored architecture provides **maximum flexibility** for ESPHome integration while maintaining all the sophisticated frequency management features. By using dependency injection, you can:

1. Use ANY CC1101 wrapper (ESPHome, Arduino, custom)
2. Keep all frequency logic in one tested module
3. Avoid code duplication across projects
4. Easily port to new platforms

The key is the callback pattern - your code tells FrequencyManager "use MY functions" rather than FrequencyManager dictating which functions you must have.

## Component structure

Moved here from the ESPHome README and the old integration guide.

The component uses an adapter pattern to keep platform-specific code apart from the meter reading logic:

```text
EverbluMeterComponent (ESPHome)
├── ESPHomeConfigProvider    → Configuration from YAML
├── ESPHomeTimeProvider      → Time synchronisation
├── ESPHomeDataPublisher     → Sensor publishing
└── MeterReader (shared)
    ├── CC1101               → Radio hardware
    ├── FrequencyManager     → Frequency optimisation
    └── ScheduleManager      → Reading schedule
```

The shared code is in three layers:

1. **Core services** (`src/services/`): `MeterReader` (reading orchestration), `FrequencyManager` (frequency calibration), `ScheduleManager` (daily schedule) and `StorageAbstraction` (persistent storage).
2. **Adapter interfaces** (`src/adapters/`): `IConfigProvider`, `ITimeProvider` and `IDataPublisher`.
3. **ESPHome adapters** (`src/adapters/implementations/`): `ESPHomeConfigProvider` reads the YAML settings, `ESPHomeTimeProvider` uses ESPHome's `RealTimeClock` and `ESPHomeDataPublisher` publishes to the ESPHome entities.

`prepare-component-release.ps1` (or `.sh`) copies the component and the shared code from `src/` into `ESPHOME-release/everblu_meter/`, which is what users load. It flattens them into that one folder (no `core/`, `services/` or `adapters/` subfolders) and rewrites the `#include` paths to match, so `everblu_meter.cpp`, `cc1101.cpp`, `meter_reader.cpp`, `esphome_data_publisher.cpp` and the rest sit side by side with `__init__.py`.

## Extending the component

To add a setting:

1. Add it to `CONFIG_SCHEMA` in `ESPHOME/components/everblu_meter/__init__.py`.
2. Add a setter to `everblu_meter.h`.
3. Call the setter from `to_code()`.
4. Pass it on to the shared code through the adapter interface.

Then regenerate `ESPHOME-release/` with the prepare script and add the setting to the [configuration reference](../README.md#configuration-reference).

## Code style and formatting

Moved here from the ESPHome README.

The C++ sources of this ESPHome component follow **ESPHome's own coding standards** so the
code matches what ships in ESPHome core and stays compatible with the upstream review bar.

- **Formatter:** [`clang-format`](https://clang.llvm.org/docs/ClangFormat.html), configured with a
  verbatim copy of ESPHome's upstream style.
- **Style file:** [`components/everblu_meter/.clang-format`](../components/everblu_meter/.clang-format)
  - copied from [esphome/esphome `.clang-format`](https://github.com/esphome/esphome/blob/dev/.clang-format).
  It is placed in the component directory (not the repo root) so it applies **only** to the
  ESPHome component; the portable library under [`src/`](../../src) keeps its own house style.
- **Naming / `this->` / `final` conventions** follow ESPHome's
  [code standards](https://developers.esphome.io/contributing/code/) and
  [`.clang-tidy`](https://github.com/esphome/esphome/blob/dev/.clang-tidy)
  (private/protected members use a trailing `_`, `lower_case` methods, leaf classes marked `final`).

### Running the formatter

The component clang-format style is wired into pre-commit (below), so it runs automatically on
commit. To run it manually, use the helper scripts (they auto-install the latest `clang-format`
if it is missing):

```powershell
# Windows / PowerShell
./ESPHOME/format-component.ps1          # check only (non-zero exit if changes needed)
./ESPHOME/format-component.ps1 -Fix     # reformat in place
```

```bash
# Linux / macOS
ESPHOME/format-component.sh             # check only
ESPHOME/format-component.sh --fix       # reformat in place
```

Or invoke `clang-format` directly (it auto-discovers the component `.clang-format`):

```bash
clang-format -style=file -i ESPHOME/components/everblu_meter/everblu_meter.{cpp,h}
```

### Linting and pre-commit

Repo-wide linting mirrors ESPHome's toolchain and runs through [pre-commit](https://pre-commit.com):

| Tool | Scope | Config |
| --- | --- | --- |
| **ruff** (lint + format) | all Python | [`ruff.toml`](../../ruff.toml) (mirrors ESPHome) |
| **yamllint** | all YAML | [`.yamllint`](../../.yamllint) |
| **clang-format** | ESPHome component C++ | [`.clang-format`](../components/everblu_meter/.clang-format) |
| trailing-whitespace, end-of-file, check-yaml, … | repo hygiene | [`.pre-commit-config.yaml`](../../.pre-commit-config.yaml) |

All tools install **unpinned** (latest), so there are no versions to maintain.

```bash
pip install pre-commit
pre-commit install          # run automatically on every commit
pre-commit run --all-files  # run across the whole repo now
```

On pull requests, the **[pre-commit.ci](https://pre-commit.ci)** app (if enabled for the repo,
via the `ci:` block in [`.pre-commit-config.yaml`](../../.pre-commit-config.yaml)) runs these hooks
and can auto-fix them. They are advisory, not a hard merge gate.

> Note: ESPHome also enforces `clang-tidy` upstream, but that requires a full ESPHome/PlatformIO
> build environment (a compilation database with the ESPHome headers), so it is not wired into this
> repository's lightweight CI. The [`.clang-tidy`](https://github.com/esphome/esphome/blob/dev/.clang-tidy)
> rules are linked above for reference.

### The example and package checks

CI runs `esphome config` on every example in `ESPHOME/`, every file in `ESPHOME/packages/` and the YAML a beginner ends up with by following [Get started with ESPHome](../../docs/getting-started/esphome.md). `.ci/esphome/prepare_examples.py` writes those configs into `.ci/esphome/examples/`: it builds the Device Builder's own starting YAML with ESPHome's wizard, makes the one-word change the page asks for and adds the YAML blocks marked `<!-- ci: packages -->` and `<!-- ci: extend -->` on that page. To check them locally:

```bash
python .ci/esphome/prepare_examples.py
for config in .ci/esphome/examples/example-*.yaml; do esphome config "$config"; done
```

A new file in `ESPHOME/packages/` must be added to `BOARDS` or `METERS` in the script, or it stops with an error. The script also stops if the page no longer tells readers to make the one-word change it applies, or if a wiring diagram on the page does not match the pins in its board file.

Only the blocks on the Get Started page are checked automatically. The YAML blocks in `ESPHOME/README.md` are checked by hand: add each `!extend` block to a copy of `.ci/esphome/examples/example-get-started-esp32-devkit-water-meter.yaml` and run `esphome config`.
