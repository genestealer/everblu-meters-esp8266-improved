"""Tests for the sensors read from the 0x40 reply (#197).

The diagnostic-flag table in ``__init__.py`` must name the same bits as
``RadianDiagnosticFlag`` in ``src/core/radian_parser.h``, which the C++ side
uses to read them. The unit defaults follow ``meter_type`` like the volume.
"""

from __future__ import annotations

import importlib.util
from pathlib import Path
import re

REPO_ROOT = Path(__file__).resolve().parents[2]
COMPONENT_INIT = REPO_ROOT / "ESPHOME" / "components" / "everblu_meter" / "__init__.py"
COMPONENT_HEADER = COMPONENT_INIT.with_name("everblu_meter.h")
PARSER_HEADER = REPO_ROOT / "src" / "core" / "radian_parser.h"
MAIN_CPP = REPO_ROOT / "src" / "main.cpp"


def _load_component():
    spec = importlib.util.spec_from_file_location(
        "everblu_meter_component_new_sensors", COMPONENT_INIT
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


comp = _load_component()

# YAML key -> RadianDiagnosticFlag enumerator
FLAG_NAMES = {
    "leak": "DailyLeak",
    "backflow": "DailyBackflow",
    "battery_alarm": "BatteryAlarm",
    "magnetic_tamper_alarm": "MagneticTamper",
    "removal_alarm": "RemovalAlarm",
    "stored_removal_alarm": "StoredRemovalAlarm",
    "detection_alarm": "DetectionAlarm",
    "memory_alarm": "MemoryAlarm",
    "radio_wakeup_alarm": "RadioWakeupAlarm",
}


def _cpp_flag_bits():
    text = PARSER_HEADER.read_text(encoding="utf-8")
    body = re.search(r"enum class RadianDiagnosticFlag[^{]*\{(.*?)\};", text, re.DOTALL)
    assert body is not None, "RadianDiagnosticFlag not found"
    return {
        name: int(value)
        for name, value in re.findall(r"(\w+)\s*=\s*(\d+)", body.group(1))
    }


def test_flag_keys_read_the_same_bits_as_the_cpp_enum():
    bits = _cpp_flag_bits()
    assert set(comp.DIAGNOSTIC_FLAGS) == set(FLAG_NAMES)
    assert set(bits) == set(FLAG_NAMES.values())
    for key, (bit, _, _) in comp.DIAGNOSTIC_FLAGS.items():
        assert bit == bits[FLAG_NAMES[key]], key


def test_only_leak_and_backflow_are_primary_entities():
    primary = {
        key
        for key, (_, _, category) in comp.DIAGNOSTIC_FLAGS.items()
        if category is None
    }
    assert primary == {"leak", "backflow"}


def test_every_gated_setter_is_switched_on_by_its_key():
    """A key whose setter is under USE_EVERBLU_REPLY_SENSORS must switch the flag on."""
    header = COMPONENT_HEADER.read_text(encoding="utf-8")
    gated = set()
    for block in re.findall(
        r"#ifdef USE_EVERBLU_REPLY_SENSORS(.*?)#endif", header, re.DOTALL
    ):
        gated |= set(re.findall(r"void ((?:set|add)_\w+)\(", block))
    assert "add_diagnostic_flag_sensor" in gated

    # Map each setter to_code calls to the YAML key it reads.
    source = COMPONENT_INIT.read_text(encoding="utf-8")
    key_of_setter = {
        setter: getattr(comp, conf)
        for conf, setter in re.findall(
            r"config\.get\((CONF_\w+)\)\) is not None:\n(?:[^\n]*\n){0,4}?\s*cg\.add\(var\.(\w+)\(",
            source,
        )
    }
    keys = set()
    for setter in gated:
        if setter == "add_diagnostic_flag_sensor":
            keys |= set(comp.DIAGNOSTIC_FLAGS)
        else:
            assert setter in key_of_setter, f"{setter} is not called from to_code"
            keys.add(key_of_setter[setter])
    assert keys == set(comp.REPLY_SENSOR_KEYS)


def test_mqtt_flag_table_matches_esphome():
    """The MQTT build (src/main.cpp) publishes the same flags under the same names."""
    text = MAIN_CPP.read_text(encoding="utf-8")
    rows = re.findall(
        r'\{RadianDiagnosticFlag::(\w+),\s*"(\w+)",\s*"[^"]+",\s*"(\w+)",\s*(true|false)\}',
        text,
    )
    assert {topic for _, topic, _, _ in rows} == set(comp.DIAGNOSTIC_FLAGS)
    assert len(rows) == len(comp.DIAGNOSTIC_FLAGS)
    for flag, topic, device_class, diagnostic in rows:
        _, esphome_class, category = comp.DIAGNOSTIC_FLAGS[topic]
        assert flag == FLAG_NAMES[topic], topic
        assert device_class == esphome_class, topic
        assert (diagnostic == "true") == (category == "diagnostic"), topic


def test_leak_threshold_units_follow_the_meter_type():
    water = comp.leak_threshold_defaults({}, comp.METER_TYPE_WATER)
    gas = comp.leak_threshold_defaults({}, comp.METER_TYPE_GAS)
    assert (water["unit_of_measurement"], water["accuracy_decimals"]) == ("L/h", 0)
    assert (gas["unit_of_measurement"], gas["accuracy_decimals"]) == ("m³/h", 3)
    # A unit set in YAML is kept.
    own = comp.leak_threshold_defaults(
        {"unit_of_measurement": "pulses/h"}, comp.METER_TYPE_GAS
    )
    assert own["unit_of_measurement"] == "pulses/h"


def test_backflow_volume_is_in_the_volume_units():
    water = comp.backflow_volume_defaults({}, comp.METER_TYPE_WATER)
    gas = comp.backflow_volume_defaults({}, comp.METER_TYPE_GAS)
    assert water["unit_of_measurement"] == "L"
    assert water["device_class"] == "water"
    assert gas["unit_of_measurement"] == "m³"
    assert gas["device_class"] == "gas"
    assert gas["accuracy_decimals"] == 3
    # Its own icon, not the volume's.
    assert water["icon"] == gas["icon"] == "mdi:swap-horizontal"
