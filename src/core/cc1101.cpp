/*  CC1101 radio interface for Itron EverBlu Cyble Enhanced water meters */
/*  Implements RADIAN protocol communication over 433 MHz RF */

#include "utils.h"  // Utility functions
#include "cc1101.h" // CC1101 interface
#include "meter_code_parser.h"
#include "radian_parser.h"
#include "radian_send_guard.h" // Read-only allow-list for every transmitted frame
#include "radian_decoder.h" // Shared platform-neutral 4-bit-per-bit decoder
#include "logging.h" // Cross-platform logging
#include "version.h" // EVERBLU_FW_VERSION, reported by the diagnostic report
#include <Arduino.h> // Arduino core
#if !defined(USE_ESPHOME)
#if defined(__has_include)
#if __has_include("private.h")
#include "private.h" // Standalone firmware configuration (optional)
#endif
#else
/* No __has_include support; skip optional private.h */
#endif
#endif
#include "wifi_serial.h" // Optional WiFi serial mirroring
#if !defined(USE_ESPHOME)
#include <SPI.h> // Include the SPI library for SPI communication (not needed for ESPHome)
#endif
#ifdef USE_ESPHOME
#include "esphome/components/spi/spi.h" // ESPHome SPI device interface
#endif
#if defined(ESP32)
#include <esp_task_wdt.h>
#endif

// Cross-platform watchdog feed helper
static inline void FEED_WDT()
{
#if defined(ESP8266)
  ESP.wdtFeed();
  yield(); // Yield to keep the SDK/WiFi task serviced during long radio operations
#elif defined(ESP32)
  esp_task_wdt_reset();
  yield();
#else
  (void)0;
#endif
}

uint8_t RF_config_u8 = 0xFF;
uint8_t PA[] = {
    0x60,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};
uint8_t CC1101_status_state = 0;
uint8_t CC1101_status_FIFO_FreeByte = 0;
uint8_t CC1101_status_FIFO_ReadByte = 0;
// Enable detailed CC1101 / RADIAN debug output when set to 1.
// This value may be configured in your `include/private.h` by setting
// `#define DEBUG_CC1101 0` (disable) or `#define DEBUG_CC1101 1` (enable).
// If not defined in private.h, fall back to enabled (1) to preserve
// the previous default behaviour.
#ifndef DEBUG_CC1101
#define DEBUG_CC1101 0
#endif
static const uint8_t debug_out = (uint8_t)(DEBUG_CC1101);

#ifndef TRUE
#define TRUE true
#endif

#ifndef FALSE
#define FALSE false
#endif

// Transmit loop limit: see cc1101_tx_loop_limit(). The 0x40 request is 39 bytes
// with 3 stop bits and 36 with 2; the limit allows for the longer one. A 0x70 or
// 0x6A request (up to 55 bytes) needs about 6 more passes, well within the spare.
#define TX_REQUEST_MAX_BYTES 39
#define TX_LOOP_SPARE_PASSES 81
/*---------------------------[CC1100 - R/W offsets]------------------------------*/
#define WRITE_SINGLE_BYTE 0x00
#define WRITE_BURST 0x40
#define READ_SINGLE_BYTE 0x80
#define READ_BURST 0xC0

/*-------------------------[CC1100 - config register]----------------------------*/
#define IOCFG2 0x00 // GDO2 output pin configuration
#define IOCFG1 0x01 // GDO1 output pin configuration
#define IOCFG0 0x02 // GDO0 output pin configuration

/*-------------------------[CC1100 - Register Values]----------------------------*/
// IOCFG2 - GDO2 Output Pin Configuration
// GDO2's meaning is switched dynamically per phase: TX feeding uses the TX FIFO
// threshold signal (0x02); RADIAN frame reception uses the RX FIFO threshold /
// end-of-packet signal (0x01) so the RX drain loop can skip needless RXBYTES reads.
#define IOCFG2_SERIAL_DATA_OUTPUT 0x0D // GDO2: Serial Data Output (kept for reference, not used)
#define IOCFG2_TX_FIFO_THR 0x02        // GDO2: asserts HIGH when TX FIFO >= threshold; de-asserts LOW when below threshold
#define IOCFG2_RX_FIFO_THR_OR_EOP 0x01 // GDO2: asserts HIGH when RX FIFO >= threshold OR end-of-packet; de-asserts LOW when RX FIFO empty

// IOCFG0 - GDO0 Output Pin Configuration
#define IOCFG0_SYNC_WORD_DETECT 0x06 // Asserts when sync word detected, deasserts at end of packet

// FIFOTHR - RX FIFO and TX FIFO Thresholds
// FIFO_THR=9 (0x49): TX threshold=25 bytes - de-assertion guarantees >=40 free bytes, safely fits both
//                    the 8-byte WUP buffer and the 39-byte interrogation frame with a single GDO2 check.
//                    RX threshold=40 bytes - GDO2 (IOCFG2=0x01) asserts once the RX FIFO holds >=40 bytes,
//                    letting the RX drain loop skip RXBYTES SPI reads until a worthwhile chunk is buffered.
#define FIFOTHR_FIFO_THR_33_32 0x47 // FIFO_THR=7: TX threshold 33 bytes, RX threshold 33 bytes (legacy)
#define FIFOTHR_FIFO_THR_25_40 0x49 // FIFO_THR=9: TX threshold 25 bytes, RX threshold 40 bytes

// RX FIFO threshold in bytes for FIFOTHR_FIFO_THR_25_40 (FIFO_THR=9). The RX drain
// loop uses this to know when the GDO2 fast-path no longer applies: the final tail
// of a frame (< this many bytes) never raises GDO2 under infinite packet length
// (no end-of-packet), so RXBYTES polling must resume to drain it.
#define RX_FIFO_THRESHOLD_BYTES 40

// SYNC1/SYNC0 - Sync Word Configuration
#define SYNC1_PATTERN_55 0x55 // Sync word pattern: 0x55 (01010101)
#define SYNC0_PATTERN_00 0x00 // Sync word pattern: 0x00 (00000000)
#define SYNC0_PATTERN_50 0x50 // Sync word pattern: 0x50 (01010000)
#define SYNC1_PATTERN_FF 0xFF // Sync word pattern: 0xFF (11111111)
#define SYNC0_PATTERN_F0 0xF0 // Sync word pattern: 0xF0 (11110000)

// PKTCTRL1 - Packet Automation Control
#define PKTCTRL1_NO_ADDR_CHECK 0x00 // No address check, no status appended

// PKTCTRL0 - Packet Automation Control
#define PKTCTRL0_FIXED_LENGTH 0x00    // Fixed packet length mode
#define PKTCTRL0_INFINITE_LENGTH 0x02 // Infinite packet length mode

// FSCTRL1 - Frequency Synthesizer Control
#define FSCTRL1_FREQ_IF 0x08 // Intermediate frequency

// MDMCFG4 - Modem Configuration
// RX filter bandwidth = Fxosc / (8 * (4 + CHANBW_M) * 2^CHANBW_E).
// 0x66: CHANBW_E=1, CHANBW_M=2, DRATE_E=6 -> BW = 26000/(8*6*2) = 270.8 kHz.
// The wide 270 kHz filter lets the CC1101's own frequency-offset compensation
// (see FOCCFG, +-BW/4 = +-67.7 kHz) absorb even a badly out-of-spec reference
// crystal (~150 ppm) so the radio locks at the nominal 433.82 MHz carrier
// without any software frequency scanning. The RADIAN signal itself is only
// ~15 kHz wide (2.4 kbps, 5.157 kHz deviation), so the extra bandwidth costs
// ~6.7 dB of noise floor - negligible against the typical >20 dB link margin.
#define MDMCFG4_RX_BW_270KHZ 0x66        // RX filter bandwidth = 270 kHz, 2.4 kbps
#define MDMCFG4_RX_BW_58KHZ 0xF6         // RX filter bandwidth = 58 kHz, 2.4 kbps (legacy narrow)
#define MDMCFG4_RX_BW_58KHZ_9_6KBPS 0xF8 // RX filter bandwidth = 58 kHz, 9.6 kbps (4x oversampling)

// MDMCFG3 - Modem Configuration (Data Rate)
#define MDMCFG3_DRATE_2_4KBPS 0x83 // Data rate: 2.4 kbps (26M*((256+0x83)*2^6)/2^28)

// MDMCFG2 - Modem Configuration (Modulation, Sync)
#define MDMCFG2_2FSK_16_16_SYNC 0x02  // 2-FSK, no Manchester, 16/16 sync word bits
#define MDMCFG2_NO_PREAMBLE_SYNC 0x00 // No preamble/sync transmission

// MDMCFG1 - Modem Configuration (Preamble, Channel Spacing)
#define MDMCFG1_NUM_PREAMBLE_2 0x00 // 2 preamble bytes, channel spacing exponent

// MDMCFG0 - Modem Configuration (Channel Spacing)
#define MDMCFG0_CHANSPC_25KHZ 0x00 // Channel spacing = 25 kHz

// DEVIATN - Modem Deviation Setting
#define DEVIATN_5_157KHZ 0x15 // Deviation = 5.157 kHz

// MCSM1 - Main Radio Control State Machine
#define MCSM1_CCA_ALWAYS_IDLE 0x00 // CCA always, idle on exit
#define MCSM1_CCA_ALWAYS_RX 0x0F   // CCA always, RX on exit

// MCSM0 - Main Radio Control State Machine
#define MCSM0_FS_AUTOCAL_IDLE_TO_RXTX 0x18 // Auto-calibrate from IDLE to RX/TX

// FOCCFG - Frequency Offset Compensation
// 0x1E: FOC enabled, 4K before sync, K/2 after sync, FOC_LIMIT = +-BW/4.
// With the 270 kHz RX bandwidth this gives +-67.7 kHz of automatic carrier
// offset correction (~+-156 ppm at 433 MHz), enough to lock onto the meter at
// the nominal frequency even with a significantly off-spec reference crystal.
#define FOCCFG_FOC_4K_2K 0x1E // FOC enabled, 4K before sync, K/2 after sync, FOC_LIMIT = +-BW/4

// BSCFG - Bit Synchronization Configuration
#define BSCFG_BS_PRE_KI_2 0x1C // Bit sync configuration

// AGCCTRL2 - AGC Control (balanced profile)
// 0x43 = 01 000 011: MAX_DVGA_GAIN=01 (more DVGA headroom), MAX_LNA_GAIN=000, MAGN_TARGET=011 (33 dB)
// Replaces the former 0xC7 (42 dB target, 3 DVGA steps disabled) which locked the receiver near
// maximum gain and caused front-end saturation / CRC failures at close range (< 0.5 m).
// The 9 dB lower target gives the AGC loop headroom to reduce gain for strong near-field signals
// without degrading sensitivity for weak/distant meters.
#define AGCCTRL2_BALANCED 0x43

// AGCCTRL2 values with optional LNA gain reduction (RX_ATTENUATION_DB).
// Each step limits MAX_LNA_GAIN in AGCCTRL2[5:3] while preserving the 33 dB MAGN_TARGET.
// Approximate actual reduction per CC1101 datasheet MAX_LNA_GAIN table:
//   0 dB  -> MAX_LNA_GAIN=000 (no limit)          -> 0x43
//   6 dB  -> MAX_LNA_GAIN=010 (6.1 dB reduction)  -> 0x53
//  12 dB  -> MAX_LNA_GAIN=101 (11.5 dB reduction) -> 0x6B
//  18 dB  -> MAX_LNA_GAIN=111 (17.1 dB reduction) -> 0x7B
#define AGCCTRL2_ATT_0DB  0x43
#define AGCCTRL2_ATT_6DB  0x53
#define AGCCTRL2_ATT_12DB 0x6B
#define AGCCTRL2_ATT_18DB 0x7B

// AGCCTRL1 - AGC Control
#define AGCCTRL1_DEFAULT 0x00 // Default AGC control

// AGCCTRL0 - AGC Control
#define AGCCTRL0_FILTER_16 0xB2 // AGC filter length = 16 samples

// WORCTRL - Wake On Radio Control
#define WORCTRL_WOR_RES_1_8 0xFB // WOR resolution 1/8 seconds

// FREND1 - Front End RX Configuration
#define FREND1_LNA_CURRENT 0xB6 // LNA current setting

// TEST2/TEST1/TEST0 - Test Settings
#define TEST2_RX_LOW_DATA_RATE 0x81 // Various test settings (RX low data rate)
#define TEST1_RX_LOW_DATA_RATE 0x35 // Various test settings (RX low data rate)
#define TEST0_RX_LOW_DATA_RATE 0x09 // Various test settings (RX low data rate)
#define FIFOTHR 0x03                // RX FIFO and TX FIFO thresholds
#define SYNC1 0x04                  // Sync word, high byte
#define SYNC0 0x05                  // Sync word, low byte
#define PKTLEN 0x06                 // Packet length
#define PKTCTRL1 0x07               // Packet automation control
#define PKTCTRL0 0x08               // Packet automation control
#define ADDRR 0x09                  // Device address
#define CHANNR 0x0A                 // Channel number
#define FSCTRL1 0x0B                // Frequency synthesizer control
#define FSCTRL0 0x0C                // Frequency synthesizer control
#define FREQ2 0x0D                  // Frequency control word, high byte
#define FREQ1 0x0E                  // Frequency control word, middle byte
#define FREQ0 0x0F                  // Frequency control word, low byte

#define MDMCFG4 0x10  // Modem configuration
#define MDMCFG3 0x11  // Modem configuration
#define MDMCFG2 0x12  // Modem configuration
#define MDMCFG1 0x13  // Modem configuration
#define MDMCFG0 0x14  // Modem configuration
#define DEVIATN 0x15  // Modem deviation setting
#define MCSM2 0x16    // Main Radio Cntrl State Machine config
#define MCSM1 0x17    // Main Radio Cntrl State Machine config
#define MCSM0 0x18    // Main Radio Cntrl State Machine config
#define FOCCFG 0x19   // Frequency Offset Compensation config
#define BSCFG 0x1A    // Bit Synchronization configuration
#define AGCCTRL2 0x1B // AGC control
#define AGCCTRL1 0x1C // AGC control
#define AGCCTRL0 0x1D // AGC control
#define WOREVT1 0x1E  // High byte Event 0 timeout
#define WOREVT0 0x1F  // Low byte Event 0 timeout

#define WORCTRL 0x20 // Wake On Radio control
#define FREND1 0x21  // Front end RX configuration
#define FREND0 0x22  // Front end TX configuration
#define FSCAL3 0x23  // Frequency synthesizer calibration
#define FSCAL2 0x24  // Frequency synthesizer calibration
#define FSCAL1 0x25  // Frequency synthesizer calibration
#define FSCAL0 0x26  // Frequency synthesizer calibration
#define RCCTRL1 0x27 // RC oscillator configuration
#define RCCTRL0 0x28 // RC oscillator configuration
#define FSTEST 0x29  // Frequency synthesizer cal control
#define PTEST 0x2A   // Production test
#define AGCTEST 0x2B // AGC test
#define TEST2 0x2C   // Various test settings
#define TEST1 0x2D   // Various test settings
#define TEST0 0x2E   // Various test settings
#ifdef USE_ESPHOME
// ESPHome SPI integration - store the SPIDevice instance used for transactions.
// The EverbluMeterComponent inherits from this SPIDevice specialization.
using CC1101SpiDevice = esphome::spi::SPIDevice<esphome::spi::BIT_ORDER_MSB_FIRST,
                                                esphome::spi::CLOCK_POLARITY_LOW,
                                                esphome::spi::CLOCK_PHASE_LEADING,
                                                esphome::spi::DATA_RATE_1MHZ>;
static CC1101SpiDevice *_spi_device = nullptr;
static int _gdo0_pin = -1;
static int _gdo2_pin = -1;
static int _rx_attenuation_db = 0;

void cc1101_set_spi_device(void *device)
{
  // CS is managed by ESPHome SPIDevice enable()/disable().
  _spi_device = static_cast<CC1101SpiDevice *>(device);
}

void cc1101_set_gdo0_pin(int gdo0_pin)
{
  _gdo0_pin = gdo0_pin;
}

void cc1101_set_gdo2_pin(int gdo2_pin)
{
  _gdo2_pin = gdo2_pin;
}

void cc1101_set_rx_attenuation(int db)
{
  _rx_attenuation_db = db;
}

// Macros to get GDO pin numbers - use variables in ESPHome mode, build flags otherwise
#define GET_GDO0_PIN() (_gdo0_pin)
#define GET_GDO2_PIN() (_gdo2_pin)
#else
// Non-ESPHome mode: GDO0 comes from build flag.
// GDO2 hardware-assisted FIFO management is ENABLED BY DEFAULT (v3.0.0+, breaking change).
// Wire CC1101 GDO2 to a free GPIO and add '#define GDO2 <pin>' to include/private.h.
// To keep the legacy SPI-polling behaviour instead, add '#define DISABLE_GDO2_FIFO_MANAGEMENT'.
#define GET_GDO0_PIN() (GDO0)
#if defined(GDO2)
#define GET_GDO2_PIN() (GDO2)
#elif defined(DISABLE_GDO2_FIFO_MANAGEMENT)
#define GET_GDO2_PIN() (-1)
#else
#error "BREAKING CHANGE (v3.0.0): CC1101 GDO2 hardware-assisted FIFO management is now enabled by default. Wire CC1101 GDO2 to a free GPIO and add '#define GDO2 <pin>' to include/private.h (see the GDO2 section of docs/HARDWARE.md). To keep the legacy SPI-polling behaviour instead, add '#define DISABLE_GDO2_FIFO_MANAGEMENT' to include/private.h."
#endif
#endif

// Diagnostic counter shared by both build targets: number of times the TX
// interrogation-frame gate waited the full safety limit with GDO2 still HIGH (the FIFO
// never reported below threshold). A non-zero, growing value almost always means GDO2
// is miswired / on the wrong GPIO / not connected, rather than an RF/meter problem.
// Monotonic (lifetime) counter; surfaced via cc1101_get_gdo2_timeout_count() for telemetry.
static uint32_t _gdo2_stuck_timeouts = 0;

// Latest verdict of the GDO0 idle-level self-test (see cc1101_init), as one of
// CC1101_SELFTEST_NOT_RUN / _PASSED / _FAILED. Kept as state rather than a log line only,
// so the fault is visible in the diagnostic report at any time. It starts as NOT_RUN so a
// report taken before the radio was ever initialised cannot claim the test passed - that
// is precisely when a report is most likely to be taken.
static int8_t _gdo0_selftest = CC1101_SELFTEST_NOT_RUN;

// Whether cc1101_init() has applied pinMode() to the GDO lines. Before that they are
// floating inputs, so sampling them would report noise dressed up as a signal.
static bool _gdo_pins_configured = false;

uint32_t cc1101_get_gdo2_timeout_count(void)
{
  return _gdo2_stuck_timeouts;
}

// Wake-up burst length and request stop bits (#200). The defaults are what every
// release has sent. MQTT builds can change them with WAKEUP_DURATION_MS and
// TX_STOP_BITS in private.h; ESPHome sets them per meter through the setters below.
#ifndef WAKEUP_DURATION_MS
#define WAKEUP_DURATION_MS 2000
#endif
#ifndef TX_STOP_BITS
#define TX_STOP_BITS 3
#endif

static constexpr uint8_t wakeup_blocks_for_ms(uint16_t ms)
{
  return ms == 2000 ? 77 : ms == 2500 ? 94 : ms == 3000 ? 113 : 0;
}

static_assert(wakeup_blocks_for_ms(WAKEUP_DURATION_MS) != 0, "WAKEUP_DURATION_MS must be 2000, 2500 or 3000");
static_assert(TX_STOP_BITS == 2 || TX_STOP_BITS == 3, "TX_STOP_BITS must be 2 or 3");

static uint16_t _wakeup_duration_ms = WAKEUP_DURATION_MS;
static uint8_t _tx_stop_bits = TX_STOP_BITS;

#ifdef EVERBLU_NATIVE_REAL_CC1101
// Host tests only: called with the request after it is built, so a test can
// change it and check the send allow-list keeps it off the air.
void (*cc1101_test_change_request)(uint8_t *txbuffer, int txlen) = nullptr;
#endif

uint8_t cc1101_wakeup_blocks_for_ms(uint16_t ms)
{
  return wakeup_blocks_for_ms(ms);
}

uint16_t cc1101_tx_loop_limit(uint8_t wakeup_blocks)
{
  // 2.4 kbps moves 3 bytes per 10 ms pass. Round up, then add the spare passes the
  // old fixed limit of 300 left over the 2 s burst: (77 * 8 + 39) bytes take 219.
  const uint16_t bytes = (uint16_t)(wakeup_blocks * 8 + TX_REQUEST_MAX_BYTES);
  return (uint16_t)((bytes + 2) / 3 + TX_LOOP_SPARE_PASSES);
}

bool cc1101_set_wakeup_duration_ms(uint16_t ms)
{
  if (wakeup_blocks_for_ms(ms) == 0)
    return false;
  _wakeup_duration_ms = ms;
  return true;
}

bool cc1101_set_tx_stop_bits(uint8_t stop_bits)
{
  if (stop_bits != 2 && stop_bits != 3)
    return false;
  _tx_stop_bits = stop_bits;
  return true;
}

// Change these define according to your ESP8266 board
#if defined(ESP8266) && !defined(USE_ESPHOME)
#define SPI_CSK PIN_SPI_SCK
#define SPI_MISO PIN_SPI_MISO
#define SPI_MOSI PIN_SPI_MOSI
#define SPI_SS PIN_SPI_SS
#endif

// Change these define according to your ESP32 board
#if defined(ESP32) && !defined(USE_ESPHOME)
#define SPI_CSK SCK
#define SPI_MISO MISO
#define SPI_MOSI MOSI
#endif

// Chip select on an ESP32 MQTT build: see cc1101_cs_pin.h. The classic-ESP32 host
// tests define CONFIG_IDF_TARGET_ESP32 without ESP32 and take it from there too.
#if (defined(ESP32) || defined(CONFIG_IDF_TARGET_ESP32)) && !defined(USE_ESPHOME)
#include "cc1101_cs_pin.h"
#define SPI_SS CC1101_ESP32_CS_PIN
#endif

int _spi_speed = 0;
int wiringPiSPIDataRW(int channel, unsigned char *data, int len)
{
#ifdef USE_ESPHOME
  // ESPHome mode: Use SPIDevice methods (enable/transfer_array/disable)
  // The SPIDevice handles bus configuration, speed, and transaction management
  if (!_spi_device)
    return -1;

  _spi_device->enable();
  _spi_device->transfer_array(data, len);
  _spi_device->disable();
#else
  // Arduino SPI
  if (!_spi_speed)
    return -1;

  SPI.beginTransaction(SPISettings(_spi_speed, MSBFIRST, SPI_MODE0));
  digitalWrite(SPI_SS, LOW);
  SPI.transfer(data, len);
  digitalWrite(SPI_SS, HIGH);
  SPI.endTransaction();
#endif

  return 0;
}

int wiringPiSPISetup(int channel, int speed)
{
#ifdef USE_ESPHOME
  // ESPHome mode: SPI is already configured by SPIDevice.
  // The requested speed is retained only for diagnostics; transfers use the
  // rate defined by the SPIDevice template in the ESPHome component.
  _spi_speed = speed;
  if (!_spi_device)
    return -1;
#else
  // Arduino mode: Set up SPI manually
  _spi_speed = speed;

  pinMode(SPI_SS, OUTPUT);
  digitalWrite(SPI_SS, HIGH);

#ifdef ESP8266
  SPI.pins(SPI_CSK, SPI_MISO, SPI_MOSI, SPI_SS);
  SPI.begin();
#endif

#ifdef ESP32
  SPI.begin(SPI_CSK, SPI_MISO, SPI_MOSI, SPI_SS);
#endif
#endif

  return 0;
}

/*----------------------------[END config register]------------------------------*/
//------------------[write register]--------------------------------
uint8_t halRfWriteReg(uint8_t reg_addr, uint8_t value)
{
  uint8_t tbuf[2] = {0};
  tbuf[0] = reg_addr | WRITE_SINGLE_BYTE;
  tbuf[1] = value;
  uint8_t len = 2;
  wiringPiSPIDataRW(0, tbuf, len);
  CC1101_status_FIFO_FreeByte = tbuf[1] & 0x0F;
  CC1101_status_state = (tbuf[0] >> 4) & 0x0F;

  return TRUE;
}

/*-------------------------[CC1100 - status register]----------------------------*/
/* 0x3? is replace by 0xF? because for status register burst bit shall be set */
#define PARTNUM_ADDR 0xF0    // Part number
#define VERSION_ADDR 0xF1    // Current version number
#define FREQEST_ADDR 0xF2    // Frequency offset estimate
#define LQI_ADDR 0xF3        // Demodulator estimate for link quality
#define RSSI_ADDR 0xF4       // Received signal strength indication
#define MARCSTATE_ADDR 0xF5  // Control state machine state
#define WORTIME1_ADDR 0xF6   // High byte of WOR timer
#define WORTIME0_ADDR 0xF7   // Low byte of WOR timer
#define PKTSTATUS_ADDR 0xF8  // Current GDOx status and packet status
#define VCO_VC_DAC_ADDR 0xF9 // Current setting from PLL cal module
#define TXBYTES_ADDR 0xFA    // Underflow and # of bytes in TXFIFO
#define RXBYTES_ADDR 0xFB    // Overflow and # of bytes in RXFIFO
//----------------------------[END status register]-------------------------------
#define RXBYTES_MASK 0x7F // Mask "# of bytes" field in _RXBYTES

uint8_t halRfReadReg(uint8_t spi_instr)
{
  uint8_t value;
  uint8_t rbuf[2] = {0};
  uint8_t len = 2;

  // CC1101 Errata Note: Read register value to update status bytes
  rbuf[0] = spi_instr | READ_SINGLE_BYTE;
  rbuf[1] = 0;
  wiringPiSPIDataRW(0, rbuf, len);
  CC1101_status_FIFO_ReadByte = rbuf[0] & 0x0F;
  CC1101_status_state = (rbuf[0] >> 4) & 0x0F;
  value = rbuf[1];
  return value;
}

#define PATABLE_ADDR 0x3E // Pa Table Adress
#define TX_FIFO_ADDR 0x3F
#define RX_FIFO_ADDR 0xBF

// Maximum SPI burst transfer size (should be >= largest expected transfer)
// RADIAN protocol can receive ~682 bytes (4x oversampled 170-byte frame)
#define MAX_SPI_BURST_SIZE 1024

void SPIReadBurstReg(uint8_t spi_instr, uint8_t *pArr, uint8_t len)
{
  // Use static buffer to avoid stack overflow on ESP8266 (stack ~4KB only)
  // VLA (variable-length array) on stack was causing silent memory corruption
  // NOTE: Static buffer is safe in this single-threaded application where SPI
  // operations are serialized and never called from interrupt context.
  // SPI transactions are protected by beginTransaction() which disables interrupts.
  static uint8_t rbuf[MAX_SPI_BURST_SIZE + 1];
  uint8_t i = 0;

  // Bounds check to prevent buffer overflow
  if (len > MAX_SPI_BURST_SIZE)
  {
    echo_debug(1, "[ERROR] SPI burst read too large (%u > %u)\n", (unsigned)len, (unsigned)MAX_SPI_BURST_SIZE);
    return;
  }

  // Feed watchdog before long operations to prevent timeout
  if (len > 64)
  {
    FEED_WDT();
  }

  memset(rbuf, 0, len + 1);
  rbuf[0] = spi_instr | READ_BURST;
  wiringPiSPIDataRW(0, rbuf, len + 1);
  for (i = 0; i < len; i++)
  {
    pArr[i] = rbuf[i + 1];
    // echo_debug(debug_out,"SPI_arr_read: 0x%02X\n", pArr[i]);
  }
  CC1101_status_FIFO_ReadByte = rbuf[0] & 0x0F;
  CC1101_status_state = (rbuf[0] >> 4) & 0x0F;
}

void SPIWriteBurstReg(uint8_t spi_instr, uint8_t *pArr, uint8_t len)
{
  // Use static buffer to avoid stack overflow on ESP8266 (stack ~4KB only)
  // VLA (variable-length array) on stack was causing silent memory corruption
  // NOTE: Static buffer is safe in this single-threaded application where SPI
  // operations are serialized and never called from interrupt context.
  // SPI transactions are protected by beginTransaction() which disables interrupts.
  static uint8_t tbuf[MAX_SPI_BURST_SIZE + 1];
  uint8_t i = 0;

  // Bounds check to prevent buffer overflow
  if (len > MAX_SPI_BURST_SIZE)
  {
    echo_debug(1, "[ERROR] SPI burst write too large (%u > %u)\n", (unsigned)len, (unsigned)MAX_SPI_BURST_SIZE);
    return;
  }

  // Feed watchdog before long operations to prevent timeout
  if (len > 64)
  {
    FEED_WDT();
  }

  tbuf[0] = spi_instr | WRITE_BURST;
  for (i = 0; i < len; i++)
  {
    tbuf[i + 1] = pArr[i];
    // echo_debug(debug_out,"SPI_arr_write: 0x%02X\n", tbuf[i+1]);
  }
  wiringPiSPIDataRW(0, tbuf, len + 1);
  CC1101_status_FIFO_FreeByte = tbuf[len] & 0x0F;
  CC1101_status_state = (tbuf[len] >> 4) & 0x0F;
}

/*---------------------------[CC1100-command strobes]----------------------------*/
#define SRES 0x30    // Reset chip
#define SFSTXON 0x31 // Enable/calibrate freq synthesizer
#define SXOFF 0x32   // Turn off crystal oscillator.
#define SCAL 0x33    // Calibrate freq synthesizer & disable
#define SRX 0x34     // Enable RX.
#define STX 0x35     // Enable TX.
#define SIDLE 0x36   // Exit RX / TX
#define SAFC 0x37    // AFC adjustment of freq synthesizer
#define SWOR 0x38    // Start automatic RX polling sequence
#define SPWD 0x39    // Enter pwr down mode when CSn goes hi
#define SFRX 0x3A    // Flush the RX FIFO buffer.
#define SFTX 0x3B    // Flush the TX FIFO buffer.
#define SWORRST 0x3C // Reset real time clock.
#define SNOP 0x3D    // No operation.
/*----------------------------[END command strobes]------------------------------*/
void CC1101_CMD(uint8_t spi_instr)
{
  uint8_t tbuf[1] = {0};
  tbuf[0] = spi_instr | WRITE_SINGLE_BYTE;
  // echo_debug(debug_out,"SPI_data: 0x%02X\n", tbuf[0]);
  wiringPiSPIDataRW(0, tbuf, 1);
  CC1101_status_state = (tbuf[0] >> 4) & 0x0F;
}

// cc1100_rssi_convert2dbm() is declared in cc1101.h

//---------------[CC1100 reset function]-----------------------
// Reset CC1101 via software reset strobe command (per datasheet §19.1)
void cc1101_reset(void)
{
  CC1101_CMD(SRES); // Send software reset strobe
  delay(1);         // Wait 1ms for chip to reset properly
  CC1101_CMD(SFTX); // Flush TX FIFO - required for proper interrupt handling
  CC1101_CMD(SFRX); // Flush RX FIFO - required for proper interrupt handling
}

void setMHZ(float mhz)
{
  const uint32_t frequency_word = (uint32_t)(mhz * (65536.0f / 26.0f) + 0.5f);
  halRfWriteReg(FREQ2, (uint8_t)(frequency_word >> 16));
  halRfWriteReg(FREQ1, (uint8_t)(frequency_word >> 8));
  halRfWriteReg(FREQ0, (uint8_t)frequency_word);
}

void cc1101_configureRF_0(float freq)
{
  RF_config_u8 = 0;
  //
  // RF settings for CC1101 - RADIAN protocol (Itron EverBlu)
  //
  // GDO2: configured here as the TX FIFO threshold signal (IOCFG2_TX_FIFO_THR = 0x02)
  // for the transmit phase. receive_radian_frame() temporarily switches IOCFG2 to the
  // RX FIFO threshold / end-of-packet signal (0x01) during reception and the next TX
  // phase restores 0x02. When GDO2 is not physically wired, the output is unused and
  // both phases fall back to SPI polling (TXBYTES on TX, RXBYTES on RX).
  halRfWriteReg(IOCFG2, IOCFG2_TX_FIFO_THR);      // GDO2: TX FIFO at/above threshold
  halRfWriteReg(IOCFG0, IOCFG0_SYNC_WORD_DETECT); // GDO0: Sync word detection
  halRfWriteReg(FIFOTHR, FIFOTHR_FIFO_THR_25_40); // FIFO thresholds: TX=25 bytes, RX=40 bytes
  halRfWriteReg(SYNC1, SYNC1_PATTERN_55);         // Sync word MSB: 0x55
  halRfWriteReg(SYNC0, SYNC0_PATTERN_00);         // Sync word LSB: 0x00

  halRfWriteReg(PKTCTRL1, PKTCTRL1_NO_ADDR_CHECK); // No address check
  halRfWriteReg(PKTCTRL0, PKTCTRL0_FIXED_LENGTH);  // Fixed packet length
  halRfWriteReg(FSCTRL1, FSCTRL1_FREQ_IF);         // Frequency synthesizer IF

  setMHZ(freq); // Configure frequency using helper function

  halRfWriteReg(MDMCFG4, MDMCFG4_RX_BW_270KHZ);        // RX bandwidth: 270 kHz
  halRfWriteReg(MDMCFG3, MDMCFG3_DRATE_2_4KBPS);       // Data rate: 2.4 kbps
  halRfWriteReg(MDMCFG2, MDMCFG2_2FSK_16_16_SYNC);     // 2-FSK, 16/16 sync bits
  halRfWriteReg(MDMCFG1, MDMCFG1_NUM_PREAMBLE_2);      // Preamble: 2 bytes
  halRfWriteReg(MDMCFG0, MDMCFG0_CHANSPC_25KHZ);       // Channel spacing: 25 kHz
  halRfWriteReg(DEVIATN, DEVIATN_5_157KHZ);            // Deviation: 5.157 kHz
  halRfWriteReg(MCSM1, MCSM1_CCA_ALWAYS_IDLE);         // CCA always, idle on exit
  halRfWriteReg(MCSM0, MCSM0_FS_AUTOCAL_IDLE_TO_RXTX); // Auto-calibrate on IDLE→RX/TX
  halRfWriteReg(FOCCFG, FOCCFG_FOC_4K_2K);             // Frequency offset compensation
  halRfWriteReg(BSCFG, BSCFG_BS_PRE_KI_2);             // Bit synchronization
  // Select AGCCTRL2 based on RX_ATTENUATION_DB (non-ESPHome) or _rx_attenuation_db (ESPHome)
#ifdef USE_ESPHOME
  const int att_db = _rx_attenuation_db;
#else
#ifndef RX_ATTENUATION_DB
#define RX_ATTENUATION_DB 0
#endif
  const int att_db = RX_ATTENUATION_DB;
#endif
  uint8_t agcctrl2_val;
  if (att_db >= 18)      { agcctrl2_val = AGCCTRL2_ATT_18DB; }
  else if (att_db >= 12) { agcctrl2_val = AGCCTRL2_ATT_12DB; }
  else if (att_db >= 6)  { agcctrl2_val = AGCCTRL2_ATT_6DB;  }
  else                   { agcctrl2_val = AGCCTRL2_ATT_0DB;  }
  halRfWriteReg(AGCCTRL2, agcctrl2_val);                 // AGC: balanced 33 dB target + optional LNA limit
  halRfWriteReg(AGCCTRL1, AGCCTRL1_DEFAULT);           // AGC: default
  halRfWriteReg(AGCCTRL0, AGCCTRL0_FILTER_16);         // AGC: 16 samples
  halRfWriteReg(WORCTRL, WORCTRL_WOR_RES_1_8);         // Wake-on-radio
  halRfWriteReg(FREND1, FREND1_LNA_CURRENT);           // Front-end RX config
  // Note: Static FSCAL3/2/1/0 register writes removed - automatic calibration handles these dynamically
  halRfWriteReg(TEST2, TEST2_RX_LOW_DATA_RATE); // Test settings for low data rate
  halRfWriteReg(TEST1, TEST1_RX_LOW_DATA_RATE); // Test settings for low data rate
  halRfWriteReg(TEST0, TEST0_RX_LOW_DATA_RATE); // Test settings for low data rate

  SPIWriteBurstReg(PATABLE_ADDR, PA, 8);
}

/**
 * Verify the SPI link to the CC1101 before trusting anything the radio reports.
 *
 * The previous check only rejected VERSION 0x00 and 0xFF, which let a broken bus pass
 * whenever MISO was stuck at any other constant. Every register then read back that same
 * value, so RSSI/LQI/MARCSTATE and the whole RX FIFO looked like plausible-but-wrong data
 * and the failure surfaced much later as an unexplained CRC error.
 *
 * The decisive test is a write/read-back on a scratch register using two complementary
 * patterns. A constant MISO cannot follow both, so this catches a stuck line at any value,
 * a missing device, a wrong MISO pin, a bus multiplexer left in the wrong position, and a
 * second SPI device holding the line. SYNC1/SYNC0 are used as the scratch pair because
 * cc1101_configureRF_0() rewrites both immediately afterwards.
 *
 * @param partnum_out Optional; receives the PARTNUM register value.
 * @param version_out Optional; receives the VERSION register value.
 * @return true when the radio is present and the bus is trustworthy.
 */
static bool cc1101_verify_spi_link(uint8_t *partnum_out, uint8_t *version_out)
{
  // Round 1 then round 2 use complementary patterns, so between them every data bit is
  // driven both high and low in each direction.
  static const uint8_t kProbe[2][2] = {{0xAA, 0x55}, {0x55, 0xAA}};
  // cc1101_init() rewrites the sync word straight afterwards, but
  // cc1101_collect_diagnostics() runs against a configured, listening radio and must not
  // leave the scratch pattern behind: SYNC0 would stay at 0xAA instead of the operational
  // 0x00, so a parked receiver would be matching on the wrong sync word.
  const uint8_t saved_sync1 = halRfReadReg(SYNC1);
  const uint8_t saved_sync0 = halRfReadReg(SYNC0);
  bool readback_ok = true;
  for (uint8_t round = 0; round < 2 && readback_ok; round++)
  {
    halRfWriteReg(SYNC1, kProbe[round][0]);
    halRfWriteReg(SYNC0, kProbe[round][1]);
    if (halRfReadReg(SYNC1) != kProbe[round][0] || halRfReadReg(SYNC0) != kProbe[round][1])
    {
      readback_ok = false;
    }
  }
  halRfWriteReg(SYNC1, saved_sync1);
  halRfWriteReg(SYNC0, saved_sync0);

  uint8_t partnum = halRfReadReg(PARTNUM_ADDR);
  uint8_t version = halRfReadReg(VERSION_ADDR);

  if (partnum_out != NULL)
    *partnum_out = partnum;
  if (version_out != NULL)
    *version_out = version;

  if (!readback_ok)
  {
    // Distinguish "every read returns the same byte" (stuck/undriven MISO, or another
    // device owning the line) from a generally unreliable bus, so the remedy is specific.
    uint8_t marcstate = halRfReadReg(MARCSTATE_ADDR);
    bool stuck_at_constant = (partnum == version) && (version == marcstate);

    LOG_E("everblu_meter", "CC1101 SPI self-test FAILED - register write/read-back did not match (PARTNUM: 0x%02X, VERSION: 0x%02X, MARCSTATE: 0x%02X)", partnum, version, marcstate);
    if (stuck_at_constant)
    {
      LOG_E("everblu_meter", "Every register read returned 0x%02X, so MISO is stuck and the radio is not really being read. Check: 1) miso_pin is correct for this board 2) any bus-routing/mux GPIO is set to reach the CC1101 3) other SPI radios (nRF24, SX127x) on this bus are isolated or hold their CS high 4) 3.3V supply and CS/SCK/MOSI wiring.", version);
    }
    else
    {
      LOG_E("everblu_meter", "Check: 1) CS/SCK/MOSI/MISO wiring and pin assignment 2) 3.3V power supply 3) lower the SPI data_rate 4) other SPI devices sharing this bus.");
    }
    return false;
  }

  // The link works. Re-read VERSION a few times: a device that answers correctly but
  // inconsistently points at contention from another device or an over-fast/noisy bus.
  for (uint8_t i = 0; i < 8; i++)
  {
    uint8_t repeat = halRfReadReg(VERSION_ADDR);
    if (repeat != version)
    {
      LOG_W("everblu_meter", "CC1101 VERSION register is unstable (0x%02X then 0x%02X) - the SPI bus is unreliable. Suspect another device on this bus driving MISO, an over-fast data_rate, or long/noisy wiring.", version, repeat);
      break;
    }
  }

  // Print the detection banner only once to avoid flooding logs during frequency scans.
  static bool s_reported_ok = false;
  if (!s_reported_ok)
  {
    s_reported_ok = true;
    // Silicon revisions seen in the wild; clones may report something else but still work,
    // so an unknown value is a warning rather than a hard failure now that read-back passed.
    if (version == 0x04 || version == 0x14)
    {
      LOG_I("everblu_meter", "Radio found OK, SPI self-test passed (PARTNUM: 0x%02X, VERSION: 0x%02X)", partnum, version);
    }
    else
    {
      LOG_W("everblu_meter", "SPI self-test passed but VERSION 0x%02X is not a known CC1101 revision (expected 0x04 or 0x14) - continuing, but confirm this is a genuine CC1101 if reads fail.", version);
    }
  }

  return true;
}

bool cc1101_probe_spi_link(uint8_t *partnum_out, uint8_t *version_out)
{
  if (partnum_out != NULL)
    *partnum_out = 0;
  if (version_out != NULL)
    *version_out = 0;

  if ((wiringPiSPISetup(0, 500000)) < 0)
  {
    LOG_E("everblu_meter", "Failed to initialize SPI bus - check CC1101 wiring and connections");
    return false;
  }

  cc1101_reset();
  delay(1);

  return cc1101_verify_spi_link(partnum_out, version_out);
}

void cc1101_collect_diagnostics(cc1101_diagnostics_t *out)
{
  if (out == NULL)
    return;

  memset(out, 0, sizeof(*out));
  out->gdo0_level = -1;
  out->gdo2_level = -1;
  out->gdo0_selftest = _gdo0_selftest;

  // Capture MARCSTATE before anything below can disturb it. The link probe has to park the
  // radio, so reading it afterwards would only ever report IDLE and the report would never
  // show where the radio actually was.
  out->marcstate = halRfReadReg(MARCSTATE_ADDR);

  // The probe borrows SYNC1/SYNC0 as scratch registers, and the datasheet requires the
  // radio to be in IDLE when those are programmed. The report button can be pressed while
  // a receiver is parked in RX, so park it, probe, then put it back where it was.
  const uint8_t marc = (uint8_t) (out->marcstate & 0x1F);
  const bool was_receiving = (marc == 0x0D) || (marc == 0x0E) || (marc == 0x0F); // RX, RX_END, RX_RST
  CC1101_CMD(SIDLE);
  delayMicroseconds(100);

  // Read-back check first: when the bus is untrustworthy every register below returns the
  // same meaningless byte, and reporting those values as if they were real is what made
  // this class of fault so hard to spot in the first place.
  out->link_ok = cc1101_verify_spi_link(&out->partnum, &out->version);

  out->freq2 = halRfReadReg(FREQ2);
  out->freq1 = halRfReadReg(FREQ1);
  out->freq0 = halRfReadReg(FREQ0);
  out->mdmcfg4 = halRfReadReg(MDMCFG4);
  out->mdmcfg3 = halRfReadReg(MDMCFG3);
  out->mdmcfg2 = halRfReadReg(MDMCFG2);
  out->pktctrl0 = halRfReadReg(PKTCTRL0);
  out->carrier_mhz = cc1101_freq_registers_to_mhz(out->freq2, out->freq1, out->freq0);
  out->rssi_dbm = cc1100_rssi_convert2dbm(halRfReadReg(RSSI_ADDR));
  out->lqi = halRfReadReg(LQI_ADDR) & 0x7F;

  // Only sample the GDO lines once they have been set up as inputs. Reading an
  // unconfigured pin returns whatever the floating input happens to settle at, which in a
  // diagnostic report is worse than admitting the value is unknown.
  if (_gdo_pins_configured)
  {
    if (GET_GDO0_PIN() >= 0)
      out->gdo0_level = (digitalRead(GET_GDO0_PIN()) == LOW) ? 0 : 1;
    if (GET_GDO2_PIN() >= 0)
      out->gdo2_level = (digitalRead(GET_GDO2_PIN()) == LOW) ? 0 : 1;
  }

  if (was_receiving)
  {
    CC1101_CMD(SRX);
  }
}

const char *cc1101_print_diagnostic_report(const cc1101_report_context_t *ctx)
{
  cc1101_diagnostics_t diag;
  cc1101_collect_diagnostics(&diag);

  static const char *const kGdoLevel[3] = {"LOW", "HIGH", "unknown (pin not configured yet)"};
  const char *gdo0_level = kGdoLevel[(diag.gdo0_level < 0 || diag.gdo0_level > 1) ? 2 : diag.gdo0_level];
  const char *gdo2_level = kGdoLevel[(diag.gdo2_level < 0 || diag.gdo2_level > 1) ? 2 : diag.gdo2_level];

  const char *gdo0_verdict;
  switch (diag.gdo0_selftest)
  {
  case CC1101_SELFTEST_PASSED:
    gdo0_verdict = "passed";
    break;
  case CC1101_SELFTEST_FAILED:
    gdo0_verdict = "FAILED - GDO0 looks unconnected or on the wrong GPIO";
    break;
  default:
    // Do not print "passed" here. The radio has not been initialised, so the test has not
    // run - and a report taken before the first read is exactly the case where a false
    // "passed" would send someone looking in the wrong place.
    gdo0_verdict = "NOT RUN - the radio has not been initialised yet";
    break;
  }

  // Fall back to a placeholder context so every field below has something to print. A
  // report is most often requested when setup failed part-way, so it must not depend on
  // the caller having valid configuration to hand.
  cc1101_report_context_t empty;
  memset(&empty, 0, sizeof(empty));
  if (ctx == NULL)
    ctx = &empty;

  const char *meter_code = (ctx->meter_code != NULL) ? ctx->meter_code : "unknown";

  // Pin descriptions are optional: ESPHome can say more about a pin than a GPIO number
  // (inverted, pull-up, expander) and passes its own text, while the standalone build has
  // nothing to add, so fall back to the numbers the driver is actually using.
  char cs_default[40];
  char gdo0_default[24];
  char gdo2_default[48];
  const char *cs_text = ctx->cs_pin_text;
  const char *gdo0_text = ctx->gdo0_pin_text;
  const char *gdo2_text = ctx->gdo2_pin_text;

  if (cs_text == NULL)
  {
#if defined(USE_ESPHOME)
    cs_text = "managed by the ESPHome SPI bus";
#elif defined(CONFIG_IDF_TARGET_ESP32) || (defined(ESP32) && defined(CC1101_CS))
    // Not the core's SS pin: GPIO 25 by default on the classic ESP32, or CC1101_CS (see SPI_SS above).
    snprintf(cs_default, sizeof(cs_default), "GPIO%d (chip select)", (int) SPI_SS);
    cs_text = cs_default;
#else
    snprintf(cs_default, sizeof(cs_default), "GPIO%d (hardware SPI SS)", (int) SPI_SS);
    cs_text = cs_default;
#endif
  }
  if (gdo0_text == NULL)
  {
    if (GET_GDO0_PIN() >= 0)
    {
      snprintf(gdo0_default, sizeof(gdo0_default), "GPIO%d", GET_GDO0_PIN());
      gdo0_text = gdo0_default;
    }
    else
    {
      gdo0_text = "NOT configured";
    }
  }
  if (gdo2_text == NULL)
  {
    if (GET_GDO2_PIN() >= 0)
    {
      snprintf(gdo2_default, sizeof(gdo2_default), "GPIO%d", GET_GDO2_PIN());
      gdo2_text = gdo2_default;
    }
    else
    {
      gdo2_text = "disabled (legacy SPI polling fallback)";
    }
  }

  // Build the whole report in one buffer first. It is then logged in chunks and handed
  // back to the caller, so the log and the copy a user pastes into an issue cannot drift
  // apart, and publishing it costs no second probe of the radio.
  //
  // Static rather than automatic: the ESP8266 task stack is only a few kilobytes, and this
  // is a one-shot, non-reentrant operation triggered by a button press.
  static char report[CC1101_REPORT_BUFFER_SIZE];
  size_t used = 0;
  report[0] = '\0';

// snprintf returns what it *would* have written, so clamp before advancing or a long meter
// code would push the offset past the end of the buffer.
#define REPORT_APPEND(...)                                                    \
  do                                                                          \
  {                                                                           \
    if (used < sizeof(report) - 1)                                            \
    {                                                                         \
      int written_ = snprintf(report + used, sizeof(report) - used, __VA_ARGS__); \
      if (written_ > 0)                                                       \
      {                                                                       \
        used += (size_t) written_;                                            \
        if (used >= sizeof(report))                                           \
          used = sizeof(report) - 1;                                          \
      }                                                                       \
    }                                                                         \
  } while (0)

  REPORT_APPEND("===== EverBlu diagnostic report =====\n");
  REPORT_APPEND("  Firmware Version: %s\n", EVERBLU_FW_VERSION);
  REPORT_APPEND("  Meter Code: %s (year=%u, serial=%lu, %s)\n", meter_code, (unsigned) ctx->meter_year,
                (unsigned long) ctx->meter_serial, ctx->is_gas ? "Gas" : "Water");
  REPORT_APPEND("  Configured Frequency: %.6f MHz\n", ctx->configured_frequency_mhz);
  REPORT_APPEND("  RX Attenuation: %d dB\n", ctx->rx_attenuation_db);
  REPORT_APPEND("  CS Pin: %s, GDO0 Pin: %s, GDO2 Pin: %s\n", cs_text, gdo0_text, gdo2_text);
#if !defined(USE_ESPHOME) && defined(CONFIG_IDF_TARGET_ESP32) && !defined(CC1101_CS)
  // A classic ESP32 MQTT board wired for v3.7.0 or earlier has CSN on GPIO 5, so its link
  // fails after the update; a board updated over Wi-Fi learns why from this report.
#define CC1101_LINK_FAILED_TEXT                                                                 \
  "FAILED - the register values below are meaningless\n"                                        \
  "  Hint: CSN is on GPIO 25 since v3.8.0 (was GPIO 5). Move the wire or add #define CC1101_CS 5 " \
  "to private.h"
#else
#define CC1101_LINK_FAILED_TEXT "FAILED - the register values below are meaningless"
#endif
  REPORT_APPEND("  SPI Link Self-Test: %s\n",
                diag.link_ok ? "PASSED" : CC1101_LINK_FAILED_TEXT);
#undef CC1101_LINK_FAILED_TEXT
  REPORT_APPEND("  PARTNUM: 0x%02X (expect 0x00), VERSION: 0x%02X (expect 0x04 or 0x14)\n", diag.partnum,
                diag.version);
  REPORT_APPEND("  MARCSTATE: 0x%02X (%s), PKTCTRL0: 0x%02X\n", diag.marcstate,
                cc1101_marcstate_name(diag.marcstate), diag.pktctrl0);
  REPORT_APPEND("  FREQ2/1/0: 0x%02X 0x%02X 0x%02X -> carrier %.6f MHz (configured base %.6f MHz)\n", diag.freq2,
                diag.freq1, diag.freq0, diag.carrier_mhz, ctx->configured_frequency_mhz);
  REPORT_APPEND("  MDMCFG4/3/2: 0x%02X 0x%02X 0x%02X\n", diag.mdmcfg4, diag.mdmcfg3, diag.mdmcfg2);
  REPORT_APPEND("  RSSI: %d dBm, LQI: %u (last measurement; only meaningful after a frame arrives)\n",
                diag.rssi_dbm, diag.lqi);
  REPORT_APPEND("  GDO0 level: %s (expect LOW while idle), GDO2 level: %s\n", gdo0_level, gdo2_level);
  REPORT_APPEND("  GDO0 wiring self-test: %s\n", gdo0_verdict);
  REPORT_APPEND("  GDO2 fault count: %lu\n", (unsigned long) cc1101_get_gdo2_timeout_count());
  REPORT_APPEND("  Last frequency scan: %s\n", (ctx->last_scan_text != NULL) ? ctx->last_scan_text : "unknown");
  REPORT_APPEND("  Meter reader initialised: %s\n", ctx->meter_initialised ? "yes" : "no");
  REPORT_APPEND("===== end of report =====");

#undef REPORT_APPEND

  // Logged a line at a time rather than as one message: the ESPHome logger truncates at its
  // transmit buffer (512 bytes by default), which cut the report off part-way through the
  // GDO0 line and lost the wiring verdicts that matter most.
  const char *line = report;
  while (*line != '\0')
  {
    const char *end = strchr(line, '\n');
    const int len = (end != NULL) ? (int) (end - line) : (int) strlen(line);
    LOG_I("everblu_meter", "%.*s", len, line);
    if (end == NULL)
      break;
    line = end + 1;
  }

  return report;
}

float cc1101_freq_registers_to_mhz(uint8_t freq2, uint8_t freq1, uint8_t freq0)
{
  const uint32_t freq = ((uint32_t) freq2 << 16) | ((uint32_t) freq1 << 8) | (uint32_t) freq0;
  return (float) freq * 26.0f / 65536.0f;
}

const char *cc1101_marcstate_name(uint8_t marcstate)
{
  // Datasheet Table 25. Reported raw, a value such as 0x11 reads as a fault when it is
  // usually just a receiver that has been parked with nothing draining the FIFO.
  switch (marcstate & 0x1F)
  {
  case 0x00: return "SLEEP";
  case 0x01: return "IDLE";
  case 0x02: return "XOFF";
  case 0x03: return "VCOON_MC";
  case 0x04: return "REGON_MC";
  case 0x05: return "MANCAL";
  case 0x06: return "VCOON";
  case 0x07: return "REGON";
  case 0x08: return "STARTCAL";
  case 0x09: return "BWBOOST";
  case 0x0A: return "FS_LOCK";
  case 0x0B: return "IFADCON";
  case 0x0C: return "ENDCAL";
  case 0x0D: return "RX";
  case 0x0E: return "RX_END";
  case 0x0F: return "RX_RST";
  case 0x10: return "TXRX_SWITCH";
  case 0x11: return "RXFIFO_OVERFLOW";
  case 0x12: return "FSTXON";
  case 0x13: return "TX";
  case 0x14: return "TX_END";
  case 0x15: return "RXTX_SWITCH";
  case 0x16: return "TXFIFO_UNDERFLOW";
  default: return "unknown";
  }
}

bool cc1101_init(float freq)
{
#ifdef USE_ESPHOME
  if (GET_GDO0_PIN() < 0)
  {
    LOG_E("everblu_meter", "GDO0 pin is not configured; call cc1101_set_gdo0_pin() before cc1101_init()");
    return false;
  }
#endif

  pinMode(GET_GDO0_PIN(), INPUT_PULLUP);

  // GDO2 is optional; configure as input only when a pin is assigned.
  if (GET_GDO2_PIN() >= 0)
  {
    // Use a pull-up (matching GDO0) so a disconnected/miswired GDO2 reads HIGH. A HIGH
    // GDO2 means "TX FIFO at/above threshold - do not feed", which makes the fault fail
    // loudly and quickly via the interrogation-frame gate timeout (see _gdo2_stuck_timeouts)
    // instead of silently driving the FIFO. ESP8266 has internal pull-ups on every GPIO
    // except GPIO16; ESP32 supports INPUT_PULLUP on all input-capable pins.
    pinMode(GET_GDO2_PIN(), INPUT_PULLUP);
    echo_debug(debug_out, "[CC1101] GDO2 pin %d configured as FIFO threshold input (pull-up)\n", GET_GDO2_PIN());
  }

  // From here on the GDO lines carry a real signal rather than a floating level, so
  // cc1101_collect_diagnostics() may report them.
  _gdo_pins_configured = true;

  // Initialize SPI transport for CC1101 communication.
  // Standalone builds configure Arduino SPI here at 500 kHz.
  // ESPHome builds ignore the requested speed and use the SPIDevice rate.
  if ((wiringPiSPISetup(0, 500000)) < 0)
  {
    LOG_E("everblu_meter", "Failed to initialize SPI bus - check CC1101 wiring and connections");
    return false;
  }

  cc1101_reset();
  delay(1);

  if (!cc1101_verify_spi_link(NULL, NULL))
  {
    return false;
  }

  cc1101_configureRF_0(freq);

  // Perform manual calibration after configuration
  // This calibrates the frequency synthesizer for the current frequency
  CC1101_CMD(SIDLE); // Must be in IDLE state to calibrate
  CC1101_CMD(SCAL);  // Calibrate frequency synthesizer and turn it off
  delay(5);          // Wait for calibration to complete (typically <1ms, but we add margin)

  echo_debug(debug_out, "[CC1101] Frequency synthesizer calibrated for %.6f MHz\n", freq);

  // GDO0 wiring self-test. IOCFG0 is sync-word-detect (set by cc1101_configureRF_0) and
  // the radio is IDLE here, so a correctly wired GDO0 must read LOW. The pin is configured
  // INPUT_PULLUP, so an unconnected or wrong GPIO reads HIGH. Without this check a wrong
  // gdo0_pin fails silently in a way that looks like success: every "wait for GDO0" loop
  // returns immediately, so the logs show "GDO0 triggered at 0ms" and a frame is
  // "received" that is really just noise (issue seen on boards where GDO0 was pointed at
  // an unrelated peripheral pin).
  //
  // The check runs on every init - it costs one strobe and a few reads - but the warning
  // is rate-limited, because a frequency scan calls cc1101_init() per step and would
  // otherwise repeat it dozens of times. It is re-armed whenever the test passes, so a
  // connection that starts failing hours into a run is reported rather than swallowed by
  // a boot-time one-shot. The verdict is kept in _gdo0_selftest so it stays visible
  // through cc1101_collect_diagnostics().
  {
    CC1101_CMD(SIDLE);
    delayMicroseconds(100);
    // Sample a few times: a genuinely idle GDO0 is steady, so a single reading is enough
    // in principle, but repeating costs nothing and avoids reacting to a transient.
    bool stuck_high = true;
    for (uint8_t i = 0; i < 4 && stuck_high; i++)
    {
      if (digitalRead(GET_GDO0_PIN()) == LOW)
        stuck_high = false;
      delayMicroseconds(100);
    }
    _gdo0_selftest = stuck_high ? CC1101_SELFTEST_FAILED : CC1101_SELFTEST_PASSED;

    static bool s_gdo0_warning_logged = false;
    if (!stuck_high)
    {
      // Re-arm so an intermittent fault is logged again the next time it appears.
      s_gdo0_warning_logged = false;
      echo_debug(debug_out, "[CC1101] GDO0 self-test passed (LOW while idle)\n");
    }
    else if (!s_gdo0_warning_logged)
    {
      s_gdo0_warning_logged = true;
      LOG_W("everblu_meter",
            "GDO0 self-test FAILED: pin %d reads HIGH while the radio is IDLE (expected LOW). GDO0 is probably on the wrong GPIO or not connected - the pin has a pull-up, so an unwired pin reads HIGH. Every sync-word wait will then return instantly and 'received' frames will be noise. Check gdo0_pin against your board's CC1101 GDO0 pin.",
            GET_GDO0_PIN());
    }
  }

  // One-time GDO2 wiring self-test. With IOCFG2 in TX-FIFO-threshold mode (0x02, set by
  // cc1101_configureRF_0) GDO2 must read LOW with an empty TX FIFO and HIGH once the FIFO
  // is filled past the 25-byte threshold. If it does not toggle across that known
  // transition, GDO2 is almost certainly miswired / on the wrong GPIO / not connected.
  // Runs once per boot (skipped on the repeated cc1101_init() calls made by frequency
  // scans). A failure increments the same diagnostic counter as the runtime stuck-HIGH
  // detection, so the fault surfaces in telemetry from boot without waiting for a read.
  if (GET_GDO2_PIN() >= 0)
  {
    static bool s_gdo2_selftest_done = false;
    if (!s_gdo2_selftest_done)
    {
      s_gdo2_selftest_done = true;
      halRfWriteReg(IOCFG2, IOCFG2_TX_FIFO_THR); // ensure GDO2 = TX FIFO threshold signal
      CC1101_CMD(SFTX);                          // empty TX FIFO -> GDO2 expected LOW
      delayMicroseconds(50);
      bool low_when_empty = (digitalRead(GET_GDO2_PIN()) == LOW);
      uint8_t selftest_buf[40] = {0};            // > 25-byte threshold -> GDO2 expected HIGH
      SPIWriteBurstReg(TX_FIFO_ADDR, selftest_buf, sizeof(selftest_buf));
      delayMicroseconds(50);
      bool high_when_filled = (digitalRead(GET_GDO2_PIN()) == HIGH);
      CC1101_CMD(SFTX);                          // restore empty FIFO for normal operation
      if (low_when_empty && high_when_filled)
      {
        echo_debug(debug_out, "[CC1101] GDO2 self-test passed (LOW when empty / HIGH when filled)\n");
      }
      else
      {
        _gdo2_stuck_timeouts++;
        LOG_W("everblu_meter",
              "GDO2 self-test FAILED (empty read=%s, filled read=%s; expected LOW then HIGH) - check GDO2 wiring/pin. Reads may fail until fixed; opt out via DISABLE_GDO2_FIFO_MANAGEMENT / disable_gdo2_fifo_management to use legacy SPI polling.",
              low_when_empty ? "LOW" : "HIGH", high_when_filled ? "HIGH" : "LOW");
      }
    }
  }

  // Put radio into RX listening mode so it can receive meter data
  cc1101_rec_mode();

  return true;
}

int cc1100_rssi_convert2dbm(uint8_t Rssi_dec)
{
  // int, not int8_t: weak signals map below -128 dBm (Rssi_dec 128 -> -138),
  // which would wrap to a positive value in an int8_t.
  int rssi_dbm;
  if (Rssi_dec >= 128)
  {
    rssi_dbm = ((Rssi_dec - 256) / 2) - 74; // rssi_offset via datasheet
  }
  else
  {
    rssi_dbm = ((Rssi_dec) / 2) - 74;
  }
  return rssi_dbm;
}

/* configure cc1101 in receive mode */
void cc1101_rec_mode(void)
{
  uint8_t marcstate;
  CC1101_CMD(SIDLE);       // sets to idle first. must be in
  CC1101_CMD(SRX);         // writes receive strobe (receive mode)
  marcstate = 0xFF;        // set unknown/dummy state value
  // Bounded wait for the radio to reach an RX state (0x0D/0x0E/0x0F).
  // Without a timeout a wedged radio state (e.g. 0x11 RXFIFO_OVERFLOW) would
  // spin here forever while feeding the watchdog - hanging the whole firmware
  // with no reboot. Cap the wait and attempt a FIFO flush + re-strobe to
  // recover; if that still fails, return so the caller's GDO0 wait times out
  // gracefully instead of hanging.
  uint16_t spin = 0;
  const uint16_t kMaxSpin = 20000; // ~50-100ms of tight SPI polling
  bool recovered_once = false;
  while ((marcstate != 0x0D) && (marcstate != 0x0E) && (marcstate != 0x0F)) // 0x0D = RX
  {
    marcstate = halRfReadReg(MARCSTATE_ADDR); // read out state of cc1100 to be sure in RX
    FEED_WDT();                               // Avoid soft WDT while waiting for RX state
    if (++spin >= kMaxSpin)
    {
      if (!recovered_once)
      {
        // First timeout: try to unwedge the radio (flush RX FIFO, re-strobe RX).
        recovered_once = true;
        spin = 0;
        echo_debug(1, "[CC1101] WARNING: radio stuck in state 0x%02X while entering RX - flushing and retrying\n", marcstate & 0x1F);
        CC1101_CMD(SIDLE);
        CC1101_CMD(SFRX); // flush RX FIFO (clears RXFIFO_OVERFLOW)
        CC1101_CMD(SRX);
        marcstate = 0xFF;
        continue;
      }
      // Second timeout: give up so the caller can fail this read gracefully.
      echo_debug(1, "[CC1101] ERROR: radio failed to enter RX (last state 0x%02X) - aborting receive\n", marcstate & 0x1F);
      return;
    }
  }
}

// Diagnostic: the RADIAN frame length is not assumed. Scan every candidate
// total length L and report where a CRC-16/KERMIT trailer actually closes.
// The authoritative convention (proven against the reference Make_Radian_Master_req
// and the wiki's known-good master frame) is that the CRC covers bytes [0..L-3],
// i.e. it INCLUDES the length byte, and the 2 CRC bytes sit at [L-2],[L-1].
// For comparison it also tests the legacy convention that skips byte 0 (which is
// what validate_radian_crc currently does) and both trailer byte orders, so a
// clean capture tells us both the true frame length and the correct convention.
static void crc_boundary_search(const uint8_t *buf, int size)
{
  if (buf == NULL || size < 6)
  {
    echo_debug(debug_out, "[CRC-SCAN] Only %d decoded bytes - too few to search\n", size);
    return;
  }

  int matches = 0;
  for (int L = 6; L <= size; L++)
  {
    const uint16_t trailer_be = ((uint16_t)buf[L - 2] << 8) | buf[L - 1];
    const uint16_t trailer_le = ((uint16_t)buf[L - 1] << 8) | buf[L - 2];
    const uint16_t crc_incl = radian_crc_kermit(&buf[0], (size_t)(L - 2)); // includes length byte [0]
    const uint16_t crc_excl = radian_crc_kermit(&buf[1], (size_t)(L - 3)); // legacy: skips byte [0]

    if (crc_incl == trailer_be)
      echo_debug(debug_out, "[CRC-SCAN] MATCH len=%d  incl-byte0  BE-trailer  (len byte[0]=%u)\n", L, buf[0]);
    else if (crc_incl == trailer_le)
      echo_debug(debug_out, "[CRC-SCAN] MATCH len=%d  incl-byte0  LE-trailer  (len byte[0]=%u)\n", L, buf[0]);
    else if (crc_excl == trailer_be)
      echo_debug(debug_out, "[CRC-SCAN] MATCH len=%d  legacy(excl-byte0)  BE-trailer  (len byte[0]=%u)\n", L, buf[0]);
    else if (crc_excl == trailer_le)
      echo_debug(debug_out, "[CRC-SCAN] MATCH len=%d  legacy(excl-byte0)  LE-trailer  (len byte[0]=%u)\n", L, buf[0]);
    else
      continue;
    matches++;
  }

  if (matches == 0)
    echo_debug(debug_out, "[CRC-SCAN] No CRC boundary in %d decoded bytes (frame corrupt, or longer than captured)\n", size);
  else
    echo_debug(debug_out, "[CRC-SCAN] %d candidate boundary/boundaries found across %d decoded bytes\n", matches, size);
}

static bool validate_radian_crc(const uint8_t *decoded_buffer, size_t size)
{
  if (size < 4)
  {
    echo_debug(1, "[ERROR] Decoded frame too small for CRC validation (size=%u)\n", size);
    return false;
  }

  // Call out truncation separately. radian_validate_crc() rejects these too, but the
  // generic "CRC failed" message sends people looking at the frequency or the aerial when
  // the real symptom is that the capture stopped before the CRC trailer arrived.
  const uint8_t length_field = decoded_buffer[0];
  if (length_field != 0 && (size_t) length_field > size)
  {
    echo_debug(1,
               "[ERROR] Frame truncated: length byte claims %u bytes, only %u decoded - the CRC trailer was never received, discarding\n",
               (unsigned)length_field, (unsigned)size);
    return false;
  }

  const bool crc_ok = radian_validate_crc(decoded_buffer, size);
  if (!crc_ok)
  {
    echo_debug(1, "[ERROR] RADIAN CRC validation failed - discarding frame\n");
    echo_debug(1, "[DEBUG] Frame bytes [0-31]: ");
    show_in_hex_one_line(decoded_buffer, (size < 32) ? size : 32);
    return false;
  }

  return crc_ok;
}

struct tmeter_data parse_meter_report(uint8_t *decoded_buffer, uint8_t size)
{
  struct tmeter_data data;
  memset(&data, 0, sizeof(data)); // Initialize all fields to zero

  struct radian_primary_data primary;
  if (!radian_parse_primary_data(decoded_buffer, size, &primary))
  {
    if (size < RADIAN_40_PRIMARY_MIN_SIZE)
    {
      echo_debug(1, "[ERROR] Buffer too small for meter data (size=%d, need>=%u)\n", size, (unsigned)RADIAN_40_PRIMARY_MIN_SIZE);
    }
    echo_debug(1, "[ERROR] Invalid primary meter fields - discarding frame\n");
    // The frame itself was intact (CRC passed); only its contents were rejected.
    data.failure = ReadFailure::ParseRejected;
    return data;
  }

  // Volume, counter, battery and wake hours, read through the field table in
  // radian_parser.h.
  data.volume = (int)primary.volume;
  data.reads_counter = primary.reads_counter;
  // 0xFF is the battery past its expected life, not "not reported" (#170,
  // protocol section 10): 0 months left.
  data.battery_left = primary.battery_left == RADIAN_BATTERY_PAST_LIFE ? 0 : primary.battery_left;
  if (primary.battery_left == RADIAN_BATTERY_PAST_LIFE)
  {
    LOG_W("everblu_meter", "[METER] Meter reports its battery past its expected life (0xFF): 0 months left");
  }
  data.time_start = primary.time_start;
  data.time_end = primary.time_end;
  data.pulse_value = primary.pulse_value;
  data.has_pulse_value = primary.has_pulse_value;
  data.history_available = primary.history_available;

  // Alarms, leak, backflow and the meter ID (#197). Never gates the reading.
  // meter_type carries the meter ID read the right way round (protocol 6.4);
  // before #197 it held bytes 32 to 42 read forwards.
  struct radian_reply_status status;
  radian_parse_reply_status(decoded_buffer, size, &status);
  snprintf(data.meter_type, sizeof(data.meter_type), "%s", status.meter_id);
  data.diagnostic_word = status.diagnostic_word;
  data.leak_threshold = status.leak_threshold;
  data.battery_past_life = primary.battery_left == RADIAN_BATTERY_PAST_LIFE;
  data.has_tail = status.has_tail;
  data.leak_days = status.leak_days;
  data.backflow_index = status.backflow_index;

  // Meter real-time clock, decoded per the RADIAN reference field map
  // (display_meter_report), logged with the meter ID for diagnostics. These
  // extras never gate acceptance of the reading.
  if (primary.clock_valid)
  {
    echo_debug(debug_out,
               "[CC1101] Meter clock %02u/%02u/20%02u %02u:%02u:%02u id='%s'\n",
               primary.clock_day, primary.clock_month, primary.clock_year,
               primary.clock_hour, primary.clock_minute, primary.clock_second,
               data.meter_type);
    snprintf(data.meter_time, sizeof(data.meter_time), "20%02u-%02u-%02u %02u:%02u:%02u",
             primary.clock_year, primary.clock_month, primary.clock_day,
             primary.clock_hour, primary.clock_minute, primary.clock_second);
  }
  else if (primary.clock_unset)
  {
    LOG_W("everblu_meter", "[METER] Meter clock not set (year 0, weekday 0): wake window not corrected for clock error");
  }

  // Extract extended data if buffer is large enough
  if (size >= radian_field_end(radian_40_field(Radian40Field::InterrogationCounter)))
  { // Battery, wake hours and read counter were all decoded
    // Values already validated by radian_parse_primary_data.
  }
  else
  {
    echo_debug(1, "[WARN] Buffer size %d < %u, extended data unavailable\n", size,
               (unsigned)radian_field_end(radian_40_field(Radian40Field::InterrogationCounter)));
  }

  // Extract up to 13 months of historical volume data if buffer is large enough.
  // The monthly indexes are cumulative readings at the end of each month, oldest
  // first (field table in radian_parser.h). A full 124-byte frame carries 13.
  if (size >= RADIAN_40_HISTORY_MIN_SIZE)
  { // radian_parse_monthly_history() reads 12 or 13 months from here
    constexpr RadianField MONTHLY = radian_40_field(Radian40Field::MonthlyIndexes);
    int available_bytes = size - MONTHLY.offset;
    int num_values = radian_parse_monthly_history(decoded_buffer, size, data.history);

    if (num_values > 0)
    {
      data.history_available = true;
      // Remove leading newline so ESPHome logs stay single-line per entry
      echo_debug(debug_out, "[CC1101] Extracting historical data from buffer (size=%d):\n", size);
      echo_debug(debug_out, "[CC1101] Starting at byte %d: %d bytes available, %d complete values\n",
                 MONTHLY.offset, available_bytes, num_values);

      for (int i = 0; i < num_values; i++)
      {
        int offset = MONTHLY.offset + (i * MONTHLY.size);
        echo_debug(debug_out, "  Month -%02d [bytes %3d-%3d]: %02X %02X %02X %02X = %u L\n",
                   num_values - i, offset, offset + 3,
                   decoded_buffer[offset], decoded_buffer[offset + 1],
                   decoded_buffer[offset + 2], decoded_buffer[offset + 3],
                   data.history[i]);
      }

      echo_debug(debug_out, "[CC1101] Extracted %d historical values: %u L (oldest) → %u L (newest)\n",
                 num_values, data.history[0], data.history[num_values - 1]);

      // --- Sanity checks on historical data ---------------------------------
      // We only perform light-touch validation here to catch clearly bogus
      // frames (e.g. huge jump to billions of litres on a domestic meter).
      // If the history fails validation we *keep* the main reading (liters,
      // battery, window, etc.) but mark history as unavailable so that the
      // caller can still use the primary data while ignoring the corrupted
      // historical block.
      //
      // A monthly index of 0 is a month the meter did not record (protocol 6.4),
      // so the checks below compare recorded months only.
      uint32_t recorded[RADIAN_40_HISTORY_MONTHS];
      const int num_recorded = radian_recorded_months(data.history, num_values, recorded);

      bool history_ok = true;

      // 1) Volumes must be non-decreasing (meter is cumulative)
      for (int i = 1; i < num_recorded; i++)
      {
        if (recorded[i] < recorded[i - 1])
        {
          echo_debug(1, "[ERROR] Historical volume decreased at recorded month %d (%u -> %u) - marking history invalid\n",
                     i, recorded[i - 1], recorded[i]);
          history_ok = false;
          break;
        }
      }

      // 2) Guard against absurd per-month usage spikes. We use a very generous
      //     upper bound so that only clearly corrupt frames are rejected.
      if (history_ok && num_recorded > 1)
      {
        const uint32_t MAX_REASONABLE_USAGE = 500000000UL; // 500M L/month
        for (int i = 1; i < num_recorded; i++)
        {
          uint32_t delta = recorded[i] - recorded[i - 1];
          if (delta > MAX_REASONABLE_USAGE)
          {
            echo_debug(1, "[ERROR] Historical usage spike at recorded month %d (delta=%u L) - marking history invalid\n",
                       i, delta);
            history_ok = false;
            break;
          }
        }
      }

      // 3) Cross-check newest recorded month against current meter reading.
      //    History should never greatly exceed the current reading because
      //    each entry is a past snapshot of the same counter. An index of 0
      //    is a reading too, so it is checked like any other.
      if (history_ok && num_recorded > 0)
      {
        uint32_t newest = recorded[num_recorded - 1];
        if (newest > (uint32_t)data.volume)
        {
          uint32_t diff = newest - data.volume;
          // Allow a small tolerance for off-by-one / rounding, but reject
          // obviously impossible values.
          const uint32_t MAX_FORWARD_TOLERANCE = 1000000UL; // 1M unit tolerance (liters for water, or internal units for gas)
          if (diff > MAX_FORWARD_TOLERANCE)
          {
            echo_debug(1, "[ERROR] Newest history value (%u) exceeds current volume (%u) by %u units - marking history invalid\n",
                       newest, data.volume, diff);
            history_ok = false;
          }
        }
      }

      if (!history_ok)
      {
        data.history_available = false;
        memset(data.history, 0, sizeof(data.history));
        echo_debug(1, "[WARN] Discarded corrupted historical block while keeping primary meter fields\n");
      }

      // 4) Plausibility guard on the current reading versus its own history.
      //    Reject the whole frame when the implied current-month usage exceeds
      //    100x the largest historical monthly usage - a corrupted current
      //    volume shows up as an absurd jump relative to the meter's history.
      //    Skipped automatically when history is insufficient/unreliable (see
      //    radian_reading_within_history_bounds()).
      if (history_ok &&
          !radian_reading_within_history_bounds((uint32_t)data.volume, data.history, num_values, 100UL))
      {
        echo_debug(1, "[ERROR] Current-month usage exceeds 100x the largest historical monthly usage - discarding reading\n");
        memset(&data, 0, sizeof(data));
        // An index of 0 is a reading, so the discard must carry a failure.
        data.failure = ReadFailure::ParseRejected;
        return data;
      }
    }
  }
  else
  {
    data.history_available = false;
    echo_debug(debug_out, "[CC1101] Buffer size %d < %u, historical data unavailable\n", size,
               (unsigned)RADIAN_40_HISTORY_MIN_SIZE);
  }

  return data;
}

// Function: decode_4bitpbit_serial
// Description: Decodes the 4x-oversampled RADIAN receive stream to extract raw data bytes.
//
// RADIAN Protocol Serial Encoding:
// ---------------------------------
// Plain NRZ at 2.4 kbps (no Manchester). Each data byte is transmitted with:
// - 1 start bit (0)
// - 8 data bits (LSB first)
// - stop bits (1): the meter sends 2 plus a short idle; we send 3
//
// The receiver samples at 9.6 kbps, so each bit on air arrives as about four
// equal samples. The oversampling is ours, not part of the signal.
//
// This function:
// 1. Detects bit polarity changes to identify logical bits
// 2. Counts consecutive same-polarity samples (should be ~4 per bit)
// 3. Extracts data bits and discards start/stop bits
// 4. Reverses bit order (LSB first → MSB first for normal byte representation)
//
// Remove the start- and stop-bits in the bitstream (each bit is ~4 samples)
// 01234567 ###01234 567###01 234567## #0123456 (# -> Start/Stop bit)
// is decoded to:
// 76543210 76543210 76543210 76543210
// Note: this wrapper always passes MAX_DECODED_SIZE (200) as the output-buffer
// limit, so decoded_buffer must be at least 200 bytes (see the static
// meter_data[200] caller); the decode stops early if that limit is reached.
//
// The core bit-recovery algorithm lives in radian_decode_4bitpbit()
// (src/core/radian_decoder.cpp) so that a single, platform-neutral
// implementation is shared by the firmware and the native hex_decoder tool
// (see issue #118). This function is a thin Arduino-side wrapper that keeps
// the firmware-specific concerns - watchdog feeding and debug diagnostics -
// around the pure decode.
uint8_t decode_4bitpbit_serial(uint8_t *rxBuffer, int l_total_byte, uint8_t *decoded_buffer)
{
  // Maximum decoded buffer size (matches the static meter_data[200] caller
  // buffer; a conservative estimate of input bytes / 4).
  const int MAX_DECODED_SIZE = 200;

  // Feed the watchdog before and after the decode. The decode itself is a
  // tight in-memory loop that completes well within the watchdog window for
  // the ~1000-byte oversampled frames seen in practice, so a single feed on
  // each side is sufficient to keep the SDK/WiFi task serviced.
  FEED_WDT();

  uint8_t dest_byte_cnt =
      radian_decode_4bitpbit(rxBuffer, l_total_byte, decoded_buffer, MAX_DECODED_SIZE);

  FEED_WDT();

  if (dest_byte_cnt == 0)
  {
    // radian_decode_4bitpbit() returns 0 when the frame quality is too low
    // (too many framing errors relative to decoded byte count).
    echo_debug(debug_out, "[ERROR] Decode quality too low or empty frame - discarding\n");
  }
  else
  {
    echo_debug(debug_out, "[CC1101] Decoded %u bytes from %d raw bytes\n", dest_byte_cnt, l_total_byte);
  }

  return dest_byte_cnt;
}

/*
   Function: receive_radian_frame
   Description: Receives a RADIAN protocol frame using a two-stage sync detection approach.

   This function implements the RADIAN protocol's unique frame reception strategy:

   Stage 1: Initial Sync Detection (2.4 kbps)
   ------------------------------------------
   - Configures CC1101 to detect sync pattern 0x5550 (01010101 01010000)
   - This is the preamble/sync that precedes the actual data
   - Uses standard data rate (2.4 kbps) for reliable sync detection
   - Waits for GDO0 pin to go high (indicates sync word detected)

   Stage 2: Frame Start and Data Reception (9.6 kbps with 4x oversampling)
   -----------------------------------------------------------------------
   - Reconfigures CC1101 to detect 0xFFF0 (11111111 11110000)
   - This pattern marks the end of sync and the start bit of the first data byte
   - Switches to 4x data rate (9.6 kbps) to capture multiple samples per bit
   - Receives the full frame into the buffer
   - Uses decode_4bitpbit_serial() to extract actual data from oversampled stream

   Why 4x Oversampling (9.6 kbps for 2.4 kbps data)?
   ================================================
   The meter officially transmits at 2400 baud, but the actual demodulation requires
   4x oversampling for several critical reasons:

   1. BIT BOUNDARY IDENTIFICATION
      - At 2400 baud with 26MHz crystal, each bit is ~10,800 clock cycles
      - Phase errors and jitter can cause misalignment
      - 4x oversampling provides 4 decision points per bit
      - Decoder can interpolate correct bit boundaries

   2. NOISE AND INTERFERENCE IMMUNITY
      - 433.82 MHz ISM band has other devices (fencing, doorbells, etc.)
      - 4 samples per bit allow voting/filtering logic
      - Reduces false edge detection from RF noise
      - Improves packet error rate significantly

   3. FREQUENCY OFFSET TOLERANCE
      - Meter oscillator may have ±50 ppm tolerance
      - With 2400 baud: Each bit ~417 µs, offset could be ±20 µs per bit
      - 4x oversampling: Each sample ~104 µs, 20 µs offset is manageable
      - Decoder can track frequency drift across the frame

   4. PHASE ALIGNMENT
      - Multiple clock domains (ESP8266 26MHz vs meter oscillator)
      - Phase differences accumulate over ~1000+ bit frame
      - Extra samples allow locking to true bit edges
      - Prevents cumulative timing errors

   EMPIRICAL VALIDATION (January 1, 2026)
   ======================================
   Dredzik suggested removing 4x oversampling (native 2.4 kbps RX throughout).
   Test result: FAILED - Sync detected but frame reception timed out on all 5 attempts.

   Conclusion: 4x oversampling is NOT redundant optimization-it is essential.
   See docs/archive/DREDZIK_IMPROVEMENTS_TEST_RESULTS.md for complete test details.

   Technical Details:
   - MDMCFG4 register controls both RX bandwidth (58 kHz) and effective data rate
   - MDMCFG3 nominally labeled "2.4 kbps" but actual rate set by MDMCFG4 value
   - decode_4bitpbit_serial() expects 4 FSK/samples per original data bit
   - Changing to 2.4 kbps RX breaks the ratio needed for proper decoding

   Meter Hardware Details:
   - Device: Itron EverBlu Cyble Enhanced
   - Serial: 2020-0123456
   - Frequency: 433.82 MHz ±0.05 ppm
   - Modulation: 2-FSK with 5 kHz shift
   - Preamble: 0x55 repeated (01010101...)
   - Sync: 0x5550 (stage 1) → 0xFFF0 (stage 2)

   References:
   - Datasheet: docs/datasheets/maison-simon/water-counter-wiki-summary.md
   - Test Results: docs/archive/DREDZIK_IMPROVEMENTS_TEST_RESULTS.md (Improvement #4)

   Parameters:
   - size_byte: Expected size of the decoded frame (before serial encoding)
   - rx_tmo_ms: Receive timeout in milliseconds
   - rxBuffer: Buffer to store received raw data
   - rxBuffer_size: Size of the receive buffer
   - follow_length: Size the capture from the frame's own length byte, from
     the acknowledgement's 18 bytes up to size_byte; size_byte is then the
     longest frame expected (#198). A length outside that range is taken as
     noise and the capture stays sized for size_byte.

   Returns:
   - Number of bytes received (raw, encoded data)
   - 0 if timeout or reception failed

   Note: The received data is 4x larger than the decoded size due to oversampling
   and needs to be processed by decode_4bitpbit_serial() to extract actual data.
*/
int receive_radian_frame(int size_byte, int rx_tmo_ms, uint8_t *rxBuffer, int rxBuffer_size, int8_t *frequency_estimate = nullptr,
                         bool follow_length = false)
{
  uint8_t l_byte_in_rx = 0;
  uint16_t l_total_byte = 0;
  // The capture is sized for 12 bits per byte (1 start + 8 data + 3 stop, as in
  // encode2serial_1_3). The meter itself sends about 11.26 bit times per byte
  // (2 stop bits plus a short idle), so 12 leaves a margin. The previous
  // (8 + 3) = 11-bit estimate under-counted the raw capture length, so the hard
  // cap l_expected_bytes stopped ~60 raw bytes early and the last ~4 decoded
  // bytes (13th history month + CRC trailer) were lost. (8 + 4) = 12 bits sizes
  // the capture to cover the whole frame.
  uint16_t l_radian_frame_size_byte = ((size_byte * (8 + 4)) / 8) + 1;
  int l_tmo = 0;
  int l_Rssi_dbm;
  uint8_t l_lqi, l_freq_est;

  echo_debug(debug_out, "[RX] size_byte=%d  l_radian_frame_size_byte=%d\n", size_byte, l_radian_frame_size_byte);

  if (l_radian_frame_size_byte * 4 > rxBuffer_size)
  {
    echo_debug(debug_out, "buffer too small\n");
    return 0;
  }
  CC1101_CMD(SFRX);
  // Switch GDO2 to the RX FIFO threshold / end-of-packet signal for this receive
  // phase (IOCFG2 = 0x01). The Stage 2 drain loop uses it to skip RXBYTES SPI reads
  // until the FIFO has buffered a worthwhile chunk. The next TX phase restores 0x02.
  if (GET_GDO2_PIN() >= 0)
    halRfWriteReg(IOCFG2, IOCFG2_RX_FIFO_THR_OR_EOP);
  halRfWriteReg(MCSM1, MCSM1_CCA_ALWAYS_RX);       // CCA always, RX on exit
  halRfWriteReg(MDMCFG2, MDMCFG2_2FSK_16_16_SYNC); // 2-FSK, 16/16 sync bits
  /* configure to receive beginning of sync pattern */
  halRfWriteReg(SYNC1, SYNC1_PATTERN_55);        // Sync pattern: 0x55
  halRfWriteReg(SYNC0, SYNC0_PATTERN_50);        // Sync pattern: 0x50
  halRfWriteReg(MDMCFG4, MDMCFG4_RX_BW_58KHZ);   // RX BW: 58 kHz
  halRfWriteReg(MDMCFG3, MDMCFG3_DRATE_2_4KBPS); // Data rate: 2.4 kbps
  halRfWriteReg(PKTLEN, 1);                      // Just one byte of sync pattern
  cc1101_rec_mode();

  while ((digitalRead(GET_GDO0_PIN()) == FALSE) && (l_tmo < rx_tmo_ms))
  {
    delay(1);
    l_tmo++;
    if (l_tmo % 50 == 0)
      FEED_WDT(); // Feed watchdog every 50ms
  }
  if (l_tmo < rx_tmo_ms)
  {
    echo_debug(debug_out, "[CC1101] GDO0 triggered at %dms\n", l_tmo);
  }
  else
  {
    echo_debug(debug_out, "[RX] No sync detected before timeout (meter may be asleep/out of range/wrong config)\n");
    return 0;
  }
  while ((l_byte_in_rx == 0) && (l_tmo < rx_tmo_ms))
  {
    delay(5);
    l_tmo += 5; // wait for some byte received
    FEED_WDT(); // Feed watchdog during receive wait
    l_byte_in_rx = (halRfReadReg(RXBYTES_ADDR) & RXBYTES_MASK);
    if (l_byte_in_rx)
    {
      SPIReadBurstReg(RX_FIFO_ADDR, &rxBuffer[0], l_byte_in_rx); // Pull data
      // if (debug_out)show_in_hex_one_line(rxBuffer, l_byte_in_rx);
    }
  }

  if (l_tmo < rx_tmo_ms && l_byte_in_rx > 0)
  {
    echo_debug(debug_out, "[CC1101] First sync pattern received (%d bytes)\n", l_byte_in_rx);
  }
  else
  {
    echo_debug(debug_out, "[RX] Sync detected but no payload bytes before timeout\n");
    return 0;
  }

  l_lqi = halRfReadReg(LQI_ADDR);
  l_freq_est = halRfReadReg(FREQEST_ADDR);
  if (frequency_estimate != nullptr) *frequency_estimate = (int8_t)l_freq_est;
  l_Rssi_dbm = cc1100_rssi_convert2dbm(halRfReadReg(RSSI_ADDR));
  echo_debug(debug_out, "[CC1101] rssi=%d lqi=%u F_est=%d\n", l_Rssi_dbm, l_lqi & 0x7F, (int8_t)l_freq_est);

  fflush(stdout);

  // ========== CRITICAL BAUD RATE EXPLANATION ==========
  // The Itron EverBlu Cyble meter officially transmits at 2400 baud.
  // However, the actual implementation requires 4x oversampling (9600 baud RX)
  // for reliable frame reception. This was empirically validated on 2026-01-01.
  //
  // Why is oversampling necessary?
  // 1. Timing Margin: Provides buffer for bit boundary identification
  // 2. Noise Immunity: Multiple samples per bit enable RF noise filtering
  // 3. Frequency Tolerance: Compensates for oscillator drift/frequency offset
  // 4. Phase Alignment: Helps lock to actual bit edges despite jitter
  //
  // IMPORTANT: 8x Oversampling Does NOT Help
  // =========================================
  // Attempted 8x oversampling (19.2 kbps) on 2026-01-01, but it made results WORSE.
  // Reason: radian_decode_4bitpbit() divides each run of equal samples by four,
  // so it only works at exactly 4 samples per bit. The signal itself is plain
  // NRZ at 2.4 kbps; sampling at 19.2 kbps would need a different decoder.
  //
  // Better approaches to improve frame quality:
  // - Wider RX bandwidth (tradeoff: more noise)
  // - Better sync detection/alignment logic
  // - Improved error correction in decode_4bitpbit_serial()
  // - Adaptive frequency tracking (already implemented)
  // - Multiple consecutive reads with voting
  //
  // See: docs/archive/DREDZIK_IMPROVEMENTS_TEST_RESULTS.md for full details
  // =================================================================

  halRfWriteReg(SYNC1, SYNC1_PATTERN_FF);              // Sync word MSB: 0xFF
  halRfWriteReg(SYNC0, SYNC0_PATTERN_F0);              // Sync word LSB: 0xF0 (frame start marker)
  halRfWriteReg(MDMCFG4, MDMCFG4_RX_BW_58KHZ_9_6KBPS); // RX BW: 58 kHz with 9.6 kbps rate (4x oversampling)
  halRfWriteReg(MDMCFG3, MDMCFG3_DRATE_2_4KBPS);       // Data rate label (controlled by MDMCFG4)
  halRfWriteReg(PKTCTRL0, PKTCTRL0_INFINITE_LENGTH);   // Infinite packet length for variable-size frames
  CC1101_CMD(SFRX);
  cc1101_rec_mode();

  // Reset timing for Stage 2 so the timeout applies only to frame-start and
  // payload reception (Stage 1 already consumed part of the rx_tmo budget).
  l_tmo = 0;
  l_total_byte = 0;
  l_byte_in_rx = 1;
  while ((digitalRead(GET_GDO0_PIN()) == FALSE) && (l_tmo < rx_tmo_ms))
  {
    delay(1);
    l_tmo++;
    if (l_tmo % 50 == 0)
      FEED_WDT(); // Feed watchdog every 50ms
  }
  if (l_tmo < rx_tmo_ms)
  {
    echo_debug(debug_out, "[CC1101] GDO0 triggered for frame start at %dms\n", l_tmo);
  }
  else
  {
    echo_debug(debug_out, "[ERROR] Timeout waiting for GDO0 (frame start)\n");
    return 0;
  }
  // Capture sized from the expected frame (4x oversampled) and, when following
  // the reply's length byte, cut down to that frame once the byte decodes. This
  // reads one frame's worth and returns promptly, which keeps the tight
  // ACK-then-data reply timing the meter expects. (An earlier capture-to-end
  // experiment lingered on noise and broke reads - see git history.)
  uint16_t l_expected_bytes = l_radian_frame_size_byte * 4;
  bool l_use_gdo2 = (GET_GDO2_PIN() >= 0);
  // Enough samples for the length byte (about 3 bytes on air), and the most
  // to wait for it before keeping the size_byte capture.
  const uint16_t l_peek_from = 16;
  const uint16_t l_peek_until = 64;
  bool l_length_known = !follow_length;
  while ((l_total_byte < l_expected_bytes) && (l_tmo < rx_tmo_ms))
  {
    delay(5);
    l_tmo += 5; // wait for some byte received
    if (l_tmo % 50 == 0)
      FEED_WDT(); // Feed watchdog every 50ms during frame receive

    // GDO2 fast path (IOCFG2 = RX FIFO threshold / EOP): while GDO2 is LOW the
    // FIFO is below threshold, so skip the RXBYTES read. The final tail
    // (< threshold) never raises GDO2 under infinite packet length, so resume
    // polling once we are within one threshold of the expected total.
    if (l_use_gdo2 && digitalRead(GET_GDO2_PIN()) == LOW &&
        (l_expected_bytes - l_total_byte) > RX_FIFO_THRESHOLD_BYTES)
    {
      continue; // not enough buffered yet; skip the unnecessary RXBYTES read
    }

    l_byte_in_rx = (halRfReadReg(RXBYTES_ADDR) & RXBYTES_MASK);
    if (l_byte_in_rx)
    {
      // Do not pull more than we expect; excess bytes are noise and would skew
      // the decode. Clamp the burst to the remaining expected length.
      if (l_byte_in_rx + l_total_byte > l_expected_bytes)
        l_byte_in_rx = l_expected_bytes - l_total_byte;

      if (l_byte_in_rx > 0)
      {
        SPIReadBurstReg(RX_FIFO_ADDR, &rxBuffer[l_total_byte], l_byte_in_rx); // Pull data
        l_total_byte += l_byte_in_rx;
      }
    }

    // Variable-length replies: once the length byte is in, capture that frame
    // rather than the longest one expected.
    if (!l_length_known && l_total_byte >= l_peek_from)
    {
      uint8_t l_frame_len = 0;
      if (radian_peek_frame_length(rxBuffer, l_total_byte, &l_frame_len))
      {
        l_length_known = true;
        if (l_frame_len >= RADIAN_ACK_FRAME_LEN && l_frame_len <= size_byte)
        {
          l_expected_bytes = radian_rx_capture_bytes(l_frame_len, (uint8_t)size_byte);
          if (l_expected_bytes < l_total_byte)
            l_expected_bytes = l_total_byte;
        }
        if (debug_out)
          LOG_D("everblu_meter", "[CC1101] Length byte %u: capturing %u raw bytes", (unsigned)l_frame_len, (unsigned)l_expected_bytes);
      }
      else if (l_total_byte >= l_peek_until)
      {
        l_length_known = true;
      }
    }
  }

  if (l_tmo < rx_tmo_ms && l_total_byte > 0)
  {
    echo_debug(debug_out, "[CC1101] Frame received successfully (%d bytes)\n", l_total_byte);
  }
  else
  {
    echo_debug(debug_out, "[ERROR] Timeout or no data received (got %d bytes)\n", l_total_byte);
    return 0;
  }

  /*stop reception*/
  CC1101_CMD(SFRX);
  CC1101_CMD(SIDLE);
  // echo_debug(debug_out,"RAW buffer");
  // show_in_hex_array(rxBuffer,l_total_byte); //16ms for 124b->682b , 7ms for 18b->99byte
  /*restore default registers */
  halRfWriteReg(MDMCFG4, MDMCFG4_RX_BW_58KHZ);    // Restore RX BW: 58 kHz, 2.4 kbps
  halRfWriteReg(MDMCFG3, MDMCFG3_DRATE_2_4KBPS);  // Restore data rate: 2.4 kbps
  halRfWriteReg(PKTCTRL0, PKTCTRL0_FIXED_LENGTH); // Restore fixed packet length
  halRfWriteReg(PKTLEN, 38);                      // Restore packet length
  halRfWriteReg(SYNC1, SYNC1_PATTERN_55);         // Restore sync word MSB: 0x55
  halRfWriteReg(SYNC0, SYNC0_PATTERN_00);         // Restore sync word LSB: 0x00
  return l_total_byte;
}

/*
   RADIAN Protocol Overview:
   ========================
   The RADIAN protocol is used by Itron EverBlu Cyble Enhanced water meters for RF communication.

   Key Protocol Characteristics:
   - Frequency: 433.82 MHz (nominal center frequency)
   - Modulation: 2-FSK (Frequency Shift Keying)
   - Data Rate: 2.4 kbps (sync detection), 9.6 kbps (data reception with 4-bit oversampling)
   - Deviation: ±5.157 kHz
   - Sync Pattern: 0x5550 (for initial sync) / 0xFFF0 (for frame start detection)
   - Packet Structure: Variable length with start/stop bits (serial-like encoding)

   Communication Sequence:
   -----------------------
   1. Wake-Up Phase (WUP):
      - Master sends ~2 seconds of 0x55 bytes to wake up the meter
      - This alerts the meter that a query is coming

   2. Interrogation Frame:
      - Master sends a 130ms interrogation command containing:
        * Meter year and serial number (identification)
        * CRC for error detection
      - Frame uses serial encoding: 1 start bit, 8 data bits, 3 stop bits

   3. Meter Response - Acknowledgement:
      - 43ms of RF noise
      - 34ms of sync pattern (0101...01)
      - 14.25ms of zeros (000...000)
      - 14ms of ones (1111...11111)
      - 83.5ms of acknowledgement data

   4. Meter Response - Data Frame:
      - 50ms of ones
      - 34ms of sync pattern (0101...01)
      - 14.25ms of zeros
      - 14ms of ones
      - 582ms of actual meter data including:
        * Water consumption in liters
        * Read counter
        * Battery life remaining (in months)
        * Wake/sleep schedule (time_start, time_end)
        * Timestamp information

   Data Encoding:
   --------------
   Plain NRZ at 2.4 kbps (no Manchester). The receiver samples at 9.6 kbps,
   so each bit arrives as about four equal samples; that oversampling is a
   receiver technique, not part of the signal.

   Serial Frame Format:
   - Start bit: 0 (1 bit)
   - Data: LSB first (8 bits)
   - Stop bits: 1s (the meter sends 2 plus a short idle; we send 3)

   The decode_4bitpbit_serial() function recovers the original bytes from the samples.
*/

/*
   scenario_releve (Reading Scenario Timeline):
   ============================================
   2000ms : WUP (Wake-Up Pattern) - continuous 0x55 bytes
   130ms  : Interrogation frame from master ______------|...............-----
   43ms   : RF noise
   34ms   : Sync pattern 0101...01
   14.25ms: Zeros 000...000
   14ms   : Ones 1111...11111
   83.5ms : Acknowledgement data
   50ms   : Ones 1111...11111
   34ms   : Sync pattern 0101...01
   14.25ms: Zeros 000...000
   14ms   : Ones 1111...11111
   582ms  : Full meter data (liters, battery, counter, schedule, etc.)

   Note: The master (this code) should normally send an acknowledgement back to the meter,
   but for read-only operation, this is not required.
*/

// A checked acknowledgement from the meter that was asked (protocol section 3).
static bool is_ack_from_meter(const uint8_t *frame, uint8_t size, uint8_t meter_year, uint32_t meter_serial)
{
  return radian_validate_crc(frame, size) && radian_reply_kind(frame, size) == RadianReplyKind::Ack &&
         radian_frame_is_from_meter(frame, size, meter_year, meter_serial);
}

// Write the rest of a request that did not fit in the room the drain wait
// leaves, as the TX FIFO drains. False if the FIFO ran dry or never made room.
static bool write_request_rest(uint8_t *rest, uint8_t len)
{
  for (uint8_t wait_count = 0; wait_count < 100; wait_count++) // ~500 ms
  {
    const uint8_t txbytes_reg = halRfReadReg(TXBYTES_ADDR);
    if (txbytes_reg & 0x80)
      return false; // TXFIFO_UNDERFLOW
    if (64 - (txbytes_reg & 0x7F) >= len)
    {
      SPIWriteBurstReg(TX_FIFO_ADDR, rest, len);
      return true;
    }
    delay(5);
    if (wait_count % 10 == 9)
      FEED_WDT();
  }
  return false;
}

// One exchange with the meter: the wake-up and the request, then the
// acknowledgement and data windows. On success reply holds the CRC-checked
// frame (reply_size decoded bytes; its length byte says where it ends). The
// caller checks what kind of frame it is and which meter sent it.
static ReadFailure radian_exchange(uint8_t meter_year, uint32_t meter_serial, RadianRequest request,
                                   uint8_t *&reply, uint8_t &reply_size, int8_t &data_frequency_estimate)
{
  // Avoid leading newline so ESPHome log doesn't emit an empty line first
  echo_debug(1, "[METER] Starting meter read sequence...\n");
  uint8_t marcstate = 0xFF;
  uint8_t wupbuffer[] = {0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55, 0x55};
  uint8_t wup2send = wakeup_blocks_for_ms(_wakeup_duration_ms);
  const uint16_t tx_loop_limit = cc1101_tx_loop_limit(wup2send);
  uint16_t tmo = 0;
  static uint8_t rxBuffer[1500]; // Make static to avoid stack overflow
  int rxBuffer_size;
  static uint8_t meter_data[300]; // Make static to avoid stack overflow
  uint8_t meter_data_size = 0;

  memset(rxBuffer, 0, sizeof(rxBuffer));     // Clear static buffer
  memset(meter_data, 0, sizeof(meter_data)); // Clear static buffer

  uint8_t txbuffer[100];
  const int txlen = Make_Radian_Request(txbuffer, request, meter_year, meter_serial, _tx_stop_bits);
#ifdef EVERBLU_NATIVE_REAL_CC1101
  if (cc1101_test_change_request != nullptr)
    cc1101_test_change_request(txbuffer, txlen);
#endif

  // Read-only guard: the buffer is checked here, before the radio is touched,
  // and is not changed again before it goes to the TX FIFO. Anything that is
  // not an allowed read request is never transmitted.
  if (!radian_send_allowed_encoded(txbuffer, (size_t)txlen, _tx_stop_bits))
  {
    LOG_E("everblu_meter", "[METER] Send guard refused the request, nothing sent (firmware bug)");
    return ReadFailure::SendRefused;
  }

  echo_debug(1, "[METER] Transmitting wake-up + interrogation (Year=%d, Serial=%lu, wake-up %u ms, %u stop bits)...\n",
             meter_year, (unsigned long)meter_serial, (unsigned)_wakeup_duration_ms, (unsigned)_tx_stop_bits);

  // === Critical: Reset radio state before TX ===
  // If the radio is stuck in RXFIFO_OVERFLOW (0x11) or any non-IDLE state from
  // a previous cycle, STX will be ignored. Force IDLE and flush both FIFOs.
  CC1101_CMD(SIDLE); // Force radio to IDLE (required before flushing FIFOs)
  delay(1);          // Brief settle time
  CC1101_CMD(SFRX);  // Flush RX FIFO (clears RXFIFO_OVERFLOW state)
  CC1101_CMD(SFTX);  // Flush TX FIFO (clears any stale data / TXFIFO_UNDERFLOW)
  delay(1);          // Brief settle time after flush
  echo_debug(debug_out, "[CC1101] Pre-TX reset: IDLE + FIFO flush complete\n");

  // Ensure GDO2 signals the TX FIFO threshold for this transmit phase. A previous
  // receive_radian_frame() call may have left IOCFG2 set to the RX threshold (0x01).
  if (GET_GDO2_PIN() >= 0)
    halRfWriteReg(IOCFG2, IOCFG2_TX_FIFO_THR);

  // Restore the 2.4 kbps data rate for this transmit phase. receive_radian_frame()
  // reprograms MDMCFG4 to MDMCFG4_RX_BW_58KHZ_9_6KBPS (0xF8) for its 4x-oversampled
  // RX stage, which raises the data-rate exponent to 9.6 kbps. cc1101_init() leaves
  // MDMCFG4 at the 2.4 kbps value, so the FIRST read after boot transmits correctly,
  // but every subsequent read would otherwise inherit the stale 9.6 kbps rate and
  // clock the wake-up burst out 4x too fast - draining the pre-filled TX FIFO in
  // ~47ms and triggering TXFIFO_UNDERFLOW after ~60ms instead of the full ~2s burst.
  // Only the DRATE_E (low) nibble of MDMCFG4 sets the data rate; the upper CHANBW
  // nibble is RX-only, so preserve it via read-modify-write and rewrite just the
  // low nibble to the 2.4 kbps exponent. This makes every attempt transmit at 2.4 kbps.
  // See: https://github.com/genestealer/everblu-meters-esp8266-improved/issues/127
  uint8_t mdmcfg4 = halRfReadReg(MDMCFG4);
  mdmcfg4 = (mdmcfg4 & 0xF0) | (MDMCFG4_RX_BW_270KHZ & 0x0F); // DRATE_E -> 2.4 kbps
  halRfWriteReg(MDMCFG4, mdmcfg4);               // TX data rate exponent: 2.4 kbps
  halRfWriteReg(MDMCFG3, MDMCFG3_DRATE_2_4KBPS); // TX data rate mantissa: 2.4 kbps

  halRfWriteReg(MDMCFG2, MDMCFG2_NO_PREAMBLE_SYNC);  // No preamble/sync for WUP
  halRfWriteReg(PKTCTRL0, PKTCTRL0_INFINITE_LENGTH); // Infinite packet length

  // Pre-fill FIFO to near capacity before starting TX.
  // A fuller FIFO provides much larger buffer (~186ms vs ~27ms) against
  // yield()/delay() latency in ESPHome where background tasks (WiFi, API
  // server, OTA, logger, mDNS) steal CPU time during each yield() call.
  // CC1101 TX FIFO is 64 bytes; fill up to 56 bytes (7 x 8-byte WUP buffers).
  {
    int prefill = (wup2send > 7) ? 7 : wup2send;
    for (int i = 0; i < prefill; i++)
    {
      SPIWriteBurstReg(TX_FIFO_ADDR, wupbuffer, 8);
      wup2send--;
    }
  }
  CC1101_CMD(STX);                          // sends the data store into transmit buffer over the air
  delay(10);                                // to give time for calibration
  marcstate = halRfReadReg(MARCSTATE_ADDR); // to  update 	CC1101_status_state
  echo_debug(debug_out, "MARCSTATE : raw:0x%02X  0x%02X free_byte:0x%02X sts:0x%02X sending %u ms WUP...\n", marcstate, marcstate & 0x1F, CC1101_status_FIFO_FreeByte, CC1101_status_state, (unsigned)_wakeup_duration_ms);
  // Ensure we actually enter TX before starting the WUP/data feeding loop.
  // Sometimes after STX, the radio needs a brief extra moment to transition.
  if (CC1101_status_state != 0x02)
  {
    uint8_t spin = 0; // up to ~100ms
    while (CC1101_status_state != 0x02 && spin < 10)
    {
      FEED_WDT();
      delay(10);
      marcstate = halRfReadReg(MARCSTATE_ADDR); // refresh status to update CC1101_status_state
      spin++;
    }
  }
  while ((CC1101_status_state == 0x02) && (tmo < tx_loop_limit)) // in TX
  {
    // Feed watchdog to prevent reset during long operations (every ~10ms in this loop)
    FEED_WDT();

    if (wup2send)
    {
      if (wup2send < 0xFF)
      {
        if (GET_GDO2_PIN() >= 0)
        {
          // GDO2 configured: asserts HIGH when TX FIFO >= 25 bytes (FIFOTHR_FIFO_THR_25_40).
          // Only refill when GDO2 de-asserts LOW (FIFO below threshold, >= 40 free bytes).
          // This replaces the stale CC1101_status_FIFO_FreeByte check + fixed delay(20) with
          // a real-time hardware signal, preventing underflows under ESPHome scheduler load.
          if (digitalRead(GET_GDO2_PIN()) == LOW)
          {
            // Safety guard: GDO2 LOW should mean the FIFO is below threshold (>= 40 free
            // bytes). A miswired / stuck-LOW GDO2 would otherwise let this loop write
            // unconditionally and overflow the 64-byte TX FIFO. Confirm real free space
            // via TXBYTES before writing, and abort on an existing underflow.
            uint8_t txbytes_reg = halRfReadReg(TXBYTES_ADDR);
            if (txbytes_reg & 0x80)
            {
              marcstate = halRfReadReg(MARCSTATE_ADDR); // refresh so the post-loop abort check/diagnostics are accurate
              break;                                    // TXFIFO_UNDERFLOW already occurred
            }
            if ((txbytes_reg & 0x7F) <= 56) // room for the 8-byte WUP buffer
            {
              SPIWriteBurstReg(TX_FIFO_ADDR, wupbuffer, 8);
              wup2send--;
            }
            // else: GDO2 claims below-threshold but FIFO is nearly full (stuck-LOW miswire) - skip
          }
          // else: FIFO still above threshold - skip write this iteration
        }
        else
        {
          // Fallback: use SPI status byte FIFO level (may be stale by one transaction).
          if (CC1101_status_FIFO_FreeByte <= 10)
          { // this gives 10+20ms from previous frame : 8*8/2.4k=26.6ms  time to send a wupbuffer
            delay(20);
            tmo++;
            tmo++;
          }
          SPIWriteBurstReg(TX_FIFO_ADDR, wupbuffer, 8);
          wup2send--;
        }
      }
    }
    else
    {
      // Wait for TX FIFO to drain enough to fit the 39-byte interrogation frame.
      // Only write when FIFO space is confirmed; skip and retry the outer TX loop if
      // the safety limit fires before the FIFO drains (avoids write with no headroom).
      bool fifo_ready = false;
      if (GET_GDO2_PIN() >= 0)
      {
        // With FIFOTHR_FIFO_THR_25_40: GDO2 de-asserts (LOW) when FIFO < 25 bytes,
        // guaranteeing >= 40 free bytes - safely fits the 39-byte frame.
        // See: https://github.com/genestealer/everblu-meters-esp8266-improved/issues/83
        uint8_t wait_count = 0;
        while (digitalRead(GET_GDO2_PIN()) == HIGH && wait_count < 100) // Safety limit ~500ms
        {
          delay(5);
          wait_count++;
          if (wait_count % 10 == 0)
            FEED_WDT();
        }
        // Final underflow check: if FIFO underflowed during the wait, abort TX loop.
        uint8_t txbytes_reg = halRfReadReg(TXBYTES_ADDR);
        if (txbytes_reg & 0x80)
        {
          marcstate = halRfReadReg(MARCSTATE_ADDR); // refresh so tx_aborted check below is accurate
          break;                                    // TXFIFO_UNDERFLOW already occurred
        }
        // Confirm GDO2 is actually LOW (FIFO drained), not merely timed out with FIFO still full.
        fifo_ready = (digitalRead(GET_GDO2_PIN()) == LOW);
        if (!fifo_ready && wait_count >= 100)
        {
          // GDO2 never went LOW within the safety window. With FIFOTHR_FIFO_THR_25_40 the
          // FIFO drains in well under 500ms, so a persistent HIGH almost always means GDO2
          // is miswired / on the wrong GPIO / not connected. Warn loudly and count it so a
          // wiring fault is not silently misread as "meter asleep / out of range".
          _gdo2_stuck_timeouts++;
          echo_debug(1, "[CC1101] WARNING: GDO2 still HIGH after 500ms (TXBYTES=%u, count=%u) - check GDO2 wiring/pin or set the opt-out (DISABLE_GDO2_FIFO_MANAGEMENT / disable_gdo2_fifo_management)\n",
                     txbytes_reg & 0x7F, _gdo2_stuck_timeouts);
        }
      }
      else
      {
        // Fallback: poll TXBYTES register until <= 25 bytes remain (39 free bytes).
        // See: https://github.com/genestealer/everblu-meters-esp8266-improved/issues/58
        uint8_t wait_count = 0;
        while (wait_count < 100) // Safety limit ~500ms
        {
          uint8_t txbytes_reg = halRfReadReg(TXBYTES_ADDR);
          if (txbytes_reg & 0x80)
            break; // TXFIFO_UNDERFLOW - marcstate check at loop bottom will abort
          uint8_t num_txbytes = txbytes_reg & 0x7F;
          if (num_txbytes <= 25)
          {
            fifo_ready = true; // 64 - 25 = 39 free bytes confirmed
            break;
          }
          delay(5);
          wait_count++;
          if (wait_count % 10 == 0)
            FEED_WDT();
        }
      }
      if (fifo_ready)
      {
        // There is room for 39 bytes, the whole 0x40 request. A longer request
        // goes in two parts, the rest as the FIFO drains.
        const int first = txlen > 39 ? 39 : txlen;
        SPIWriteBurstReg(TX_FIFO_ADDR, txbuffer, (uint8_t)first);
        if (first < txlen && !write_request_rest(txbuffer + first, (uint8_t)(txlen - first)))
          LOG_W("everblu_meter", "[METER] The request was not sent whole: the transmit FIFO had no room in time");
        if (debug_out && 0)
        {
          echo_debug(debug_out, "txbuffer:\n");
          show_in_hex_array(&txbuffer[0], txlen);
        }
        wup2send = 0xFF;
      }
    }
    delay(10);
    tmo++;
    marcstate = halRfReadReg(MARCSTATE_ADDR); // read out state of cc1100 to be sure in IDLE and TX is finished this update also CC1101_status_state
    // echo_debug(debug_out,"%ifree_byte:0x%02X sts:0x%02X\n",tmo,CC1101_status_FIFO_FreeByte,CC1101_status_state);

    // MARCSTATE 0x16 means the TX FIFO has emptied. Once the full wake-up burst
    // and interrogation frame have been clocked out on-air, this is the normal,
    // expected end of transmission - there is simply no more data left to send,
    // so we stop feeding and move on to listen for the meter's reply. This is
    // NOT a code fault. (An unusually early exit here would instead indicate the
    // feeding loop fell behind the 2.4 kbps drain rate, e.g. under heavy
    // background load.)
    if ((marcstate & 0x1F) == 0x16) // TX FIFO drained - end of transmit burst
    {
      echo_debug(1, "[CC1101] Wake-up burst sent; TX FIFO drained at tmo=%d (normal end of transmit)\n", tmo);
      break;
    }
  }

  // A drained TX FIFO (MARCSTATE 0x16) is the normal end of transmit. The only
  // abnormal case here is the loop hitting its timeout WITHOUT the FIFO ever
  // draining, which points to an SPI/feeding problem rather than anything RF.
  // Reaching this point says nothing about whether the meter replied - that is
  // determined below by the ACK/data frames, so any "meter asleep / out of
  // range / run a scan" guidance is deferred until a read actually fails.
  bool tx_fifo_drained = ((marcstate & 0x1F) == 0x16);
  if (tx_fifo_drained)
  {
    echo_debug(1, "[METER] Wake-up/interrogation transmitted in %dms (MARCSTATE=0x%02X)\n", tmo * 10, marcstate & 0x1F);
  }
  else
  {
    echo_debug(1, "[METER] WARNING: TX loop timed out after %dms before the FIFO drained (MARCSTATE=0x%02X); possible SPI/feeding issue\n", tmo * 10, marcstate & 0x1F);
  }
  echo_debug(debug_out, "[CC1101] tmo=%i free_byte:0x%02X sts:0x%02X\n", tmo, CC1101_status_FIFO_FreeByte, CC1101_status_state);
  CC1101_CMD(SIDLE); // Ensure IDLE before flushing (required by CC1101 datasheet)
  CC1101_CMD(SFTX);  // Flush TX FIFO; this clears the status and puts the state machine in IDLE
  // end of transition restore default register
  halRfWriteReg(MDMCFG2, MDMCFG2_2FSK_16_16_SYNC); // Restore: 2-FSK, 16/16 sync bits
  halRfWriteReg(PKTCTRL0, PKTCTRL0_FIXED_LENGTH);  // Restore: fixed packet length

  // delay(30); //43ms de bruit
  /*34ms 0101...01  14.25ms 000...000  14ms 1111...11111  83.5ms de data acquitement*/
  echo_debug(1, "[METER] Waiting for ACK frame (18-byte frame, 150ms timeout)...\n");
  // With debug_cc1101 the acknowledgement is decoded here (quick) and logged
  // after the data frame: logging it now would delay listening for the data.
  uint8_t ack[RADIAN_ACK_FRAME_LEN + 2];
  uint8_t ack_size = 0;
  rxBuffer_size = receive_radian_frame(0x12, 150, rxBuffer, sizeof(rxBuffer));
  if (!rxBuffer_size)
  {
    echo_debug(1, "[METER] No ACK frame received (meter may be asleep/out of range)\n");
    echo_debug(debug_out, "[METER] Meter acknowledgement frame timeout\n");
  }
  else
  {
    echo_debug(1, "[METER] ACK frame received\n");
    if (debug_out)
      ack_size = radian_decode_4bitpbit_to_end(rxBuffer, rxBuffer_size, ack, sizeof(ack));
  }
  // delay(30); //50ms de 111111  , mais on a 7+3ms de printf et xxms calculs
  /*34ms 0101...01  14.25ms 000...000  14ms 1111...11111  582ms de data avec l'index */
  const uint8_t longest_reply = radian_request_longest_reply(request);
  echo_debug(1, "[METER] Waiting for data frame (up to %u bytes, 1000ms timeout)...\n", (unsigned)longest_reply);
  // The capture follows the reply's length byte (#198). When the acknowledgement
  // window missed the acknowledgement, it arrives here instead and the data
  // frame follows it, so listen once more.
  for (uint8_t window = 0; window < 2; window++)
  {
    rxBuffer_size = receive_radian_frame(longest_reply, 1000, rxBuffer, sizeof(rxBuffer), &data_frequency_estimate, true);
    if (!rxBuffer_size)
      break;
    meter_data_size = decode_4bitpbit_serial(rxBuffer, rxBuffer_size, meter_data);
    if (meter_data_size == 0 || meter_data[0] != RADIAN_ACK_FRAME_LEN)
      break;
    // The meter holds mark after its acknowledgement, so decode to the end.
    meter_data_size = radian_decode_4bitpbit_to_end(rxBuffer, rxBuffer_size, meter_data, 200);
    if (window > 0 || !is_ack_from_meter(meter_data, meter_data_size, meter_year, meter_serial))
      break;
    LOG_I("everblu_meter", "[METER] Acknowledgement heard in the data window, listening again for the data frame");
  }
  if (debug_out && ack_size > 0)
  {
    // Separate format strings keep the text in flash on the ESP8266.
    if (is_ack_from_meter(ack, ack_size, meter_year, meter_serial))
      LOG_D("everblu_meter", "[CC1101] Acknowledgement window decoded %u bytes, a valid acknowledgement from this meter:", (unsigned)ack_size);
    else
      LOG_D("everblu_meter", "[CC1101] Acknowledgement window decoded %u bytes, not a valid acknowledgement from this meter:", (unsigned)ack_size);
    show_in_hex_one_line(ack, ack_size);
  }
  if (rxBuffer_size)
  {
    echo_debug(1, "[METER] Data frame received - decoding %d raw bytes...\n", rxBuffer_size);
    if (debug_out)
    {
      // Raw pre-decode oversampled buffer, for offline analysis of the full
      // frame (captured to end of transmission, not a fixed 124-byte window).
      echo_debug(debug_out, "[CC1101] Raw pre-decode RX buffer (%d oversampled bytes):\n", rxBuffer_size);
      show_in_hex_array(rxBuffer, rxBuffer_size);
    }
    // If debug enabled, print the decoded (post-serial-decoding) meter data so we can inspect fields (timestamp etc.)
    echo_debug(1, "[METER] Decoded %d bytes from %d raw bytes\n", meter_data_size, rxBuffer_size);

    // Always show hex dump when debug_cc1101 is enabled for field-level debugging
    if (debug_out)
    {
      echo_debug(debug_out, "[CC1101] Full hex dump of decoded frame (%d bytes):\n", meter_data_size);
      echo_debug(debug_out, "Offset  : Hex Data\n");
      // Show in 16-byte rows with offset markers for easier analysis
      for (int i = 0; i < meter_data_size; i += 16)
      {
        char hex_line[128];
        int line_pos = 0;
        int end_offset = (i + 15 < meter_data_size - 1) ? i + 15 : meter_data_size - 1;
        line_pos += snprintf(hex_line + line_pos, sizeof(hex_line) - line_pos, "[%03d-%03d]: ", i, end_offset);
        int max_j = (i + 16 < meter_data_size) ? i + 16 : meter_data_size;
        for (int j = i; j < max_j; j++)
        {
          line_pos += snprintf(hex_line + line_pos, sizeof(hex_line) - line_pos, "%02X ", meter_data[j]);
        }
        echo_debug(debug_out, "%s\n", hex_line);
      }
      echo_debug(debug_out, "Note: Bytes [18-21]=volume, [31]=battery, [44-45]=wake/sleep, [70-121]=history\n");
    }
    else
    {
      // Even without debug_cc1101, show first 32 bytes for basic troubleshooting
      echo_debug(1, "[METER] First 32 bytes (header + volume field): ");
      show_in_hex_one_line(meter_data, (meter_data_size < 32) ? meter_data_size : 32);
    }

    // Diagnostic: find where a valid CRC actually closes rather than trusting
    // the 0x7C length byte. Reveals the true frame length + CRC convention.
    if (debug_out)
      crc_boundary_search(meter_data, meter_data_size);

    echo_debug(1, "[METER] Validating CRC...\n");
    // Read RSSI now while the channel is still active so we can use it to
    // diagnose the cause of a CRC failure (saturation vs. weak signal).
    int frame_rssi_dbm = cc1100_rssi_convert2dbm(halRfReadReg(RSSI_ADDR));
    if (validate_radian_crc(meter_data, meter_data_size))
    {
      reply = meter_data;
      reply_size = meter_data_size;
      return ReadFailure::None;
    }
    else
    {
      echo_debug(1, "[METER] CRC check failed: a frame was received but arrived corrupted, so this reading was discarded.\n");
      echo_debug(1, "[METER] (diag) decoded %d bytes; see the [CRC-SCAN] lines above (enable debug_cc1101) for the true CRC boundary/length.\n", meter_data_size);
      if (frame_rssi_dbm > -50)
      {
        // Very strong signal: near-field RF saturation is the likely cause.
        // The CC1101 front-end clips when the input exceeds its linear range,
        // producing frames that look valid (correct header bytes) but fail CRC.
        // This is the OPPOSITE of a weak-signal problem.
        echo_debug(1, "[METER] *** NEAR-FIELD SATURATION DETECTED (RSSI=%d dBm) ***\n", frame_rssi_dbm);
        echo_debug(1, "[METER] The signal is too STRONG, not too weak. Move the device at least 1-2 m away from the meter.\n");
        echo_debug(1, "[METER] Set #define RX_ATTENUATION_DB 6 (or 12/18) in private.h to engage the CC1101 front-end LNA gain limiter.\n");
      }
      else
      {
        echo_debug(1, "[METER] This points to a marginal/noisy RF link (weak signal or a slight frequency offset), not a code fault. Improving antenna placement or running a frequency scan usually fixes it.\n");
      }
      // Record that a reply frame WAS received but failed CRC (corrupted), so
      // the caller can report "corrupted frame" rather than "no response".
      return ReadFailure::CrcFailed;
    }
  }
  else
  {
    echo_debug(1, "[METER] No data frame received within the timeout window - the meter did not respond.\n");
    echo_debug(1, "[METER] This usually means the meter is asleep (outside its daily listening window), out of range, the signal is too weak, or the configured Year/Serial is incorrect.\n");
    echo_debug(1, "[METER] If this persists, try improving antenna placement or running a frequency scan to recalibrate the radio.\n");
    echo_debug(1, "[METER] A scan runs automatically after repeated failures unless disabled (AUTO_SCAN_ON_FAILURE_ENABLED / auto_scan_on_failure); for a full re-scan see AUTO_SCAN_ENABLED / CLEAR_EEPROM_ON_BOOT.\n");
    echo_debug(debug_out, "[METER] Meter data frame timeout\n");
    return ReadFailure::NoReply;
  }
}

// A good frame, but not a data reply to us from the meter we asked
// (protocol 2.1, 2.3 and 4.1): bytes 1 to 13 above show which part differs.
static void log_not_from_meter(uint8_t meter_year, uint32_t meter_serial)
{
  LOG_E("everblu_meter", "[METER] Reply is not data from meter %02u-%07lu to this reader - discarding frame",
        (unsigned)meter_year, (unsigned long)meter_serial);
}

struct tmeter_data get_meter_data_for_meter(uint8_t meter_year, uint32_t meter_serial)
{
  struct tmeter_data sdata;
  memset(&sdata, 0, sizeof(sdata));
  uint8_t *meter_data = nullptr;
  uint8_t meter_data_size = 0;
  int8_t data_frequency_estimate = 0;

  sdata.failure = radian_exchange(meter_year, meter_serial, RadianRequest::Read40, meter_data, meter_data_size,
                                  data_frequency_estimate);
  if (sdata.failure == ReadFailure::SendRefused)
  {
    return sdata;
  }
  if (sdata.failure == ReadFailure::None)
  {
    const RadianReplyKind kind = radian_reply_kind(meter_data, meter_data_size);
    if (kind == RadianReplyKind::Error && radian_frame_is_from_meter(meter_data, meter_data_size, meter_year, meter_serial))
    {
      // 0x40 has no error replies (protocol 5.5): a one-byte answer is a failed read.
      LOG_W("everblu_meter", "[METER] Meter answered with a one-byte reply (code %u) instead of a reading - discarding frame",
            (unsigned)meter_data[RADIAN_PAYLOAD_OFFSET]);
      sdata.failure = ReadFailure::ParseRejected;
    }
    else if (kind == RadianReplyKind::Data && radian_reply_is_from_meter(meter_data, meter_data_size, meter_year, meter_serial))
    {
      echo_debug(1, "[METER] CRC valid - parsing meter data\n");
      // Only the frame: the bytes after its CRC are noise (protocol 4.1).
      sdata = parse_meter_report(meter_data, meter_data[0]);
    }
    else
    {
      log_not_from_meter(meter_year, meter_serial);
      sdata.failure = ReadFailure::ParseRejected;
    }
  }
  sdata.rssi = halRfReadReg(RSSI_ADDR);                              // Read RSSI value from CC1101
  sdata.rssi_dbm = cc1100_rssi_convert2dbm(halRfReadReg(RSSI_ADDR)); // Read RSSI value from CC1101 and convert to dBm
  sdata.lqi = halRfReadReg(LQI_ADDR) & 0x7F;                         // Read LQI value from CC1101 (mask bit 7 = CRC_OK; bits 6:0 are the LQI)
  sdata.freqest = data_frequency_estimate;
  return sdata;
}

struct radian_read_result cc1101_read_request(uint8_t meter_year, uint32_t meter_serial, RadianRequest request,
                                              uint8_t *frame, size_t frame_size)
{
  struct radian_read_result result;
  memset(&result, 0, sizeof(result));
  uint8_t *reply = nullptr;
  uint8_t reply_size = 0;

  result.failure = radian_exchange(meter_year, meter_serial, request, reply, reply_size, result.freqest);
  if (result.failure == ReadFailure::SendRefused)
  {
    return result;
  }
  if (result.failure == ReadFailure::None)
  {
    const RadianReplyKind kind = radian_reply_kind(reply, reply_size);
    if (!radian_frame_is_from_meter(reply, reply_size, meter_year, meter_serial))
    {
      log_not_from_meter(meter_year, meter_serial);
      result.failure = ReadFailure::ParseRejected;
    }
    else if (kind == RadianReplyKind::Error)
    {
      // 0x70 and 0x6A: the meter refused the request with a code (protocol 5.5).
      result.error_reply = true;
      result.error_code = reply[RADIAN_PAYLOAD_OFFSET];
      LOG_W("everblu_meter", "[METER] Meter refused the request with error code %u", (unsigned)result.error_code);
      result.failure = ReadFailure::ParseRejected;
    }
    else if (kind == RadianReplyKind::Data && frame != nullptr && reply[0] <= frame_size)
    {
      memcpy(frame, reply, reply[0]);
      result.length = reply[0];
    }
    else
    {
      log_not_from_meter(meter_year, meter_serial);
      result.failure = ReadFailure::ParseRejected;
    }
  }
  result.rssi = halRfReadReg(RSSI_ADDR);
  result.rssi_dbm = cc1100_rssi_convert2dbm(halRfReadReg(RSSI_ADDR));
  result.lqi = halRfReadReg(LQI_ADDR) & 0x7F;
  return result;
}

struct tmeter_data get_meter_data(void)
{
  // None of the paths below key the radio, so they report NotAttempted rather
  // than a radio symptom: telling the user to check distance and antenna
  // placement when METER_CODE is unusable points at the wrong remedy.
#if defined(USE_ESPHOME)
  // ESPHome multi-instance flows should use get_meter_data_for_meter().
  // Fail fast to avoid a blocking radio transaction with an invalid identity.
  echo_debug(1, "[METER] get_meter_data() is unsupported in USE_ESPHOME; use get_meter_data_for_meter()\n");
  struct tmeter_data sdata = {};
  sdata.failure = ReadFailure::NotAttempted;
  return sdata;
#else
  struct tmeter_data sdata = {};

#if !defined(METER_CODE)
  echo_debug(1, "[METER] METER_CODE is not defined; cannot read meter\n");
  sdata.failure = ReadFailure::NotAttempted;
  return sdata;
#else
  const char *meter_code = METER_CODE;
  uint8_t meter_year = 0;
  uint32_t meter_serial = 0;
  if (!everblu::core::parseMeterCode(meter_code, &meter_year, &meter_serial))
  {
    echo_debug(1, "[METER] Invalid METER_CODE: expected YY-SSSSSSS or YY-SSSSSSS-NNN\n");
    sdata.failure = ReadFailure::NotAttempted;
    return sdata;
  }

  return get_meter_data_for_meter(meter_year, meter_serial);
#endif
#endif
}
