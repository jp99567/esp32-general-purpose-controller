"""Qt- and MQTT-independent configuration model matching firmware schema v1."""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from typing import Any

from .board import (
    PINS,
    RESERVED_NAMES,
    Function,
    Pin,
    Pull,
    function_error,
    pin as find_pin,
    pull_error,
)

MAX_JSON_BYTES = 8192
MAX_NAME_LENGTH = 32
MAX_SCAN_INTERVAL_MS = 2_147_483_640
MAX_PWM_FREQUENCY_HZ = 40_000_000
MAX_PWM_RESOLUTION_BITS = 20
MAX_PWM_CHANNELS = 8
DEFAULT_SCAN_INTERVAL_MS = 10
DEFAULT_PWM_FREQUENCY_HZ = 1000
DEFAULT_PWM_RESOLUTION_BITS = 10
ATTENUATIONS = ("0db", "2.5db", "6db", "12db")
NAME_RE = re.compile(r"^[A-Za-z0-9_-]{1,32}$")


class ParseError(ValueError):
    """A complete document was rejected without producing a partial model."""


@dataclass
class PinConfig:
    function: Function
    name: str
    median_length: int | None = None
    average_length: int | None = None
    threshold: int = 0
    attenuation: str = "12db"
    debounce_scans: int | None = None
    pull: Pull = Pull.NONE
    initial_value: int = 0


@dataclass
class Configuration:
    scan_interval_ms: int = DEFAULT_SCAN_INTERVAL_MS
    frequency_hz: int = DEFAULT_PWM_FREQUENCY_HZ
    resolution_bits: int = DEFAULT_PWM_RESOLUTION_BITS
    pins: dict[str, PinConfig] = field(default_factory=dict)


def empty_configuration() -> Configuration:
    return Configuration()


def normalize_scan_interval(value: int) -> int:
    if value < 1 or value > MAX_SCAN_INTERVAL_MS:
        raise ParseError("configuration: scan_interval_ms out of range (1..2147483640)")
    return ((value + 9) // 10) * 10


def pwm_divider(frequency_hz: int, resolution_bits: int) -> int:
    counts = frequency_hz * (1 << resolution_bits)
    return ((80_000_000 << 8) + counts // 2) // counts


def check_pwm_pair(frequency_hz: int, resolution_bits: int) -> str | None:
    if not 1 <= frequency_hz <= MAX_PWM_FREQUENCY_HZ or not 1 <= resolution_bits <= MAX_PWM_RESOLUTION_BITS:
        return "pwm: frequency_hz or resolution_bits out of range"
    divider = pwm_divider(frequency_hz, resolution_bits)
    if divider < 256:
        return "pwm: frequency_hz with resolution_bits is too fast for the LEDC timer"
    if divider > 0x3FFFF:
        return "pwm: frequency_hz with resolution_bits is too slow for the LEDC timer"
    return None


class _JSONObject(list):
    pass


def _pairs(value: str) -> _JSONObject:
    return json.loads(value, object_pairs_hook=_JSONObject)


def _object(pairs: Any, where: str) -> dict[str, Any]:
    if not isinstance(pairs, _JSONObject) or any(not isinstance(item, (list, tuple)) or len(item) != 2 for item in pairs):
        raise ParseError(f"{where} must be a JSON object")
    result: dict[str, Any] = {}
    for key, value in pairs:
        if not isinstance(key, str):
            raise ParseError(f"{where} has a non-string key")
        if key in result:
            raise ParseError(f"{where}: duplicate key '{key}'")
        result[key] = value
    return result


def _integer(value: Any, where: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise ParseError(f"{where} must be an integer")
    return value


def _string(value: Any, where: str) -> str:
    if not isinstance(value, str):
        raise ParseError(f"{where} must be a string")
    return value


def _unknown(obj: dict[str, Any], allowed: set[str], where: str) -> None:
    for key in obj:
        if key not in allowed:
            raise ParseError(f"{where}: unknown field '{key}'")


def _name(value: Any, where: str, names: set[str]) -> str:
    name = _string(value, f"{where}: name")
    if not NAME_RE.fullmatch(name):
        raise ParseError(f"{where}: name must be 1 to 32 characters of A-Z a-z 0-9 _ -")
    if name in RESERVED_NAMES:
        raise ParseError(f"{where}: reserved name '{name}'")
    if name in names:
        raise ParseError(f"{where}: duplicate name '{name}'")
    names.add(name)
    return name


def _pin_config(label: str, raw: Any, config: Configuration, names: set[str]) -> PinConfig:
    candidate = find_pin(label)
    if candidate is None:
        raise ParseError(f"unknown pin label '{label}'")
    obj = _object(raw, label)
    _unknown(obj, {"function", "name", "median_length", "average_length", "threshold", "attenuation",
                   "debounce_scans", "pull", "initial_value"}, label)
    function_text = _string(obj.get("function"), f"{label}: function")
    try:
        function = Function(function_text)
    except ValueError:
        raise ParseError(f"{label}: unknown function '{function_text}'") from None
    error = function_error(candidate, function)
    if error:
        raise ParseError(error)
    name = _name(obj.get("name"), label, names)
    if function is Function.ADC:
        allowed = {"function", "name", "median_length", "average_length", "threshold", "attenuation"}
        _unknown(obj, allowed, label)
        median = _integer(obj.get("median_length"), f"{label}: median_length")
        if not 1 <= median <= 255:
            raise ParseError(f"{label}: median_length out of range (1..255)")
        median = median if median % 2 else median + 1
        average = _integer(obj.get("average_length"), f"{label}: average_length")
        if not 1 <= average <= 65535:
            raise ParseError(f"{label}: average_length out of range (1..65535)")
        threshold = _integer(obj.get("threshold", 0), f"{label}: threshold")
        if not 0 <= threshold <= 2_147_483_646:
            raise ParseError(f"{label}: threshold out of range (0..2147483646)")
        attenuation = _string(obj.get("attenuation", "12db"), f"{label}: attenuation")
        if attenuation not in ATTENUATIONS:
            raise ParseError(f'{label}: attenuation must be "0db", "2.5db", "6db" or "12db"')
        return PinConfig(function, name, median, average, threshold, attenuation)
    if function is Function.DIGITAL_INPUT:
        allowed = {"function", "name", "debounce_scans", "pull"}
        _unknown(obj, allowed, label)
        debounce = _integer(obj.get("debounce_scans"), f"{label}: debounce_scans")
        if not 1 <= debounce <= 2_147_483_646:
            raise ParseError(f"{label}: debounce_scans out of range (1..2147483646)")
        pull_text = _string(obj.get("pull", "none"), f"{label}: pull")
        try:
            pull = Pull(pull_text)
        except ValueError:
            raise ParseError(f'{label}: pull must be "none", "up" or "down"') from None
        error = pull_error(candidate, pull)
        if error:
            raise ParseError(error)
        return PinConfig(function, name, debounce_scans=debounce, pull=pull)
    allowed = {"function", "name", "initial_value"}
    _unknown(obj, allowed, label)
    initial = _integer(obj.get("initial_value", 0), f"{label}: initial_value")
    if function is Function.DIGITAL_OUTPUT:
        if not 0 <= initial <= 1:
            raise ParseError(f"{label}: initial_value out of range (0..1)")
    else:
        limit = (1 << config.resolution_bits) - 1
        if not 0 <= initial <= limit:
            raise ParseError(f"{label}: initial_value out of range (0..2^pwm.resolution_bits-1)")
    return PinConfig(function, name, initial_value=initial)


def parse_json(text: str | bytes) -> Configuration:
    raw_bytes = text.encode("utf-8") if isinstance(text, str) else bytes(text)
    if len(raw_bytes) > MAX_JSON_BYTES:
        raise ParseError("configuration larger than 8192 bytes")
    if b"\x00" in raw_bytes:
        raise ParseError("configuration contains a NUL byte")
    try:
        root = _object(_pairs(raw_bytes.decode("utf-8")), "configuration")
    except (UnicodeDecodeError, json.JSONDecodeError):
        raise ParseError("invalid JSON (syntax error, truncated input or trailing content)") from None
    _unknown(root, {"version", "scan_interval_ms", "pwm", "pins"}, "configuration")
    if _integer(root.get("version"), "configuration: version") != 1:
        raise ParseError("configuration: unsupported version (only 1 is supported)")
    interval = normalize_scan_interval(_integer(root.get("scan_interval_ms"), "configuration: scan_interval_ms"))
    config = Configuration(scan_interval_ms=interval)
    pwm_raw = root.get("pwm")
    if pwm_raw is not None:
        pwm = _object(pwm_raw, "pwm")
        _unknown(pwm, {"frequency_hz", "resolution_bits"}, "pwm")
        config.frequency_hz = _integer(pwm.get("frequency_hz", DEFAULT_PWM_FREQUENCY_HZ), "pwm: frequency_hz")
        config.resolution_bits = _integer(pwm.get("resolution_bits", DEFAULT_PWM_RESOLUTION_BITS), "pwm: resolution_bits")
    error = check_pwm_pair(config.frequency_hz, config.resolution_bits)
    if error:
        raise ParseError(error)
    if "pins" not in root:
        raise ParseError("configuration: missing pins")
    pins = _object(root["pins"], "pins")
    names: set[str] = set()
    for label, raw in pins.items():
        config.pins[label] = _pin_config(label, raw, config, names)
    pwm_count = sum(pin.function is Function.PWM for pin in config.pins.values())
    if pwm_count > MAX_PWM_CHANNELS:
        raise ParseError("PWM channel limit exceeded: at most 8 PWM pins are supported")
    normalized = serialize(config)
    if len(normalized.encode("utf-8")) > MAX_JSON_BYTES:
        raise ParseError("normalized configuration larger than 8192 bytes")
    return config


def _pin_json(pin: PinConfig) -> dict[str, Any]:
    result: dict[str, Any] = {"function": pin.function.value, "name": pin.name}
    if pin.function is Function.ADC:
        result.update(median_length=pin.median_length, average_length=pin.average_length,
                      threshold=pin.threshold, attenuation=pin.attenuation)
    elif pin.function is Function.DIGITAL_INPUT:
        result.update(debounce_scans=pin.debounce_scans, pull=pin.pull.value)
    else:
        result["initial_value"] = pin.initial_value
    return result


def to_document(config: Configuration) -> dict[str, Any]:
    return {
        "version": 1,
        "scan_interval_ms": config.scan_interval_ms,
        "pwm": {"frequency_hz": config.frequency_hz, "resolution_bits": config.resolution_bits},
        "pins": {candidate.label: _pin_json(config.pins[candidate.label])
                 for candidate in PINS if candidate.label in config.pins},
    }


def serialize(config: Configuration, *, indent: int | None = None) -> str:
    return json.dumps(to_document(config), ensure_ascii=True, separators=(",", ":") if indent is None else None,
                      indent=indent)


def validate(config: Configuration) -> list[str]:
    try:
        parsed = parse_json(serialize(config))
    except ParseError as exc:
        return [str(exc)]
    return [] if parsed == config else ["configuration is not normalized"]
