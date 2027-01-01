// ============================================================================
// EverBlu meter reader: settings for the MQTT build
// ============================================================================
//
// Copy this file to include/private.h, then fill in sections 1 to 4 below.
// Everything after them can stay as it is.
//
// private.h holds your passwords. It is listed in .gitignore, so git never
// uploads it.
//
// Step-by-step guide: docs/getting-started/mqtt.md
// Every setting:      docs/MQTT_FIRMWARE.md

// ============================================================================
// 1. WI-FI
// ============================================================================
// The board only works with 2.4 GHz Wi-Fi.

#define SECRET_WIFI_SSID "xxxx"        // Wi-Fi network name
#define SECRET_WIFI_PASSWORD "xxxxxxx" // Wi-Fi password

// ============================================================================
// 2. MQTT BROKER
// ============================================================================
// In Home Assistant the broker is the Mosquitto broker app. Its address is
// your Home Assistant's IP address (Settings > System > Network).

#define SECRET_MQTT_SERVER "192.168.xxx.xxx" // Broker IP address or host name
#define SECRET_MQTT_USERNAME "xxxxxxxxx"     // Broker login
#define SECRET_MQTT_PASSWORD "xxxxxxxxxxxxxxx"

// If your broker has no login, set both to NULL, without quotation marks:
//   #define SECRET_MQTT_USERNAME NULL
//   #define SECRET_MQTT_PASSWORD NULL

// ============================================================================
// 3. METER
// ============================================================================
//
// Copy the code printed UNDER THE BARCODE on your meter label.
// Keep the dashes and enter the result as a quoted string.
// The 3-digit suffix is optional.
//
// Label format:  YY - SSSSSSS - NNN
//                ^^   ^^^^^^^   ^^^ <- 3-digit suffix (optional; checked at boot, a mismatch logs a warning)
//                |    serial number (leading zeros are allowed)
//                2-digit year
//
// Examples:
//   Label text:  99-1234567-174
//   With suffix:    METER_CODE  "99-1234567-174"
//   Without suffix: METER_CODE  "99-1234567"
//
// Common mistakes:
//   - Removing dashes
//   - Using the date printed further down the label instead of the code
//
#define METER_CODE "xx-xxxxxxx-xxx"

// Meter type
// "water" = water meter (default): readings in litres (L)
// "gas"   = gas meter: readings in cubic metres (m³)
#define METER_TYPE "water"

// ============================================================================
// 4. RADIO PINS
// ============================================================================
// The GPIO numbers that the CC1101's GDO0 and GDO2 pins are wired to.
// The values below suit the Wemos D1 Mini, NodeMCU and Feather HUZZAH.
// ESP32 DevKit: change GDO0 to 4 and GDO2 to 27.
// Wiring diagrams: docs/getting-started/wiring.md

#define GDO0 5 // CC1101 GDO0 (data ready)
#define GDO2 4 // CC1101 GDO2 (FIFO threshold)

// Chip select (CSN) needs no setting: it is GPIO 15 (D8) on ESP8266 boards,
// GPIO 25 on the ESP32 DevKit (the same pin as the ESPHome build) and GPIO 7
// on the ESP32-C3 DevKitM-1.
// ESP32 boards built for v3.7.0 or earlier have CSN on GPIO 5. Move that wire
// to GPIO 25, or keep it and uncomment this line (ESP32 only):
// #define CC1101_CS 5

// GDO2 is required. If you cannot wire it, comment out the GDO2 line above
// and uncomment the line below instead. The firmware will not compile with
// neither. Details: the GDO2 section of docs/HARDWARE.md
// #define DISABLE_GDO2_FIFO_MANAGEMENT

// ============================================================================
// OPTIONAL SETTINGS
// ============================================================================
// The values below work for most people. See docs/MQTT_FIRMWARE.md.

// ----------------------------------------------------------------------------
// Schedule and time (see docs/getting-started/wake-hours.md)
// ----------------------------------------------------------------------------

// NTP server for time synchronisation
#define SECRET_NTP_SERVER "pool.ntp.org"

// Time zone offset in minutes relative to UTC. Fixed: it does not follow
// summer time. Examples: 0 = UTC, 60 = UTC+1, -300 = UTC-5
#define TIMEZONE_OFFSET_MINUTES 0

// Reading schedule
// Supported values:
//   "Monday-Friday"
//   "Monday-Saturday"
//   "Monday-Sunday"
//   "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
// Invalid or missing values fall back to "Monday-Friday".
#define DEFAULT_READING_SCHEDULE "Monday-Friday"

// Default daily read time (UTC)
#define DEFAULT_READING_HOUR_UTC 10
#define DEFAULT_READING_MINUTE_UTC 0

// Automatically align reading time to meter wake window
// 1 = enabled (recommended)
// 0 = disabled
#define AUTO_ALIGN_READING_TIME 1

// Alignment strategy when auto-alignment is enabled
// 0 = align to the start of the wake window
// 1 = align to the middle of the wake window
// If this line is removed, the firmware uses 1. The ESPHome build also
// defaults to the middle (auto_align_midpoint: true).
#define AUTO_ALIGN_USE_MIDPOINT 0

// Disable automatic scheduled readings entirely.
// 0 = scheduled readings enabled (default)
// 1 = disabled (manual reads via the request-read command/button still work)
#define DISABLE_SCHEDULED_READINGS 0

// ----------------------------------------------------------------------------
// MQTT and Home Assistant
// ----------------------------------------------------------------------------

// MQTT client identifier. The meter serial is appended automatically, so
// METER_CODE "99-1234567-174" gives the client ID "everbluMeters-1234567".
// Several devices can then share one broker. Do not add the serial yourself.
#define SECRET_MQTT_CLIENT_ID "everbluMeters"

// Home Assistant MQTT discovery publishing
// 1 (default): publish discovery topics under homeassistant/... so the
//              entities appear in Home Assistant on their own
// 0:           raw MQTT topics only
#define ENABLE_HA_DISCOVERY 1

// Enable the manual read-only wake profile, raw flow, FDR and frame 1 commands.
// No optional requests are sent at boot or on the reading schedule.
// Costs about 1.2 KB of RAM on an ESP8266.
// Wrapped in #ifndef so CI can build it with -DENABLE_OPTIONAL_READS=1.
#ifndef ENABLE_OPTIONAL_READS
#define ENABLE_OPTIONAL_READS 0
#endif

// Meter number prefix in entity IDs
// 1 (default): include the meter serial (e.g. "123456_everblu_meter_value").
//              Use this for several meters on one broker.
// 0:           omit it (e.g. "everblu_meter_value"). Single meter only.
// See docs/METER_PREFIX_CONFIGURATION.md
#define ENABLE_METER_PREFIX_IN_ENTITY_IDS 1

// ----------------------------------------------------------------------------
// Gas meters only
// ----------------------------------------------------------------------------
//
// Leave this commented out: the firmware then reads the meter's pulse value
// (litres per pulse) from each reading and publishes m³ from it.
//
// Set it only to override the meter, for example if the published volume is
// out by a factor of ten. The volume in m³ is then the meter's index divided
// by this number:
//   - 100: 10 L per pulse (0.01 m³)
//   - 1000: 1 L per pulse (0.001 m³)
// A warning is logged once if it differs from the meter's pulse value.
// See docs/GAS_METER_CONFIGURATION.md
//
// #define GAS_VOLUME_DIVISOR 100

// ============================================================================
// ADVANCED SETTINGS
// ============================================================================
// Change these only if a guide or an issue tells you to.

// ----------------------------------------------------------------------------
// Frequency (see docs/getting-started/frequency.md)
// ----------------------------------------------------------------------------

// Base frequency (MHz). Defaults to 433.82 MHz if not defined.
//
// Most users should leave this alone: the radio corrects small errors by
// itself on every read. A saved offset from a scan handles larger ones.
// A saved offset is added on top of this value, so never copy the Tuned
// Frequency into it while an offset is saved. Clear the offset at the same
// time (Reset Frequency Offset button, or on ESP8266 CLEAR_EEPROM_ON_BOOT below).
// #define FREQUENCY                 433.820000

// Clear the saved frequency offset on the next boot (ESP8266 only; on ESP32
// use the Reset Frequency Offset button instead)
//
// Set to 1 for a single boot if you:
//   - Replace the CC1101 module
//   - Move to a different meter
//   - Change FREQUENCY
//
// After one boot, set back to 0 so new offsets are kept.
#define CLEAR_EEPROM_ON_BOOT 0

// Deep frequency scan at boot when no offset is saved
// 0: no scan (default; the firmware also uses 0 if this line is removed)
// 1: run a Deep scan before connecting to MQTT. It takes several minutes.
#define AUTO_SCAN_ENABLED 0

// Automatic frequency scan after repeated read failures
// 0: never (manual scans only). The firmware also uses 0 if the line is removed.
// 1: run one scan when a read has failed MAX_RETRIES times, to recover from
//    frequency drift. Re-armed by the next successful read or scheduled reading.
// The ESPHome build turns this on by default (auto_scan_on_failure: true).
#define AUTO_SCAN_ON_FAILURE_ENABLED 0

// ----------------------------------------------------------------------------
// Radio
// ----------------------------------------------------------------------------

// Radio protocol debug output
// 1 = enable verbose CC1101 / RADIAN logging and hex dumps
// 0 = disable (default)
// Wrapped in #ifndef so the native_cc1101_debug tests can set it to 1.
#ifndef DEBUG_CC1101
#define DEBUG_CC1101 0
#endif

// Front-end RX input attenuation (dB)
// Use this only if the device has to sit very close to the meter (under 0.5 m)
// and every frame fails CRC despite a very strong signal (RSSI above -50 dBm).
// Values: 0 (default, no attenuation), 6, 12, 18
// At normal distance (RSSI -60 to -85 dBm) keep this at 0.
#define RX_ATTENUATION_DB 0

// Wake-up burst length (ms) sent before each request
// Values: 2000 (default), 2500, 3000
// Leave at 2000 unless the meter never answers. A longer burst gives a meter that is
// slow to wake more time; it also keeps the radio busy for longer on each read.
#define WAKEUP_DURATION_MS 2000

// Stop bits sent between the bytes of the request
// Values: 3 (default), 2
// Leave at 3 unless the meter never answers. Only the request changes; reading the
// meter's reply is unaffected.
#define TX_STOP_BITS 3

// ----------------------------------------------------------------------------
// Retries
// ----------------------------------------------------------------------------

// Read attempts (5 seconds apart) before the 1-hour cooldown
// Default: 5
#define MAX_RETRIES 5

// Has no effect: adaptive FREQEST tracking is turned off (#179).
// Kept so existing private.h files still build.
#define ADAPTIVE_THRESHOLD 1

// ----------------------------------------------------------------------------
// Network and debugging
// ----------------------------------------------------------------------------

// Force 802.11g Wi-Fi
// 1 = enable 11g mode
// 0 = use default PHY selection
#define ENABLE_WIFI_PHY_MODE_11G 0

// Verbose MQTT output on serial
// 1 = enable
// 0 = disable (default)
#define ENABLE_MQTT_DEBUGGING 0

// Wi-Fi serial monitor: the log over Telnet on port 23 (telnet <device-ip> 23)
// WARNING: this exposes all serial output (including credentials and internal
// state) to any device on your local network. Only enable it for debugging.
// It can also make meter reads fail. See docs/WIFI_SERIAL_MONITOR.md
//
// 0 (default): disabled
// 1:           enabled
//
// Wrapped in #ifndef so a build can override it with -DWIFI_SERIAL_MONITOR_ENABLED=1
// without a macro redefinition. CI uses that to compile the monitor on both paths.
#ifndef WIFI_SERIAL_MONITOR_ENABLED
#define WIFI_SERIAL_MONITOR_ENABLED 0
#endif
#if WIFI_SERIAL_MONITOR_ENABLED
#warning "WiFi serial monitor is ENABLED: meter readings may fail due to timing/compensation limits on the ESP"
#endif
