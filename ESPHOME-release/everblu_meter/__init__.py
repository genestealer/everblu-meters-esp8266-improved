"""
EverBlu Meter ESPHome Component

Reads water/gas meter data from Itron EverBlu Cyble Enhanced meters
using the RADIAN protocol over 433 MHz with a CC1101 transceiver.
"""

# Pylance/Pyright false positives in this file: ESPHome's config_validation types
# cv.Optional's `default` parameter as the `Undefined` sentinel, so every concrete
# default literal is flagged as reportArgumentType. The pin helpers likewise return
# `Any | None`, which trips the same rule on cg.add(var.set_gdoX_pin(...)). All of
# these are valid ESPHome usage, so disable just this rule for this file.
# pyright: reportArgumentType=false

import logging
import re

from esphome import pins
import esphome.codegen as cg
from esphome.components import (
    binary_sensor,
    button,
    sensor,
    spi,
    text_sensor,
    time as time_,
)
import esphome.config_validation as cv
from esphome.const import (
    CONF_FREQUENCY,
    CONF_ID,
    CONF_INCLUDE_INTERNAL,
    CONF_INTERNAL,
    CONF_MQTT_ID,
    CONF_NUMBER,
    CONF_TIME_ID,
    CONF_WEB_SERVER,
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_CONNECTIVITY,
    DEVICE_CLASS_PROBLEM,
    DEVICE_CLASS_RUNNING,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    DEVICE_CLASS_TAMPER,
    DEVICE_CLASS_TIMESTAMP,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_MINUTE,
    UNIT_PERCENT,
    Framework,
    __version__ as ESPHOME_VERSION,
)
from esphome.core import CORE
import esphome.final_validate as fv

_LOGGER = logging.getLogger(__name__)

DEPENDENCIES = ["time", "spi"]
CODEOWNERS = ["@genestealer"]
AUTO_LOAD = ["sensor", "text_sensor", "binary_sensor", "button"]

# Tell ESPHome to include all source files in src/ subdirectories
MULTI_CONF = True

everblu_meter_ns = cg.esphome_ns.namespace("everblu_meter")
EverbluMeterComponent = everblu_meter_ns.class_(
    "EverbluMeterComponent", cg.PollingComponent
)
EverbluMeterTriggerButton = everblu_meter_ns.class_(
    "EverbluMeterTriggerButton", button.Button
)
EverbluMeterExtraReadButton = everblu_meter_ns.class_(
    "EverbluMeterExtraReadButton", button.Button
)
ExtraReadKind = cg.global_ns.namespace("MeterExtraReads").enum("Kind", is_class=True)

# Configuration keys
CONF_METER_CODE = "meter_code"
CONF_METER_TYPE = "meter_type"
CONF_GAS_VOLUME_DIVISOR = "gas_volume_divisor"
CONF_AUTO_SCAN = "auto_scan"
CONF_AUTO_SCAN_ON_FAILURE = "auto_scan_on_failure"
CONF_READING_SCHEDULE = "reading_schedule"
CONF_READ_HOUR = "read_hour"
CONF_READ_MINUTE = "read_minute"
CONF_TIMEZONE_OFFSET = "timezone_offset"
CONF_AUTO_ALIGN_TIME = "auto_align_time"
CONF_AUTO_ALIGN_MIDPOINT = "auto_align_midpoint"
CONF_DISABLE_SCHEDULED_READINGS = "disable_scheduled_readings"
CONF_MAX_RETRIES = "max_retries"
CONF_RETRY_COOLDOWN = "retry_cooldown"
CONF_INITIAL_READ_ON_BOOT = "initial_read_on_boot"
CONF_DEBUG_CC1101 = "debug_cc1101"
CONF_ADAPTIVE_THRESHOLD = "adaptive_threshold"

# Sensor configuration keys
CONF_VOLUME = "volume"
CONF_BATTERY = "battery"
CONF_COUNTER = "counter"
CONF_RSSI = "rssi"
CONF_RSSI_PERCENTAGE = "rssi_percentage"
CONF_LQI = "lqi"
CONF_LQI_PERCENTAGE = "lqi_percentage"
CONF_TIME_START = "time_start"
CONF_TIME_END = "time_end"
CONF_STATUS = "status"
CONF_ERROR = "error"
CONF_RADIO_STATE = "radio_state"
CONF_TIMESTAMP = "timestamp"
CONF_HISTORY_JSON = "history_json"
CONF_FIRMWARE_VERSION = "firmware_version"
CONF_METER_SERIAL_SENSOR = "meter_serial_sensor"
CONF_METER_YEAR_SENSOR = "meter_year_sensor"
CONF_METER_CLOCK_SENSOR = "meter_clock_sensor"
CONF_METER_MODEL_SENSOR = "meter_model_sensor"
CONF_WAKE_TIME_LOCAL = "wake_time_local"
CONF_SLEEP_TIME_LOCAL = "sleep_time_local"
CONF_NEXT_WAKE_TIME = "next_wake_time"
CONF_NEXT_SLEEP_TIME = "next_sleep_time"
CONF_METER_CLOCK_OFFSET = "meter_clock_offset"
CONF_READING_SCHEDULE_SENSOR = "reading_schedule_sensor"
CONF_READING_TIME_UTC_SENSOR = "reading_time_utc_sensor"
# Alarms, leak, backflow and pulse value from the 0x40 reply (#197). The meter
# ID goes out on meter_model_sensor, read the right way round.
CONF_PULSE_VALUE = "pulse_value"
CONF_LEAK_THRESHOLD = "leak_threshold"
CONF_LEAK_DAYS = "leak_days"
CONF_BACKFLOW_VOLUME = "backflow_volume"
CONF_BATTERY_PAST_LIFE = "battery_past_life"
CONF_LEAK = "leak"
CONF_BACKFLOW = "backflow"
CONF_BATTERY_ALARM = "battery_alarm"
CONF_MAGNETIC_TAMPER_ALARM = "magnetic_tamper_alarm"
CONF_REMOVAL_ALARM = "removal_alarm"
CONF_STORED_REMOVAL_ALARM = "stored_removal_alarm"
CONF_DETECTION_ALARM = "detection_alarm"
CONF_MEMORY_ALARM = "memory_alarm"
CONF_RADIO_WAKEUP_ALARM = "radio_wakeup_alarm"
CONF_ACTIVE_READING = "active_reading"
CONF_RADIO_CONNECTED = "radio_connected"
CONF_TOTAL_ATTEMPTS = "total_attempts"
CONF_SUCCESSFUL_READS = "successful_reads"
CONF_FAILED_READS = "failed_reads"
CONF_GDO2_TIMEOUTS = "gdo2_timeouts"
CONF_FREQUENCY_OFFSET = "frequency_offset"
CONF_TUNED_FREQUENCY = "tuned_frequency"
CONF_FREQUENCY_ESTIMATE = "frequency_estimate"
CONF_REQUEST_READING_BUTTON = "request_reading_button"
CONF_DEEP_SCAN_BUTTON = "deep_scan_button"
CONF_SCAN_BUTTON = "scan_button"
CONF_RESET_FREQUENCY_BUTTON = "reset_frequency_button"
CONF_STOP_READING_BUTTON = "stop_reading_button"
CONF_DIAGNOSTIC_REPORT_BUTTON = "diagnostic_report_button"
CONF_READ_WAKE_PROFILE_BUTTON = "read_wake_profile_button"
CONF_READ_CURRENT_FLOW_BUTTON = "read_current_flow_button"
CONF_READ_FULL_FDR_BUTTON = "read_full_fdr_button"
CONF_TRY_FRAME1_BUTTON = "try_frame1_button"
CONF_WAKE_PROFILE = "wake_profile"
CONF_CURRENT_FLOW_RAW = "current_flow_raw"
CONF_FDR_ARCHIVE = "fdr_archive"
CONF_FDR_ARCHIVE_METADATA = "fdr_archive_metadata"
CONF_FRAME1_READING = "frame1_reading"
CONF_EXTRA_READ_STATUS = "extra_read_status"
CONF_RX_ATTENUATION = "rx_attenuation"
CONF_WAKEUP_DURATION = "wakeup_duration"
CONF_TX_STOP_BITS = "tx_stop_bits"

EXTRA_READ_ENTITIES = {
    CONF_READ_WAKE_PROFILE_BUTTON: (ExtraReadKind.WakeProfile, (CONF_WAKE_PROFILE,)),
    CONF_READ_CURRENT_FLOW_BUTTON: (
        ExtraReadKind.CurrentFlow,
        (CONF_CURRENT_FLOW_RAW,),
    ),
    CONF_READ_FULL_FDR_BUTTON: (
        ExtraReadKind.FullFdr,
        (CONF_FDR_ARCHIVE, CONF_FDR_ARCHIVE_METADATA),
    ),
    CONF_TRY_FRAME1_BUTTON: (ExtraReadKind.Frame1, (CONF_FRAME1_READING,)),
}

# Meter types
METER_TYPE_WATER = "water"
METER_TYPE_GAS = "gas"

# Reading schedules - must match C++ ScheduleManager::isValidSchedule(...) string comparisons
SCHEDULE_MONDAY_FRIDAY = "Monday-Friday"
SCHEDULE_MONDAY_SATURDAY = "Monday-Saturday"
SCHEDULE_MONDAY_SUNDAY = "Monday-Sunday"
SCHEDULE_SINGLE_DAYS = [
    "Monday",
    "Tuesday",
    "Wednesday",
    "Thursday",
    "Friday",
    "Saturday",
    "Sunday",
]
# Full set accepted by the C++ ScheduleManager (case-sensitive exact match).
VALID_SCHEDULES = [
    SCHEDULE_MONDAY_FRIDAY,
    SCHEDULE_MONDAY_SATURDAY,
    SCHEDULE_MONDAY_SUNDAY,
    *SCHEDULE_SINGLE_DAYS,
]
# Lowercase -> canonical lookup so YAML values are accepted case-insensitively
# and normalized to the exact form the C++ ScheduleManager compares against.
_SCHEDULE_LOOKUP = {s.lower(): s for s in VALID_SCHEDULES}


def validate_reading_schedule(value):
    """Accept the reading schedule case-insensitively and normalize it.

    The C++ ScheduleManager does a case-sensitive exact match, so map any
    casing (e.g. 'monday-friday', 'FRIDAY') to the canonical form and reject
    anything that is not a known preset or weekday.
    """
    canonical = _SCHEDULE_LOOKUP.get(cv.string(value).strip().lower())
    if canonical is None:
        raise cv.Invalid(
            f"Invalid reading_schedule '{value}'. Expected one of (case-insensitive): "
            + ", ".join(VALID_SCHEDULES)
        )
    return canonical


# Wake-up burst lengths the radio driver supports (cc1101_wakeup_blocks_for_ms()).
WAKEUP_DURATIONS_MS = (2000, 2500, 3000)


def validate_wakeup_duration(value):
    """Accept a wake-up burst of 2s (the default), 2.5s or 3s."""
    value = cv.positive_time_period_milliseconds(value)
    if value.total_milliseconds not in WAKEUP_DURATIONS_MS:
        raise cv.Invalid(f"Invalid wakeup_duration '{value}'. Expected 2s, 2.5s or 3s")
    return value


# Stop bits sent between bytes of the request: 3 (the default) or 2.
validate_tx_stop_bits = cv.one_of(2, 3, int=True)

# Binary sensors for flags of the meter's diagnostic word (0x40 reply bytes 22
# and 23), keyed by YAML key: (bit, device class, entity category). Bit n of
# byte 23 is bit 8 + n. The bits match RadianDiagnosticFlag in radian_parser.h;
# their meanings are from docs/protocol/RADIAN_READ_PROTOCOL.md section 6.4.
DIAGNOSTIC_FLAGS = {
    CONF_LEAK: (7, DEVICE_CLASS_PROBLEM, None),
    CONF_BACKFLOW: (15, DEVICE_CLASS_PROBLEM, None),
    CONF_BATTERY_ALARM: (2, DEVICE_CLASS_PROBLEM, "diagnostic"),
    CONF_MAGNETIC_TAMPER_ALARM: (8, DEVICE_CLASS_TAMPER, "diagnostic"),
    CONF_REMOVAL_ALARM: (5, DEVICE_CLASS_TAMPER, "diagnostic"),
    CONF_STORED_REMOVAL_ALARM: (3, DEVICE_CLASS_TAMPER, "diagnostic"),
    CONF_DETECTION_ALARM: (4, DEVICE_CLASS_PROBLEM, "diagnostic"),
    CONF_MEMORY_ALARM: (1, DEVICE_CLASS_PROBLEM, "diagnostic"),
    CONF_RADIO_WAKEUP_ALARM: (0, DEVICE_CLASS_PROBLEM, "diagnostic"),
}


def _flag_schema(device_class, entity_category):
    kwargs = {"device_class": device_class}
    if entity_category is not None:
        kwargs["entity_category"] = entity_category
    return binary_sensor.binary_sensor_schema(**kwargs)


# Any of these compiles the #197 sensor code in (USE_EVERBLU_REPLY_SENSORS), so a
# config without them keeps its RAM.
REPLY_SENSOR_KEYS = (
    CONF_PULSE_VALUE,
    CONF_LEAK_THRESHOLD,
    CONF_LEAK_DAYS,
    CONF_BACKFLOW_VOLUME,
    CONF_BATTERY_PAST_LIFE,
    *DIAGNOSTIC_FLAGS,
)


CONF_GDO0_PIN = "gdo0_pin"
CONF_GDO2_PIN = "gdo2_pin"
CONF_DISABLE_GDO2 = "disable_gdo2_fifo_management"


def meter_code_check_value(year, serial):
    """Check value of the printed meter code (docs/protocol/RADIAN_READ_PROTOCOL.md 2.1).

    CRC-8 (polynomial 0x07, initial value 0, no reflection) over the year and the
    two high bytes of the serial, XORed with the low byte of the serial.
    """
    crc = 0
    for byte in (year, (serial >> 16) & 0xFF, (serial >> 8) & 0xFF):
        crc ^= byte
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc ^ (serial & 0xFF)


def validate_meter_code(value):
    """Parse the full meter code from the label, with dashes.

    The code printed under the barcode has the format: YY-SSSSSSS-NNN
    Enter the value with dashes. The 3-digit suffix is optional.
      - First 2 digits : year (passed to the radio protocol as meter_year)
      - Last 3 digits  : suffix / check digits (optional; a mismatch only warns)
      - Middle digits  : serial number (leading zeros accepted; parsed as integer)

    Examples:
      label '99-1234567-174' -> meter_code: '99-1234567-174'  (with suffix)
      label '99-1234567-174' -> meter_code: '99-1234567'      (without suffix)
    """
    if not isinstance(value, str):
        value = str(value)
    code = value.strip()
    if " " in code:
        raise cv.Invalid("meter_code must not contain spaces")
    if len(code) < 4:
        raise cv.Invalid(
            f"meter_code '{code}' is too short ({len(code)} characters). "
            "Expected dashed format: YY-SSSSSSS or YY-SSSSSSS-NNN with exactly 7-digit serial. "
            "Examples: '99-1234567', '99-1234567-174'"
        )
    parts = code.split("-")
    if len(parts) not in (2, 3):
        raise cv.Invalid(
            "meter_code must use dashed format: YY-SSSSSSS or YY-SSSSSSS-NNN. "
            "Example: '99-1234567-174'"
        )
    year_str = parts[0]
    serial_str = parts[1]
    suffix_str = parts[2] if len(parts) == 3 else ""
    if len(year_str) != 2 or not year_str.isdigit():
        raise cv.Invalid("meter_code year section must be exactly 2 digits (YY)")
    if not serial_str.isdigit() or len(serial_str) != 7:
        raise cv.Invalid("meter_code serial section must be exactly 7 digits")
    if suffix_str and (len(suffix_str) != 3 or not suffix_str.isdigit()):
        raise cv.Invalid(
            "meter_code suffix section must be exactly 3 digits when provided"
        )

    year = int(year_str)
    if not serial_str:
        raise cv.Invalid(
            "meter_code serial section is empty. "
            "Ensure the code has at least 1 digit between the 2-digit year and the 3-digit suffix."
        )
    serial_digits = serial_str.lstrip("0")
    if not serial_digits:
        raise cv.Invalid("meter_code serial section cannot be all zeros")
    serial = int(serial_digits)
    # The radio protocol packs the serial into 3 bytes (24-bit unsigned), max 0xFFFFFF = 16777215
    if serial > 16777215:
        raise cv.Invalid(
            f"Parsed serial {serial} exceeds the protocol maximum of 16777215 (3 bytes / 0xFFFFFF). "
            "Verify the code from your meter label is correct."
        )
    # A wrong suffix was ignored before #246, so it warns rather than failing
    # validation. The expected value is not printed: copying it in would hide a
    # mistyped year or serial.
    if suffix_str and int(suffix_str) != meter_code_check_value(year, serial):
        _LOGGER.warning(
            "meter_code '%s': check digits do not match year and serial: "
            "check the code on the meter label",
            code,
        )
    return {"raw": code, "year": year, "serial": serial}


CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(EverbluMeterComponent),
            cv.Required(CONF_METER_CODE): validate_meter_code,
            cv.Required(CONF_GDO0_PIN): pins.internal_gpio_input_pin_schema,
            cv.Optional(CONF_GDO2_PIN): pins.internal_gpio_input_pin_schema,
            cv.Optional(CONF_DISABLE_GDO2, default=False): cv.boolean,
            cv.Required(CONF_TIME_ID): cv.use_id(time_.RealTimeClock),
            cv.Optional(CONF_METER_TYPE, default=METER_TYPE_WATER): cv.enum(
                {METER_TYPE_WATER: False, METER_TYPE_GAS: True}
            ),
            # Not set: the meter's pulse value gives the units. Set: an override.
            cv.Optional(CONF_GAS_VOLUME_DIVISOR): cv.int_range(min=1, max=1000),
            cv.Optional(CONF_FREQUENCY, default=433.82): cv.float_range(
                min=300.0, max=928.0
            ),
            cv.Optional(CONF_AUTO_SCAN, default=False): cv.boolean,
            cv.Optional(CONF_AUTO_SCAN_ON_FAILURE, default=True): cv.boolean,
            cv.Optional(
                CONF_READING_SCHEDULE, default=SCHEDULE_MONDAY_FRIDAY
            ): validate_reading_schedule,
            cv.Optional(CONF_READ_HOUR, default=10): cv.int_range(min=0, max=23),
            cv.Optional(CONF_READ_MINUTE, default=0): cv.int_range(min=0, max=59),
            cv.Optional(CONF_TIMEZONE_OFFSET, default=0): cv.int_range(
                min=-720, max=720
            ),
            cv.Optional(CONF_AUTO_ALIGN_TIME, default=True): cv.boolean,
            cv.Optional(CONF_AUTO_ALIGN_MIDPOINT, default=True): cv.boolean,
            cv.Optional(CONF_DISABLE_SCHEDULED_READINGS, default=False): cv.boolean,
            cv.Optional(CONF_MAX_RETRIES, default=5): cv.int_range(min=1, max=50),
            cv.Optional(
                CONF_RETRY_COOLDOWN, default="1h"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_INITIAL_READ_ON_BOOT, default=False): cv.boolean,
            cv.Optional(CONF_DEBUG_CC1101, default=False): cv.boolean,
            cv.Optional(CONF_ADAPTIVE_THRESHOLD, default=1): cv.int_range(
                min=1, max=100
            ),
            cv.Optional(CONF_RX_ATTENUATION, default=0): cv.one_of(
                0, 6, 12, 18, int=True
            ),
            cv.Optional(CONF_WAKEUP_DURATION, default="2s"): validate_wakeup_duration,
            cv.Optional(CONF_TX_STOP_BITS, default=3): validate_tx_stop_bits,
            # Sensors
            cv.Optional(CONF_VOLUME): sensor.sensor_schema(
                state_class=STATE_CLASS_TOTAL_INCREASING,
            ),
            cv.Optional(CONF_BATTERY): sensor.sensor_schema(
                unit_of_measurement="months",
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:battery-clock",
            ),
            cv.Optional(CONF_COUNTER): sensor.sensor_schema(
                state_class=STATE_CLASS_TOTAL_INCREASING,
                icon="mdi:counter",
            ),
            cv.Optional(CONF_RSSI): sensor.sensor_schema(
                unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
                accuracy_decimals=0,
                device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:signal",
            ),
            cv.Optional(CONF_RSSI_PERCENTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:signal-cellular-3",
            ),
            cv.Optional(CONF_LQI): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:signal",
            ),
            cv.Optional(CONF_LQI_PERCENTAGE): sensor.sensor_schema(
                unit_of_measurement=UNIT_PERCENT,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:signal-cellular-outline",
            ),
            cv.Optional(CONF_TIME_START): text_sensor.text_sensor_schema(
                icon="mdi:clock-start",
            ),
            cv.Optional(CONF_TIME_END): text_sensor.text_sensor_schema(
                icon="mdi:clock-end",
            ),
            cv.Optional(CONF_TOTAL_ATTEMPTS): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                icon="mdi:counter",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_SUCCESSFUL_READS): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                icon="mdi:check-circle",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_FAILED_READS): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                icon="mdi:alert-circle",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_GDO2_TIMEOUTS): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                icon="mdi:pulse",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_FREQUENCY_OFFSET): sensor.sensor_schema(
                unit_of_measurement="kHz",
                accuracy_decimals=3,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:sine-wave",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_TUNED_FREQUENCY): sensor.sensor_schema(
                unit_of_measurement="MHz",
                accuracy_decimals=6,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:radio-tower",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_FREQUENCY_ESTIMATE): sensor.sensor_schema(
                unit_of_measurement="kHz",
                accuracy_decimals=3,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:sine-wave",
                entity_category="diagnostic",
            ),
            # Text sensors
            cv.Optional(CONF_STATUS): text_sensor.text_sensor_schema(
                icon="mdi:information",
            ),
            cv.Optional(CONF_ERROR): text_sensor.text_sensor_schema(
                icon="mdi:alert",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_RADIO_STATE): text_sensor.text_sensor_schema(
                icon="mdi:radio-tower",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_TIMESTAMP): text_sensor.text_sensor_schema(
                device_class=DEVICE_CLASS_TIMESTAMP,
                icon="mdi:clock",
            ),
            cv.Optional(CONF_HISTORY_JSON): text_sensor.text_sensor_schema(
                icon="mdi:history",
            ),
            cv.Optional(CONF_FIRMWARE_VERSION): text_sensor.text_sensor_schema(
                icon="mdi:tag",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_METER_SERIAL_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:barcode",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_METER_YEAR_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:calendar",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_METER_CLOCK_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:clock-digital",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_METER_MODEL_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:barcode",
                entity_category="diagnostic",
            ),
            # Wake window corrected for the meter's own clock error
            cv.Optional(CONF_WAKE_TIME_LOCAL): text_sensor.text_sensor_schema(
                icon="mdi:clock-start",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_SLEEP_TIME_LOCAL): text_sensor.text_sensor_schema(
                icon="mdi:clock-end",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_NEXT_WAKE_TIME): text_sensor.text_sensor_schema(
                device_class=DEVICE_CLASS_TIMESTAMP,
                icon="mdi:alarm",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_NEXT_SLEEP_TIME): text_sensor.text_sensor_schema(
                device_class=DEVICE_CLASS_TIMESTAMP,
                icon="mdi:sleep",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_METER_CLOCK_OFFSET): sensor.sensor_schema(
                unit_of_measurement=UNIT_MINUTE,
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:clock-alert-outline",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_READING_SCHEDULE_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:calendar-clock",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_READING_TIME_UTC_SENSOR): text_sensor.text_sensor_schema(
                icon="mdi:clock-outline",
                entity_category="diagnostic",
            ),
            # From the 0x40 reply (#197). Units of the leak threshold and
            # backflow volume follow meter_type (see leak_threshold_defaults and
            # backflow_volume_defaults).
            cv.Optional(CONF_PULSE_VALUE): sensor.sensor_schema(
                unit_of_measurement="L",
                accuracy_decimals=4,
                icon="mdi:numeric",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_LEAK_THRESHOLD): sensor.sensor_schema(
                icon="mdi:pipe-leak",
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_LEAK_DAYS): sensor.sensor_schema(
                unit_of_measurement="d",
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                icon="mdi:calendar-alert",
            ),
            cv.Optional(CONF_BACKFLOW_VOLUME): sensor.sensor_schema(
                state_class=STATE_CLASS_TOTAL_INCREASING,
            ),
            cv.Optional(CONF_BATTERY_PAST_LIFE): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_BATTERY,
                entity_category="diagnostic",
            ),
            **{
                cv.Optional(key): _flag_schema(device_class, entity_category)
                for key, (_, device_class, entity_category) in DIAGNOSTIC_FLAGS.items()
            },
            # Binary sensors
            cv.Optional(CONF_ACTIVE_READING): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_RUNNING,
            ),
            cv.Optional(CONF_RADIO_CONNECTED): binary_sensor.binary_sensor_schema(
                icon="mdi:radio-tower",
                device_class=DEVICE_CLASS_CONNECTIVITY,
                entity_category="diagnostic",
            ),
            cv.Optional(CONF_REQUEST_READING_BUTTON): button.button_schema(
                EverbluMeterTriggerButton
            ),
            cv.Optional(CONF_DEEP_SCAN_BUTTON): button.button_schema(
                EverbluMeterTriggerButton,
                icon="mdi:radar",
                entity_category="config",
            ),
            cv.Optional(CONF_SCAN_BUTTON): button.button_schema(
                EverbluMeterTriggerButton,
                icon="mdi:magnify",
                entity_category="config",
            ),
            cv.Optional(CONF_RESET_FREQUENCY_BUTTON): button.button_schema(
                EverbluMeterTriggerButton, icon="mdi:restore", entity_category="config"
            ),
            cv.Optional(CONF_STOP_READING_BUTTON): button.button_schema(
                EverbluMeterTriggerButton,
                icon="mdi:stop-circle-outline",
                entity_category="config",
            ),
            cv.Optional(CONF_DIAGNOSTIC_REPORT_BUTTON): button.button_schema(
                EverbluMeterTriggerButton,
                icon="mdi:clipboard-text-search-outline",
                entity_category="diagnostic",
            ),
            **{
                cv.Optional(key): button.button_schema(
                    EverbluMeterExtraReadButton, entity_category="diagnostic"
                )
                for key in EXTRA_READ_ENTITIES
            },
            **{
                cv.Optional(key): text_sensor.text_sensor_schema(
                    entity_category="diagnostic"
                )
                for _, sensor_keys in EXTRA_READ_ENTITIES.values()
                for key in sensor_keys
            },
            cv.Optional(CONF_EXTRA_READ_STATUS): text_sensor.text_sensor_schema(
                entity_category="diagnostic"
            ),
        }
    )
    .extend(cv.polling_component_schema("24h"))
    .extend(spi.spi_device_schema(cs_pin_required=True))
)


def validate_gdo2_required(config):
    """Require gdo2_pin by default (v3.0.0 breaking change) unless explicitly disabled.

    GDO2 hardware-assisted FIFO management is now the default mechanism for talking to
    the CC1101. Users must wire CC1101 GDO2 to a free GPIO and set ``gdo2_pin:``, or
    explicitly opt out with ``disable_gdo2_fifo_management: true``. Setting both is
    contradictory and is rejected so the opt-out can never be silently ignored.
    """
    disabled = config.get(CONF_DISABLE_GDO2, False)
    has_pin = CONF_GDO2_PIN in config
    if disabled and has_pin:
        raise cv.Invalid(
            "'gdo2_pin:' and 'disable_gdo2_fifo_management: true' are mutually exclusive.\n"
            "\n"
            "  - To USE GDO2 hardware-assisted FIFO management (recommended): keep "
            "'gdo2_pin:' and remove 'disable_gdo2_fifo_management'.\n"
            "  - To keep the legacy SPI-polling behaviour: remove 'gdo2_pin:' and keep "
            "'disable_gdo2_fifo_management: true'.\n"
            "\n"
            "See ESPHOME/README.md (Wiring) and the GDO2 section of docs/HARDWARE.md for details.",
            path=[CONF_DISABLE_GDO2],
        )
    if not disabled and not has_pin:
        raise cv.Invalid(
            "BREAKING CHANGE (v3.0.0): CC1101 GDO2 hardware-assisted FIFO management is now "
            "enabled by default and 'gdo2_pin:' is required.\n"
            "\n"
            "Fix one of the following ways:\n"
            "  1. (Recommended) Wire CC1101 GDO2 to a free GPIO and add it to your "
            "everblu_meter config, e.g.:\n"
            "         gdo2_pin: GPIO4    # ESP8266 D2 (avoid the SPI bus pins and gdo0_pin)\n"
            "         gdo2_pin: GPIO27   # ESP32\n"
            "  2. To keep the legacy SPI-polling behaviour instead, opt out explicitly:\n"
            "         disable_gdo2_fifo_management: true\n"
            "\n"
            "See ESPHOME/README.md (Wiring) and the GDO2 section of docs/HARDWARE.md for full details.",
            path=[CONF_GDO2_PIN],
        )
    return config


def validate_esp32_framework(config):
    """Fail early on ESP32 when not using the Arduino framework.

    The component includes shared C++ sources that depend on Arduino headers.
    On ESP32, ESPHome can default to ESP-IDF unless explicitly set, so provide
    a clear validation error instead of a later C++ compile failure.
    """
    if CORE.is_esp32 and CORE.target_framework != Framework.ARDUINO:
        raise cv.Invalid(
            "everblu_meter requires ESP32 Arduino framework (uses Arduino.h).\n"
            "\n"
            "Add this under your 'esp32:' block:\n"
            "  framework:\n"
            "    type: arduino"
        )
    return config


def validate_pins(config):
    """Reject configs where gdo0_pin and gdo2_pin are the same GPIO.

    GDO0 (packet/interrupt) and GDO2 (FIFO threshold) are independent CC1101
    status outputs and must be wired to different GPIOs. Sharing one pin makes
    the FIFO management and interrupt handling fight over the same signal.
    """
    if CONF_GDO2_PIN not in config:
        return config
    gdo0_num = config[CONF_GDO0_PIN][CONF_NUMBER]
    gdo2_num = config[CONF_GDO2_PIN][CONF_NUMBER]
    if gdo0_num == gdo2_num:
        raise cv.Invalid(
            f"'gdo0_pin' and 'gdo2_pin' must be different GPIOs (both set to GPIO{gdo0_num}).\n"
            "GDO0 carries the packet/interrupt signal and GDO2 the FIFO threshold; "
            "they cannot share a pin. Also avoid the SPI bus pins.",
            path=[CONF_GDO2_PIN],
        )
    return config


def validate_extra_reads(config):
    for button_key, (_, sensor_keys) in EXTRA_READ_ENTITIES.items():
        for key in sensor_keys:
            if button_key in config and key not in config:
                raise cv.Invalid(f"'{button_key}' requires '{key}'", path=[button_key])
            if button_key not in config and key in config:
                raise cv.Invalid(f"'{key}' requires '{button_key}'", path=[key])
    if CONF_EXTRA_READ_STATUS in config and not any(
        key in config for key in EXTRA_READ_ENTITIES
    ):
        raise cv.Invalid(
            "'extra_read_status' needs an optional read button",
            path=[CONF_EXTRA_READ_STATUS],
        )
    return config


def validate_extra_read_transport(config):
    web_server = fv.full_config.get().get(CONF_WEB_SERVER)
    if web_server is not None:
        # Older releases only hide internal entities in the UI, not from web requests.
        version = re.fullmatch(r"(\d+)\.(\d+)\.(\d+).*", ESPHOME_VERSION)
        hides_internal = version is not None and (
            tuple(map(int, version.groups())) > (2026, 11, 0)
            or ESPHOME_VERSION == "2026.11.0"
        )
        for key in EXTRA_READ_ENTITIES:
            if key in config and (
                not hides_internal
                or web_server.get(CONF_INCLUDE_INTERNAL, False)
                or not config[key].get(CONF_INTERNAL, False)
            ):
                raise cv.Invalid(
                    "'web_server' would expose this optional read button. Disable it "
                    "or use ESPHome 2026.11.0 or later with an internal button "
                    "and 'include_internal' off.",
                    path=[key],
                )
    return config


FINAL_VALIDATE_SCHEMA = validate_extra_read_transport


def _without_mqtt(conf):
    # ESPHome only creates an MQTT companion for an entity with an mqtt_id.
    # Dropping it keeps the optional read buttons off the mqtt: component, where
    # a retained command would repeat a read on every reconnect.
    return {name: value for name, value in conf.items() if name != CONF_MQTT_ID}


CONFIG_SCHEMA = cv.All(
    CONFIG_SCHEMA,
    # dump_config() and the diagnostic report render pin summaries with the buffer-based
    # GPIOPin::dump_summary() and GPIO_SUMMARY_MAX_LEN, both of which first shipped in
    # ESPHome 2026.1.0. Without this guard an older install passes validation and then
    # fails deep inside the C++ compile with no indication of the real cause.
    cv.require_esphome_version(2026, 1, 0),
    validate_gdo2_required,
    validate_esp32_framework,
    validate_pins,
    validate_extra_reads,
)


def volume_sensor_defaults(volume_cfg, meter_type):
    """Fill in the volume sensor settings the user left out, by meter type."""
    volume_cfg = dict(volume_cfg)
    gas = meter_type == METER_TYPE_GAS
    volume_cfg.setdefault("unit_of_measurement", "m³" if gas else "L")
    volume_cfg.setdefault("device_class", "gas" if gas else "water")
    volume_cfg.setdefault("icon", "mdi:gas-cylinder" if gas else "mdi:water")
    # The gas volume is in m³ (index x pulse weight / 1000, or index /
    # gas_volume_divisor), so keep enough decimals to show a single litre.
    volume_cfg.setdefault("accuracy_decimals", 3 if gas else 0)
    volume_cfg.setdefault("state_class", STATE_CLASS_TOTAL_INCREASING)
    return volume_cfg


def leak_threshold_defaults(threshold_cfg, meter_type):
    """The leak threshold is in pulses per hour, published like the volume per hour."""
    threshold_cfg = dict(threshold_cfg)
    gas = meter_type == METER_TYPE_GAS
    threshold_cfg.setdefault("unit_of_measurement", "m³/h" if gas else "L/h")
    threshold_cfg.setdefault("accuracy_decimals", 3 if gas else 0)
    return threshold_cfg


def backflow_volume_defaults(backflow_cfg, meter_type):
    """The backflow index is in pulses, published in the volume's units."""
    backflow_cfg = dict(backflow_cfg)
    backflow_cfg.setdefault("icon", "mdi:swap-horizontal")
    return volume_sensor_defaults(backflow_cfg, meter_type)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    # Register SPI device (replaces manual set_spi_parent setup)
    # This properly integrates with ESPHome's SPI architecture and CS pin management
    await spi.register_spi_device(var, config)

    # CS pin is managed by SPIDevice; pass the InternalGPIOPin for CC1101 interrupts.
    gdo0 = await cg.gpio_pin_expression(config[CONF_GDO0_PIN])
    cg.add(var.set_gdo0_pin(gdo0))

    if CONF_GDO2_PIN in config:
        gdo2 = await cg.gpio_pin_expression(config[CONF_GDO2_PIN])
        cg.add(var.set_gdo2_pin(gdo2))

    # No custom include paths needed when using flat release layout

    # Define flags for conditional compilation in ESPHome environment
    # Use build flags instead of defines to ensure propagation to ALL .cpp files
    cg.add_build_flag("-DUSE_ESPHOME")
    # Note: ESPHome automatically compiles all .cpp files in component directory
    # No need to explicitly list source files - just ensure main.cpp is excluded from release

    # Set basic configuration
    meter_code = config[CONF_METER_CODE]
    cg.add(var.set_meter_code(meter_code["raw"]))
    cg.add(var.set_meter_year(meter_code["year"]))
    cg.add(var.set_meter_serial(meter_code["serial"]))
    cg.add(var.set_meter_type(config[CONF_METER_TYPE]))
    if CONF_GAS_VOLUME_DIVISOR in config:
        cg.add(var.set_gas_volume_divisor(config[CONF_GAS_VOLUME_DIVISOR]))
    cg.add(var.set_frequency(config[CONF_FREQUENCY]))
    cg.add(var.set_auto_scan(config[CONF_AUTO_SCAN]))
    cg.add(var.set_auto_scan_on_failure(config[CONF_AUTO_SCAN_ON_FAILURE]))
    cg.add(var.set_reading_schedule(config[CONF_READING_SCHEDULE]))
    cg.add(var.set_read_hour(config[CONF_READ_HOUR]))
    cg.add(var.set_read_minute(config[CONF_READ_MINUTE]))
    cg.add(var.set_timezone_offset(config[CONF_TIMEZONE_OFFSET]))
    cg.add(var.set_auto_align_time(config[CONF_AUTO_ALIGN_TIME]))
    cg.add(var.set_auto_align_midpoint(config[CONF_AUTO_ALIGN_MIDPOINT]))
    cg.add(var.set_disable_scheduled_readings(config[CONF_DISABLE_SCHEDULED_READINGS]))
    cg.add(var.set_max_retries(config[CONF_MAX_RETRIES]))
    cg.add(var.set_retry_cooldown(config[CONF_RETRY_COOLDOWN]))  # Already in ms
    cg.add(var.set_initial_read_on_boot(config[CONF_INITIAL_READ_ON_BOOT]))
    cg.add(var.set_adaptive_threshold(config[CONF_ADAPTIVE_THRESHOLD]))
    cg.add(var.set_rx_attenuation(config[CONF_RX_ATTENUATION]))
    cg.add(var.set_wakeup_duration(config[CONF_WAKEUP_DURATION].total_milliseconds))
    cg.add(var.set_tx_stop_bits(config[CONF_TX_STOP_BITS]))

    # Enable detailed CC1101 debug logs when requested
    if config.get(CONF_DEBUG_CC1101, False):
        cg.add_build_flag("-DDEBUG_CC1101=1")

    # Link time component
    time_component = await cg.get_variable(config[CONF_TIME_ID])
    cg.add(var.set_time_component(time_component))

    # Register sensors
    if CONF_VOLUME in config:
        volume_cfg = volume_sensor_defaults(
            config[CONF_VOLUME], config[CONF_METER_TYPE]
        )
        sens = await sensor.new_sensor(volume_cfg)
        cg.add(var.set_volume_sensor(sens))

    if CONF_BATTERY in config:
        sens = await sensor.new_sensor(config[CONF_BATTERY])
        cg.add(var.set_battery_sensor(sens))

    if CONF_COUNTER in config:
        counter_cfg = dict(config[CONF_COUNTER])
        if "icon" not in counter_cfg:
            counter_cfg["icon"] = "mdi:counter"
        if "accuracy_decimals" not in counter_cfg:
            counter_cfg["accuracy_decimals"] = 0
        if "state_class" not in counter_cfg:
            counter_cfg["state_class"] = STATE_CLASS_TOTAL_INCREASING
        sens = await sensor.new_sensor(counter_cfg)
        cg.add(var.set_counter_sensor(sens))

    if CONF_RSSI in config:
        sens = await sensor.new_sensor(config[CONF_RSSI])
        cg.add(var.set_rssi_sensor(sens))

    if CONF_RSSI_PERCENTAGE in config:
        sens = await sensor.new_sensor(config[CONF_RSSI_PERCENTAGE])
        cg.add(var.set_rssi_percentage_sensor(sens))

    if CONF_LQI in config:
        sens = await sensor.new_sensor(config[CONF_LQI])
        cg.add(var.set_lqi_sensor(sens))

    if CONF_LQI_PERCENTAGE in config:
        sens = await sensor.new_sensor(config[CONF_LQI_PERCENTAGE])
        cg.add(var.set_lqi_percentage_sensor(sens))

    if CONF_TIME_START in config:
        sens = await text_sensor.new_text_sensor(config[CONF_TIME_START])
        cg.add(var.set_time_start_sensor(sens))

    if CONF_TIME_END in config:
        sens = await text_sensor.new_text_sensor(config[CONF_TIME_END])
        cg.add(var.set_time_end_sensor(sens))

    if CONF_TOTAL_ATTEMPTS in config:
        sens = await sensor.new_sensor(config[CONF_TOTAL_ATTEMPTS])
        cg.add(var.set_total_attempts_sensor(sens))

    if CONF_SUCCESSFUL_READS in config:
        sens = await sensor.new_sensor(config[CONF_SUCCESSFUL_READS])
        cg.add(var.set_successful_reads_sensor(sens))

    if CONF_FAILED_READS in config:
        sens = await sensor.new_sensor(config[CONF_FAILED_READS])
        cg.add(var.set_failed_reads_sensor(sens))

    if CONF_GDO2_TIMEOUTS in config:
        sens = await sensor.new_sensor(config[CONF_GDO2_TIMEOUTS])
        cg.add(var.set_gdo2_timeouts_sensor(sens))

    if CONF_FREQUENCY_OFFSET in config:
        sens = await sensor.new_sensor(config[CONF_FREQUENCY_OFFSET])
        cg.add(var.set_frequency_offset_sensor(sens))

    if CONF_TUNED_FREQUENCY in config:
        sens = await sensor.new_sensor(config[CONF_TUNED_FREQUENCY])
        cg.add(var.set_tuned_frequency_sensor(sens))

    if CONF_FREQUENCY_ESTIMATE in config:
        sens = await sensor.new_sensor(config[CONF_FREQUENCY_ESTIMATE])
        cg.add(var.set_frequency_estimate_sensor(sens))

    # Register text sensors
    if CONF_STATUS in config:
        sens = await text_sensor.new_text_sensor(config[CONF_STATUS])
        cg.add(var.set_status_sensor(sens))

    if CONF_ERROR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_ERROR])
        cg.add(var.set_error_sensor(sens))

    if CONF_RADIO_STATE in config:
        sens = await text_sensor.new_text_sensor(config[CONF_RADIO_STATE])
        cg.add(var.set_radio_state_sensor(sens))

    if CONF_TIMESTAMP in config:
        sens = await text_sensor.new_text_sensor(config[CONF_TIMESTAMP])
        cg.add(var.set_timestamp_sensor(sens))

    if CONF_HISTORY_JSON in config:
        sens = await text_sensor.new_text_sensor(config[CONF_HISTORY_JSON])
        cg.add(var.set_history_sensor(sens))

    if CONF_FIRMWARE_VERSION in config:
        sens = await text_sensor.new_text_sensor(config[CONF_FIRMWARE_VERSION])
        cg.add(var.set_version_sensor(sens))

    if CONF_METER_SERIAL_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_METER_SERIAL_SENSOR])
        cg.add(var.set_meter_serial_sensor(sens))

    if CONF_METER_YEAR_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_METER_YEAR_SENSOR])
        cg.add(var.set_meter_year_sensor(sens))

    if CONF_METER_CLOCK_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_METER_CLOCK_SENSOR])
        cg.add(var.set_meter_clock_sensor(sens))

    if CONF_METER_MODEL_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_METER_MODEL_SENSOR])
        cg.add(var.set_meter_model_sensor(sens))

    if CONF_WAKE_TIME_LOCAL in config:
        sens = await text_sensor.new_text_sensor(config[CONF_WAKE_TIME_LOCAL])
        cg.add(var.set_wake_time_local_sensor(sens))

    if CONF_SLEEP_TIME_LOCAL in config:
        sens = await text_sensor.new_text_sensor(config[CONF_SLEEP_TIME_LOCAL])
        cg.add(var.set_sleep_time_local_sensor(sens))

    if CONF_NEXT_WAKE_TIME in config:
        sens = await text_sensor.new_text_sensor(config[CONF_NEXT_WAKE_TIME])
        cg.add(var.set_next_wake_time_sensor(sens))

    if CONF_NEXT_SLEEP_TIME in config:
        sens = await text_sensor.new_text_sensor(config[CONF_NEXT_SLEEP_TIME])
        cg.add(var.set_next_sleep_time_sensor(sens))

    if CONF_METER_CLOCK_OFFSET in config:
        sens = await sensor.new_sensor(config[CONF_METER_CLOCK_OFFSET])
        cg.add(var.set_meter_clock_offset_sensor(sens))

    if CONF_READING_SCHEDULE_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_READING_SCHEDULE_SENSOR])
        cg.add(var.set_reading_schedule_sensor(sens))

    if CONF_READING_TIME_UTC_SENSOR in config:
        sens = await text_sensor.new_text_sensor(config[CONF_READING_TIME_UTC_SENSOR])
        cg.add(var.set_reading_time_utc_sensor(sens))

    # Register binary sensors
    if CONF_ACTIVE_READING in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_ACTIVE_READING])
        cg.add(var.set_active_reading_sensor(sens))

    if CONF_RADIO_CONNECTED in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_RADIO_CONNECTED])
        cg.add(var.set_radio_connected_sensor(sens))

    # From the 0x40 reply (#197)
    if any(key in config for key in REPLY_SENSOR_KEYS):
        cg.add_build_flag("-DUSE_EVERBLU_REPLY_SENSORS")

    if (conf := config.get(CONF_PULSE_VALUE)) is not None:
        sens = await sensor.new_sensor(conf)
        cg.add(var.set_pulse_value_sensor(sens))

    if (conf := config.get(CONF_LEAK_THRESHOLD)) is not None:
        sens = await sensor.new_sensor(
            leak_threshold_defaults(conf, config[CONF_METER_TYPE])
        )
        cg.add(var.set_leak_threshold_sensor(sens))

    if (conf := config.get(CONF_LEAK_DAYS)) is not None:
        sens = await sensor.new_sensor(conf)
        cg.add(var.set_leak_days_sensor(sens))

    if (conf := config.get(CONF_BACKFLOW_VOLUME)) is not None:
        sens = await sensor.new_sensor(
            backflow_volume_defaults(conf, config[CONF_METER_TYPE])
        )
        cg.add(var.set_backflow_volume_sensor(sens))

    if (conf := config.get(CONF_BATTERY_PAST_LIFE)) is not None:
        sens = await binary_sensor.new_binary_sensor(conf)
        cg.add(var.set_battery_past_life_sensor(sens))

    for key, (bit, _, _) in DIAGNOSTIC_FLAGS.items():
        if (conf := config.get(key)) is not None:
            sens = await binary_sensor.new_binary_sensor(conf)
            cg.add(var.add_diagnostic_flag_sensor(bit, sens))

    if CONF_REQUEST_READING_BUTTON in config:
        btn = await button.new_button(config[CONF_REQUEST_READING_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_deep_scan(False))
        cg.add(btn.set_reset_frequency(False))

    if CONF_DEEP_SCAN_BUTTON in config:
        btn = await button.new_button(config[CONF_DEEP_SCAN_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_deep_scan(True))
        cg.add(btn.set_reset_frequency(False))

    if CONF_SCAN_BUTTON in config:
        btn = await button.new_button(config[CONF_SCAN_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_scan(True))

    if CONF_RESET_FREQUENCY_BUTTON in config:
        btn = await button.new_button(config[CONF_RESET_FREQUENCY_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_deep_scan(False))
        cg.add(btn.set_reset_frequency(True))

    if CONF_STOP_READING_BUTTON in config:
        btn = await button.new_button(config[CONF_STOP_READING_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_stop(True))

    if CONF_DIAGNOSTIC_REPORT_BUTTON in config:
        btn = await button.new_button(config[CONF_DIAGNOSTIC_REPORT_BUTTON])
        cg.add(btn.set_parent(var))
        cg.add(btn.set_diagnostic(True))

    if any(key in config for key in EXTRA_READ_ENTITIES):
        cg.add_build_flag("-DUSE_EVERBLU_EXTRA_READS")
        for key, (kind, (result_key, *_)) in EXTRA_READ_ENTITIES.items():
            if (conf := config.get(key)) is not None:
                btn = await button.new_button(_without_mqtt(conf))
                cg.add(btn.set_parent(var))
                cg.add(btn.set_kind(kind))
                sens = await text_sensor.new_text_sensor(config[result_key])
                cg.add(var.set_extra_read_sensor(kind, sens))
        if (conf := config.get(CONF_FDR_ARCHIVE_METADATA)) is not None:
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(var.set_fdr_archive_metadata_sensor(sens))
        if (conf := config.get(CONF_EXTRA_READ_STATUS)) is not None:
            sens = await text_sensor.new_text_sensor(conf)
            cg.add(var.set_extra_read_status_sensor(sens))
