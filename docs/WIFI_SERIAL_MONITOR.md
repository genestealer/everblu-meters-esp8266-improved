# WiFi Serial Monitor

## Overview

This project includes a WiFi-based serial monitor for the standalone MQTT firmware. It mirrors `Serial` output over WiFi via a TCP server, so you can monitor your device remotely without a USB connection. Every line from the firmware's logging macros reaches it, including frequency scans, the history printout, the schedule, storage and NTP messages, whichever file they are in. `main.cpp`, `meter_reader.cpp`, `utils.cpp` and `cc1101.cpp` include `wifi_serial.h`, so their direct `Serial` output is mirrored too. Libraries print to USB serial only: for example the MQTT client's own debug messages do not reach the monitor.

## Features

- **Non-blocking connection handling**: The server loop does not interfere with the main application loop
  - **Note**: Write operations to the WiFi client may block if the TCP buffer is full or connection is slow
- **Automatic fallback**: Works seamlessly whether WiFi is connected or not
- **USB Serial preserved**: All USB Serial output continues to work normally
- **Single client support**: One WiFi client at a time (new clients replace existing ones)
- **Standard Telnet port**: Uses port 23 by default (configurable)
- **Security note**: The TCP server is unauthenticated and unencrypted. Any device on your local network can connect and view serial output, which may include WiFi/MQTT credentials and internal system states

## Configuration

The WiFi serial monitor must be explicitly enabled for security reasons (disabled by default).

### Enabling the Feature

To enable the WiFi serial monitor, set `WIFI_SERIAL_MONITOR_ENABLED` in `include/private.h`:

```cpp
#define WIFI_SERIAL_MONITOR_ENABLED 1  // Enable WiFi serial monitor
```

The TCP port can be customized by defining `WIFI_SERIAL_PORT` before including `wifi_serial.h`:

```cpp
#define WIFI_SERIAL_PORT 23  // Default: 23 (Telnet)
#include "wifi_serial.h"
```

### Security Considerations

**IMPORTANT**: The WiFi serial monitor is **disabled by default** for security reasons:

- **Unauthenticated Access**: Any device on your local network can connect without a password
- **Unencrypted**: The mirrored output is sent in plain text over the network
- **Sensitive Data Exposure**: Serial output may contain WiFi credentials, MQTT credentials, or internal system states
- **Network Overhead**: Streaming serial output over WiFi adds overhead to the device

Only enable this feature:

- For initial debugging and setup
- On trusted local networks
- When actively monitoring/troubleshooting
- Disable it again once setup is complete

### Performance Impact

`WIFI_SERIAL_MONITOR_ENABLED` is a compile-time switch. When it is `0` the TCP server, the
8 KB transmit ring buffer and the 1 KB `printf` scratch buffer are not compiled in at all,
and `Serial` is left pointing at the hardware UART rather than being remapped through the
mirror.

With `WIFI_SERIAL_MONITOR_ENABLED 0` (default):

- No WiFi serial server created
- No network overhead
- No static memory cost: the whole subsystem is compiled out
- Slightly improved device responsiveness

With `WIFI_SERIAL_MONITOR_ENABLED 1`:

- WiFi serial server running at all times
- Continuous network output streaming
- 8904 bytes of extra static RAM on ESP8266 (transmit ring buffer, `printf` buffer,
  `WiFiServer`/`WiFiClient` objects and the associated strings), which is 10.9 percentage
  points of the 81920-byte budget: 58.6% used with the monitor off, 69.5% with it on
  (measured on `env:huzzah`)
- Slight impact on main application loop (non-blocking, but write operations may block)

The ring buffer size can be tuned by defining `WIFI_SERIAL_TX_BUF_SIZE` (must be a power of
two) if the default 8192 bytes is more headroom than you need.

## Usage

### Connecting to WiFi Serial Monitor

Once your device is connected to WiFi and running, you can connect using any Telnet client:

**Windows (Command Prompt or PowerShell):**

```
telnet <device-ip> 23
```

**Linux/macOS:**

```
telnet <device-ip> 23
```

**PlatformIO Monitor (automatic):**

For OTA environments (`*-ota`), the `monitor_port` is already configured in `platformio.ini`:

```
pio run --target monitor --environment huzzah-ota
```

PlatformIO will automatically connect to the TCP socket instead of USB Serial.

### Example Connection

If your device IP is `192.168.2.21`:

```
telnet 192.168.2.21 23
```

You'll see:

```
=== WiFi Serial Monitor Connected ===
[followed by the mirrored Serial output]
```

## Implementation Details

### Files

- **`src/core/wifi_serial.h`**: Header file with function declarations
- **`src/core/wifi_serial.cpp`**: Implementation of the WiFi serial server

### Integration Points

1. **Initialization**: `wifiSerialBegin()` is called in `onConnectionEstablished()` after WiFi and OTA setup
2. **Main Loop**: `wifiSerialLoop()` is called in `loop()` to handle client connections (non-blocking)
3. **Output Functions**:
   - `wifiSerialPrint(const char* str)`
   - `wifiSerialPrintln(const char* str)`
   - `wifiSerialPrintf(const char* format, ...)`
4. **Logging**: the MQTT-mode `LOG_*`, `TS_PRINTLN`/`TS_PRINTF` and `EVB_PRINTLN`/`EVB_PRINTF` macros in `src/core/logging.h` write to `everblu_log_stream()` in `src/core/utils.cpp`. When the monitor is enabled that is `WiFiSerial`, which copies each line to USB serial as well. Otherwise it is the hardware UART.

### Behavior

- **Before WiFi connects**: All output goes to USB Serial only
- **After WiFi connects**: TCP server starts and output goes to both USB Serial and any connected WiFi client
- **Client connects**: Existing client (if any) is disconnected, new client is accepted
- **Client disconnects**: Detected automatically, server continues to accept new connections
- **WiFi disconnects**: Server stops accepting connections, falls back to USB Serial only

## Troubleshooting

### Cannot connect to telnet

1. Verify device is connected to WiFi (check USB Serial output for IP address)
2. Ensure firewall allows telnet connections on port 23
3. Check that the IP address in `platformio.ini` matches your device's actual IP

### Output not appearing in telnet

1. Verify you're connected (you should see the welcome message)
2. Check that the application is actually printing to Serial
3. Try reconnecting (disconnect and connect again)

### USB Serial stops working

This should not happen - USB Serial output is always preserved. If you experience issues:

1. Check USB cable and connection
2. Verify correct baud rate (115200)
3. Try resetting the device

## Technical Notes

- **TCP No-Delay**: Nagle algorithm is disabled for lower latency
- **Buffer Management**: Output goes into an 8 KB ring buffer (`WIFI_SERIAL_TX_BUF_SIZE`) that `wifiSerialLoop()` sends to the client, so printing does not wait for the network. If the buffer fills, further output is dropped until there is room
- **Memory Impact**: See [Performance Impact](#performance-impact)
- **Performance**: Connection handling is non-blocking and designed to minimise impact on the main application loop; however, the send in `wifiSerialLoop()` may block when TCP buffers are full or the connection is slow (see note above)
