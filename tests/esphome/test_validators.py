"""Unit tests for the everblu_meter ESPHome config validators.

These load the component's ``__init__.py`` directly and call each validator
function, so failures are precise and fast (no ESPHome compile step). They
complement the negative ``esphome config`` fixtures under
``.ci/esphome/everblu_meter/test.invalid-*.yaml``.
"""

from __future__ import annotations

import importlib.util
import logging
from pathlib import Path

import esphome.config_validation as cv
from esphome.const import (
    KEY_CORE,
    KEY_TARGET_FRAMEWORK,
    KEY_TARGET_PLATFORM,
    PLATFORM_ESP32,
    PLATFORM_ESP8266,
)
from esphome.core import CORE
import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
COMPONENT_INIT = REPO_ROOT / "ESPHOME" / "components" / "everblu_meter" / "__init__.py"


def _load_component():
    spec = importlib.util.spec_from_file_location(
        "everblu_meter_component_under_test", COMPONENT_INIT
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


comp = _load_component()


def test_optional_read_requires_its_result_entities():
    config = {"read_full_fdr_button": {}, "fdr_archive": {}}
    with pytest.raises(cv.Invalid, match="requires 'fdr_archive_metadata'"):
        comp.validate_extra_reads(config)
    config["fdr_archive_metadata"] = {}
    assert comp.validate_extra_reads(config) == config


def test_optional_read_result_requires_its_button():
    with pytest.raises(cv.Invalid, match="requires 'read_wake_profile_button'"):
        comp.validate_extra_reads({"wake_profile": {}})


def test_optional_read_status_without_a_button_is_rejected():
    with pytest.raises(cv.Invalid, match="needs an optional read button"):
        comp.validate_extra_reads({"extra_read_status": {}})


@pytest.mark.parametrize(
    ("version", "button", "web_server", "exposed"),
    [
        ("2026.10.0", {}, None, False),
        ("2026.10.0", {"internal": True}, {}, True),
        ("2026.11.0b1", {"internal": True}, {}, True),
        ("2026.11.0", {}, {}, True),
        ("2026.11.0", {"internal": True}, {}, False),
        ("2026.11.0", {"internal": True}, {"include_internal": True}, True),
    ],
)
def test_optional_read_button_cannot_be_exposed_by_web_server(
    monkeypatch, version, button, web_server, exposed
):
    monkeypatch.setattr(comp, "ESPHOME_VERSION", version)
    full_config = {} if web_server is None else {"web_server": web_server}
    token = comp.fv.full_config.set(full_config)
    config = {"read_wake_profile_button": button}
    try:
        if exposed:
            with pytest.raises(
                cv.Invalid, match="would expose this optional read button"
            ):
                comp.validate_extra_read_transport(config)
        else:
            assert comp.validate_extra_read_transport(config) == config
    finally:
        comp.fv.full_config.reset(token)


def test_optional_read_button_is_never_given_an_mqtt_companion():
    conf = {"name": "Read Meter Wake Profile", "mqtt_id": "btn_mqtt", "id": "btn"}
    assert comp._without_mqtt(conf) == {"name": "Read Meter Wake Profile", "id": "btn"}


@pytest.fixture(autouse=True)
def _reset_core():
    """Give each test a clean CORE with no platform/framework set."""
    CORE.reset()
    yield
    CORE.reset()


def _set_target(platform, framework):
    CORE.data[KEY_CORE] = {
        KEY_TARGET_PLATFORM: platform,
        KEY_TARGET_FRAMEWORK: framework,
    }


# --- validate_meter_code -------------------------------------------------


def test_meter_code_valid_without_suffix():
    result = comp.validate_meter_code("21-1234567")
    assert result["year"] == 21
    assert result["serial"] == 1234567
    assert result["raw"] == "21-1234567"


def test_meter_code_valid_with_suffix(caplog):
    with caplog.at_level(logging.WARNING):
        result = comp.validate_meter_code("99-1234567-174")
    assert result["year"] == 99
    assert result["serial"] == 1234567
    assert not caplog.records


def test_meter_code_check_value_follows_the_protocol():
    # docs/protocol/RADIAN_READ_PROTOCOL.md 2.1
    assert comp.meter_code_check_value(99, 1234567) == 174
    assert comp.meter_code_check_value(16, 39185) == 117


def test_meter_code_wrong_check_digits_warn_but_still_validate(caplog):
    # The suffix was ignored before #246, so a config with a wrong one must keep working.
    with caplog.at_level(logging.WARNING):
        result = comp.validate_meter_code("16-0039185-107")
    assert result["year"] == 16
    assert result["serial"] == 39185
    assert "check digits do not match year and serial" in caplog.text
    # The expected value is not given: copying it in would hide a mistyped year or serial.
    assert "117" not in caplog.text


def test_meter_code_without_suffix_does_not_warn(caplog):
    with caplog.at_level(logging.WARNING):
        comp.validate_meter_code("99-1234567")
    assert not caplog.records


@pytest.mark.parametrize(
    "code",
    [
        "1-1234567",  # 1-digit year
        "20-12345",  # serial not 7 digits
        "20-1234567-12",  # suffix not 3 digits
        "201234567",  # no dashes
        "21 1234567",  # contains space
        "20-0000000",  # serial all zeros
    ],
)
def test_meter_code_invalid(code):
    with pytest.raises(cv.Invalid):
        comp.validate_meter_code(code)


# --- validate_reading_schedule ------------------------------------------


@pytest.mark.parametrize(
    ("value", "expected"),
    [
        ("monday-friday", "Monday-Friday"),
        ("MONDAY-SUNDAY", "Monday-Sunday"),
        ("friday", "Friday"),
        ("Saturday", "Saturday"),
        ("  Monday-Saturday  ", "Monday-Saturday"),
    ],
)
def test_reading_schedule_normalizes_case(value, expected):
    assert comp.validate_reading_schedule(value) == expected


@pytest.mark.parametrize("value", ["Funday", "Mon-Fri", "Everyday", ""])
def test_reading_schedule_invalid(value):
    with pytest.raises(cv.Invalid):
        comp.validate_reading_schedule(value)


# --- wakeup_duration and tx_stop_bits ------------------------------------


@pytest.mark.parametrize(
    ("value", "expected_ms"),
    [("2s", 2000), ("2.5s", 2500), ("3s", 3000), ("2500ms", 2500)],
)
def test_wakeup_duration_valid(value, expected_ms):
    assert comp.validate_wakeup_duration(value).total_milliseconds == expected_ms


@pytest.mark.parametrize("value", ["1s", "2.2s", "3.5s", "4s", "0ms", 2, "abc"])
def test_wakeup_duration_invalid(value):
    with pytest.raises(cv.Invalid):
        comp.validate_wakeup_duration(value)


@pytest.mark.parametrize(("value", "expected"), [(2, 2), (3, 3), ("2", 2)])
def test_tx_stop_bits_valid(value, expected):
    assert comp.validate_tx_stop_bits(value) == expected


@pytest.mark.parametrize("value", [0, 1, 4, "x"])
def test_tx_stop_bits_invalid(value):
    with pytest.raises(cv.Invalid):
        comp.validate_tx_stop_bits(value)


def _schema_default(key):
    """Return the default the component schema gives an omitted option."""
    validators = getattr(comp.CONFIG_SCHEMA, "validators", [comp.CONFIG_SCHEMA])
    for validator in validators:
        for marker in getattr(validator, "schema", {}):
            if str(marker) == key and callable(getattr(marker, "default", None)):
                return marker.default()
    raise AssertionError(f"{key} not found in CONFIG_SCHEMA")


def test_wake_up_options_default_to_todays_burst_and_stop_bits():
    # to_code() always passes these to the radio, so the schema defaults are
    # what keeps a config without the options sending the same bytes as before.
    assert (
        comp.validate_wakeup_duration(
            _schema_default("wakeup_duration")
        ).total_milliseconds
        == 2000
    )
    assert comp.validate_tx_stop_bits(_schema_default("tx_stop_bits")) == 3


def test_gas_volume_divisor_has_no_default():
    # Left out, to_code() sets nothing and the firmware takes the gas units
    # from the meter's pulse value (#196); set, it is an override.
    validators = getattr(comp.CONFIG_SCHEMA, "validators", [comp.CONFIG_SCHEMA])
    for validator in validators:
        for marker in getattr(validator, "schema", {}):
            if str(marker) == "gas_volume_divisor":
                assert not callable(getattr(marker, "default", None))
                return
    raise AssertionError("gas_volume_divisor not found in CONFIG_SCHEMA")


# --- validate_pins -------------------------------------------------------


def test_pins_conflict_rejected():
    config = {
        comp.CONF_GDO0_PIN: {"number": 4},
        comp.CONF_GDO2_PIN: {"number": 4},
    }
    with pytest.raises(cv.Invalid):
        comp.validate_pins(config)


def test_pins_distinct_ok():
    config = {
        comp.CONF_GDO0_PIN: {"number": 4},
        comp.CONF_GDO2_PIN: {"number": 5},
    }
    assert comp.validate_pins(config) is config


def test_pins_no_gdo2_ok():
    config = {comp.CONF_GDO0_PIN: {"number": 4}}
    assert comp.validate_pins(config) is config


# --- validate_gdo2_required ---------------------------------------------


def test_gdo2_both_set_rejected():
    config = {comp.CONF_GDO2_PIN: {"number": 5}, comp.CONF_DISABLE_GDO2: True}
    with pytest.raises(cv.Invalid):
        comp.validate_gdo2_required(config)


def test_gdo2_neither_set_rejected():
    config = {comp.CONF_DISABLE_GDO2: False}
    with pytest.raises(cv.Invalid):
        comp.validate_gdo2_required(config)


def test_gdo2_pin_only_ok():
    config = {comp.CONF_GDO2_PIN: {"number": 5}, comp.CONF_DISABLE_GDO2: False}
    assert comp.validate_gdo2_required(config) is config


def test_gdo2_disabled_only_ok():
    config = {comp.CONF_DISABLE_GDO2: True}
    assert comp.validate_gdo2_required(config) is config


# --- validate_esp32_framework -------------------------------------------


def test_esp32_idf_rejected():
    _set_target(PLATFORM_ESP32, "esp-idf")
    with pytest.raises(cv.Invalid):
        comp.validate_esp32_framework({})


def test_esp32_arduino_ok():
    _set_target(PLATFORM_ESP32, "arduino")
    config = {}
    assert comp.validate_esp32_framework(config) is config


def test_esp8266_arduino_ok():
    _set_target(PLATFORM_ESP8266, "arduino")
    config = {}
    assert comp.validate_esp32_framework(config) is config


# --- volume_sensor_defaults ------------------------------------------------


def test_volume_defaults_water():
    cfg = comp.volume_sensor_defaults({}, comp.METER_TYPE_WATER)
    assert cfg["unit_of_measurement"] == "L"
    assert cfg["device_class"] == "water"
    assert cfg["icon"] == "mdi:water"
    assert cfg["accuracy_decimals"] == 0


def test_volume_defaults_gas_keep_three_decimals():
    cfg = comp.volume_sensor_defaults({}, comp.METER_TYPE_GAS)
    assert cfg["unit_of_measurement"] == "m³"
    assert cfg["device_class"] == "gas"
    assert cfg["icon"] == "mdi:gas-cylinder"
    assert cfg["accuracy_decimals"] == 3


def test_volume_defaults_keep_user_settings():
    user = {"accuracy_decimals": 2, "unit_of_measurement": "ft³"}
    cfg = comp.volume_sensor_defaults(user, comp.METER_TYPE_GAS)
    assert cfg["accuracy_decimals"] == 2
    assert cfg["unit_of_measurement"] == "ft³"
    assert "device_class" not in user
