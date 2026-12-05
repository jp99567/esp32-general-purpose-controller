import json
from pathlib import Path

import pytest

from controller_config.board import PINS
from controller_config.config import (
    MAX_JSON_BYTES,
    Configuration,
    ParseError,
    check_pwm_pair,
    parse_json,
    pwm_divider,
    serialize,
)


def doc(pins=None, **extra):
    value = {"version": 1, "scan_interval_ms": 15, "pins": pins or {}}
    value.update(extra)
    return json.dumps(value, separators=(",", ":"))


def test_empty_and_normalized_round_trip():
    config = parse_json(doc({"D34": {"function": "adc", "name": "adc1", "median_length": 4,
                                      "average_length": 10, "threshold": 0, "attenuation": "6db"}}))
    assert config.scan_interval_ms == 20
    assert config.pins["D34"].median_length == 5
    assert parse_json(serialize(config)) == config
    assert serialize(config) == serialize(parse_json(serialize(config)))


def test_firmware_normalized_adc_fixture_round_trip():
    fixture = Path(__file__).parent / "fixtures" / "firmware_adc_6db.json"
    config = parse_json(fixture.read_bytes())
    assert config.pins["D34"].attenuation == "6db"
    assert serialize(config) == fixture.read_text(encoding="utf-8").strip()


def test_rejects_malformed_oversized_duplicate_and_unknown():
    for text in ("{", "[]", "{}", "{" + '"version":1,"version":1,"scan_interval_ms":10,"pins":{}' + "}"):
        with pytest.raises(ParseError):
            parse_json(text)
    with pytest.raises(ParseError, match="larger"):
        parse_json("x" * (MAX_JSON_BYTES + 1))
    with pytest.raises(ParseError, match="unknown field"):
        parse_json(doc(extra={"unexpected": 1}))


def test_pin_restrictions_and_names():
    cases = [
        {"D15": {"function": "digital_input", "name": "x", "debounce_scans": 1}},
        {"D34": {"function": "digital_input", "name": "x", "debounce_scans": 1, "pull": "up"}},
        {"D4": {"function": "adc", "name": "x", "median_length": 1, "average_length": 1}},
        {"D34": {"function": "adc", "name": "availability", "median_length": 1, "average_length": 1}},
    ]
    for pins in cases:
        with pytest.raises(ParseError):
            parse_json(doc(pins))
    with pytest.raises(ParseError, match="duplicate name"):
        parse_json(doc({"D18": {"function": "digital_input", "name": "x", "debounce_scans": 1},
                        "D19": {"function": "digital_input", "name": "x", "debounce_scans": 1}}))


def test_boundaries_and_adc_attenuation():
    result = parse_json(doc({"D34": {"function": "adc", "name": "adc", "median_length": 254,
                                      "average_length": 65535, "threshold": 2147483646, "attenuation": "0db"}}))
    assert result.pins["D34"].median_length == 255
    assert result.pins["D34"].attenuation == "0db"
    assert '"attenuation":"0db"' in serialize(result)
    for value in (0, 256, -1):
        with pytest.raises(ParseError):
            parse_json(doc({"D34": {"function": "adc", "name": "adc", "median_length": value, "average_length": 1}}))


def test_pwm_rule_boundaries_and_channel_limit():
    assert check_pwm_pair(20_039_138, 2) is None  # divider == 256
    assert check_pwm_pair(20_039_139, 2) is not None
    assert check_pwm_pair(39_063, 1) is None  # divider == 0x3FFFF after integer rounding
    assert check_pwm_pair(39_062, 1) is not None
    assert check_pwm_pair(1000, 10) is None  # defaults are checked even with no PWM pins
    with pytest.raises(ParseError):
        parse_json(doc({}, pwm={"frequency_hz": 40_000_000, "resolution_bits": 20}))
    labels = ("D4", "RX2", "TX2", "D18", "D19", "D21", "D22", "D23", "D13")
    pins = {label: {"function": "pwm", "name": f"p{i}"} for i, label in enumerate(labels)}
    with pytest.raises(ParseError, match="PWM channel"):
        parse_json(doc(pins))
