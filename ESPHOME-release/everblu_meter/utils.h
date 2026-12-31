/**
 * @file utils.h
 * @brief Utility functions for RADIAN protocol and debugging
 *
 * IMPORTANT LICENSING NOTICE:
 * The RADIAN protocol implementation (radian_trx SW) shall not be distributed
 * nor used for commercial products. It is exposed only to demonstrate CC1101
 * capability to read water meter indexes. There is no warranty on radian_trx SW.
 */

#pragma once

#include <Arduino.h>
#include "crc_kermit.h"
#include "radian_request.h"

/**
 * @brief Display buffer contents in hexadecimal format (multi-line)
 * @param buffer Pointer to data buffer
 * @param len Length of buffer in bytes
 */
void show_in_hex(const uint8_t *buffer, size_t len);

/**
 * @brief Display buffer contents as hexadecimal array notation
 * @param buffer Pointer to data buffer
 * @param len Length of buffer in bytes
 */
void show_in_hex_array(const uint8_t *buffer, size_t len);

/**
 * @brief Display buffer contents in hexadecimal format (single line)
 * @param buffer Pointer to data buffer
 * @param len Length of buffer in bytes
 */
void show_in_hex_one_line(const uint8_t *buffer, size_t len);

/**
 * @brief Display buffer contents in hexadecimal format for GET requests
 * @param buffer Pointer to data buffer
 * @param len Length of buffer in bytes
 */
void show_in_hex_one_line_GET(const uint8_t *buffer, size_t len);

/**
 * @brief Display buffer contents in binary format
 * @param buffer Pointer to data buffer
 * @param len Length of buffer in bytes
 */
void show_in_bin(const uint8_t *buffer, size_t len);

/**
 * @brief Conditional debug output with printf-style formatting
 * @param l_flag Boolean flag controlling whether to print (true = print)
 * @param fmt Format string (printf-style)
 * @param ... Variable arguments for format string
 */
void echo_debug(bool l_flag, const char *fmt, ...);

/**
 * @brief When true, echo_debug() output is suppressed.
 *
 * Used to silence the verbose per-attempt radio/meter read sequence logging
 * during frequency scans, where dozens of read attempts would otherwise flood
 * the log with irrelevant detail. High-level scan progress messages use LOG_*
 * directly and are unaffected.
 */
extern bool g_echo_debug_quiet;

/**
 * @brief RAII helper that suppresses echo_debug() output for the current scope.
 *
 * Restores the previous quiet state on destruction so nested uses are safe.
 */
struct EchoDebugQuietGuard
{
	bool previous;
	EchoDebugQuietGuard() : previous(g_echo_debug_quiet) { g_echo_debug_quiet = true; }
	~EchoDebugQuietGuard() { g_echo_debug_quiet = previous; }

	// Non-copyable / non-movable: copying would run the restore logic in more
	// than one destructor and could leave g_echo_debug_quiet in the wrong state.
	EchoDebugQuietGuard(const EchoDebugQuietGuard &) = delete;
	EchoDebugQuietGuard &operator=(const EchoDebugQuietGuard &) = delete;
};

/**
 * @brief Print current timestamp for debugging
 */
void print_time(void);

/**
 * @brief Initialize CRC lookup table for Kermit CRC-16
 *
 * Must be called before using crc_kermit(). Initializes internal
 * lookup table for efficient CRC calculation.
 *
 * @note This function is implemented as static inline in utils.cpp
 * and is automatically called when needed. No need to call explicitly.
 */
// Note: init_crc_tab() is now static inline in utils.cpp

/**
 * @brief Encode buffer using RADIAN 1:3 encoding scheme
 *
 * Encodes input buffer using proprietary 1:3 encoding required by
 * RADIAN protocol. Output buffer must be at least 3x input buffer size.
 *
 * @param inputBuffer Pointer to input data buffer
 * @param inputBufferLen Length of input buffer in bytes
 * @param outputBuffer Pointer to output buffer (must be >= inputBufferLen * 3)
 * @param stopBits Stop bits sent between bytes: 3 (default, what every release
 *        has sent) or 2
 * @return Length of encoded output in bytes
 */
int encode2serial_1_3(uint8_t *inputBuffer, int inputBufferLen, uint8_t *outputBuffer, uint8_t stopBits = 3);

/**
 * @brief Create RADIAN protocol master request frame
 *
 * Constructs a complete RADIAN protocol request frame to query a water meter.
 * Frame includes meter identification (year + serial) and proper encoding/CRC.
 *
 * @param outputBuffer Pointer to output buffer for request frame (must be sufficiently large)
 * @param year Last 2 digits of meter manufacturing year (e.g., 15 for 2015)
 * @param serial Meter serial number (32-bit value)
 * @param stopBits Stop bits sent between bytes: 3 (default) or 2
 * @return Length of generated request frame in bytes: 39 with 3 stop bits, 36 with 2
 */
int Make_Radian_Master_req(uint8_t *outputBuffer, uint8_t year, uint32_t serial, uint8_t stopBits = 3);

/**
 * @brief Build the line-coded frame for a read request (radian_request.h)
 *
 * The sync pattern, then the frame from radian_build_request() line-coded with
 * @p stopBits stop bits, as Make_Radian_Master_req() does for 0x40, which is
 * this with RadianRequest::Read40.
 *
 * @param outputBuffer At least 64 bytes: a 30-byte request with 3 stop bits takes 55
 * @return Length in bytes, or 0 for an unknown request
 */
int Make_Radian_Request(uint8_t *outputBuffer, RadianRequest request, uint8_t year, uint32_t serial, uint8_t stopBits = 3);
/**
 * @brief Convert 433 MHz meter RSSI to percentage
 *
 * Converts CC1101 RSSI measurement (in dBm) to 0-100% scale.
 * Uses wider range (-120 to -40 dBm) appropriate for sub-GHz band.
 *
 * @param rssi_dbm Meter RSSI in dBm (typically -120 to -40)
 * @return Signal strength as percentage (0-100)
 */
int calculateMeterdBmToPercentage(int rssi_dbm);

/**
 * @brief Convert LQI to percentage
 *
 * Converts CC1101 Link Quality Indicator (0-127) to 0-100% scale.
 * The CC1101 LQI is an accumulated demodulation-error metric where a lower
 * value means a better link, so the mapping is inverted (LQI 0 -> 100%).
 *
 * @param lqi Link Quality Indicator (0-127, lower is better; CRC_OK bit masked)
 * @return Link quality as percentage (0-100, higher is better)
 */
int calculateLQIToPercentage(int lqi);

/**
 * @brief Validate reading schedule string
 *
 * @param schedule Schedule string to validate
 * @return true if schedule is one of: presets ("Monday-Friday", "Monday-Saturday", "Monday-Sunday")
 *         or a specific day ("Monday" through "Sunday")
 */
bool isValidReadingSchedule(const char *schedule);

/**
 * @brief How the meter's index becomes the published volume
 *
 * Published volume = index * multiplier / divisor, in litres for water and m³
 * for gas.
 */
struct VolumeScale
{
	uint32_t multiplier;
	uint32_t divisor;
	uint8_t decimals;		  // decimal places to publish (3 for gas, as before)
	uint32_t meterGasDivisor; // gas: divisor the meter's pulse value implies, 0 when unknown
};

/**
 * @brief Work out the volume scale of a reading
 *
 * Water: litres = index x the pulse weight (byte 46). Gas: a configured divisor
 * above 0 is used as an override; otherwise m³ = index x the pulse weight / 1000.
 * When the frame has no pulse value, or one the protocol does not define, the
 * reading is not scaled: 1 L per pulse for water and a divisor of 100 for gas,
 * as before #196 (Protocol refactor: semantic fixes).
 *
 * @param meter_data Reading (its pulse value is used when present)
 * @param isMeterGas true for a gas meter
 * @param configuredGasDivisor Gas divisor from the configuration, 0 when not set
 */
VolumeScale volumeScaleFor(const struct tmeter_data *meter_data, bool isMeterGas, int configuredGasDivisor);

/**
 * @brief true when a configured gas divisor differs from the meter's pulse value
 */
bool gasDivisorOverridesMeter(const VolumeScale &scale, bool isMeterGas, int configuredGasDivisor);

/**
 * @brief The published volume of a reading as text (litres or m³)
 */
void formatVolume(char *buffer, size_t size, const struct tmeter_data *meter_data, const VolumeScale &scale);

/**
 * @brief A count of pulses as text in the volume's units (litres or m³)
 */
void formatPulses(char *buffer, size_t size, uint32_t pulses, const VolumeScale &scale);

/**
 * @brief Print meter data summary to serial console
 *
 * Prints a formatted MQTT-style summary of meter data including:
 * - Volume (L for water, m³ for gas)
 * - Battery life, counter, RSSI, LQI with percentages
 * - Time window information
 *
 * @param meter_data Meter data structure
 * @param isMeterGas true if gas meter, false if water meter
 * @param volumeDivisor Configured gas volume divisor, 0 to use the meter's pulse value (ignored for water meters)
 */
void printMeterDataSummary(const struct tmeter_data *meter_data, bool isMeterGas, int volumeDivisor);
