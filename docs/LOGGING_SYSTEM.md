# Logging System

## Overview

The firmware implements a unified logging system that works consistently across both MQTT standalone mode and ESPHome integration mode. This ensures logs are visible whether connected via USB serial or WiFi: in ESPHome every log reaches the network log; in MQTT mode logs go to USB serial and some of them also to the WiFi serial monitor (see below).

## Architecture

### Cross-Platform Logging Macros (`src/core/logging.h`)

```cpp
LOG_D(tag, format, ...)  // Debug level
LOG_I(tag, format, ...)  // Info level  
LOG_W(tag, format, ...)  // Warning level
LOG_E(tag, format, ...)  // Error level
```

### Mode-Specific Routing

**ESPHome Mode** (`USE_ESPHOME` defined):

- Routes to `ESP_LOGD()`, `ESP_LOGI()`, `ESP_LOGW()`, `ESP_LOGE()`
- Logs captured by ESPHome logger infrastructure
- **Visible over WiFi** in ESPHome web interface and Home Assistant
- Also visible via USB serial

**MQTT Standalone Mode** (`USE_ESPHOME` not defined):

- Routes to `Serial.printf()` with consistent formatting: `[Level][Tag] message`
- Visible on the USB serial connection. Output from `main.cpp`, `meter_reader.cpp`, `utils.cpp` and `cc1101.cpp` also reaches the [WiFi serial monitor](WIFI_SERIAL_MONITOR.md) when it is on; the other services (for example frequency scans and the history printout) print to USB serial only
- Little overhead, but still best kept out of time-critical loops

## Usage Examples

```cpp
#include "core/logging.h"

// Info level log
LOG_I("MeterReader", "Starting meter read sequence");

// With formatting
LOG_I("MeterReader", "Read attempt %d/%d", retryCount, maxRetries);

// Warning
LOG_W("CC1101", "Signal quality low: %d%%", signalPercent);

// Error
LOG_E("Storage", "Failed to save offset: %f MHz", offset);
```

## File-by-File Implementation Status

### ✅ Using Unified Logging

- **`src/core/utils.cpp`** - `printMeterDataSummary()`, signal quality functions
- **`src/services/meter_reader.cpp`** - All orchestration and status messages
- **`src/services/meter_history.cpp`** - Historical data printing
- **`src/services/frequency_manager.cpp`** - Frequency scans and the saved offset

### Radio driver

- **`src/core/cc1101.cpp`** - RF protocol implementation
  - Some warnings and errors use `LOG_W` / `LOG_E`; others go through `echo_debug()`
  - Most other output uses `echo_debug()` from `src/core/utils.cpp`. About half of those lines always print; the verbose ones (hex dumps, timing) print only when `DEBUG_CC1101` (MQTT) or `debug_cc1101` (ESPHome) is on
  - In the ESPHome build `echo_debug()` passes its text to `LOG_I`, so it reaches the network log too. In the MQTT build it writes to `Serial`

### MQTT Mode Only

- **`src/main.cpp`** - Uses `TS_PRINTF()` / `TS_PRINTLN()` from `src/core/logging.h`, which add a timestamp and write to `Serial`
  - Only runs in MQTT mode (never compiled for ESPHome)

## Why This Matters

### Problem: WiFi Logs Were Invisible

**Before:**

```
// USB connection
[15:21:43][METER] Starting meter read...
[15:21:43]=== METER DATA ===
[15:21:43][METER DATA] Volume (L): 740658
...

// WiFi connection
[15:21:43][D][button:022]: 'Read Meter Now' Pressed.
[15:21:43][I][everblu_meter:259]: Manual read requested via button
// ❌ All meter data logs missing!

```

**After:**

```
// USB and WiFi both show:
[15:21:43][D][button:022]: 'Read Meter Now' Pressed.
[15:21:43][I][everblu_meter:259]: Manual read requested via button
[15:21:43][I][MeterReader] Starting meter read...
[15:21:43][I][METER] === METER DATA ===
[15:21:43][I][METER] Volume (L): 740658
...
```

### Technical Details

**Direct Serial.print():**

- Writes directly to UART hardware buffer

- Not captured by ESPHome logger
- Only visible if physically connected via USB (ESPHome build)
- Little overhead, but still best kept out of time-critical loops

**ESPHome Logger (ESP_LOG* macros):**

- Buffered, networked logging system
- Transmitted over WiFi to Home Assistant/web interface
- Can block for 10-3000ms during network transmission
- Perfect for status updates, unsuitable for RF timing

## Performance Characteristics

| Operation Type | Direct Serial | ESPHome Logger | Recommendation |
|----------------|---------------|----------------|----------------|
| Status updates | ✓ Fast | ✓ Acceptable | Use LOG_* |
| Meter summaries | ✓ Fast | ✓ Acceptable | Use LOG_* |
| Historical data | ✓ Fast | ✓ Acceptable | Use LOG_* |
| Inside a timed radio or SPI loop | Avoid | Avoid | Log before or after the timed part |

## Migration Guide

### When to Convert

✅ **Convert to LOG_* macros:**

- Status messages
- Configuration info
- Success/failure notifications  
- User-facing summaries
- Debugging info (non-critical)

❌ **Do not log inside:**

- Time-critical loops
- RF transmission/reception
- SPI communication
- Interrupt handlers
- Sub-millisecond timing requirements

### Conversion Example

```cpp
// Before
Serial.printf("[MeterReader] Read attempt %d/%d\n", retry, maxRetries);

// After

LOG_I("MeterReader", "Read attempt %d/%d", retry, maxRetries);
```

**Note:** Remove `\n` from format strings - the macros add it automatically.

## Build Impact

**Memory Usage:**

- Minimal - macros compile to appropriate backend
- Little runtime overhead in MQTT mode (`Serial`, plus a copy into the WiFi serial monitor's ring buffer when it is on)
- Slight overhead in ESPHome mode (logger buffer)

**Firmware Size:**

- Same for MQTT mode (compiles to same Serial.printf)
- +~2KB for ESPHome mode (logger infrastructure)

## Troubleshooting

### Logs Still Missing Over WiFi

1. Verify ESPHome logger level in YAML:

```yaml
logger:
  level: DEBUG  # or INFO, VERBOSE, etc.

```

1. Check component is using LOG_* macros:

```bash

grep -r "Serial.print" src/services/  # Should be minimal
grep -r "LOG_I" src/services/         # Should find many
```

1. Ensure `logging.h` is included:

```cpp
#include "core/logging.h"
```

### Logs Appearing Twice

If you see duplicate logs, check for mixed usage:

```cpp
// Wrong - will duplicate
Serial.println("Starting read");
LOG_I("Tag", "Starting read");

// Correct - choose one
LOG_I("Tag", "Starting read");
```

## Future Improvements

- [ ] Add log level configuration via MQTT/ESPHome
- [ ] Implement log buffering for RF-critical sections
- [ ] Add optional timestamp prefixes
- [ ] Convert remaining non-critical Serial.print() calls

## References

- ESPHome Logger: <https://esphome.io/components/logger.html>
- Arduino Serial: <https://www.arduino.cc/reference/en/language/functions/communication/serial/>
