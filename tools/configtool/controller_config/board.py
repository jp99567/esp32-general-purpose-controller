"""The firmware-aligned ESP32-WROOM-32 30-pin board table."""

from dataclasses import dataclass
from enum import Enum


class Function(str, Enum):
    DIGITAL_INPUT = "digital_input"
    DIGITAL_OUTPUT = "digital_output"
    PWM = "pwm"
    ADC = "adc"


class Pull(str, Enum):
    NONE = "none"
    UP = "up"
    DOWN = "down"


@dataclass(frozen=True)
class Pin:
    label: str
    gpio: int
    adc1_channel: int | None = None
    adc2: bool = False
    input_only: bool = False
    no_internal_pull: bool = False
    boot_strap: bool = False
    console: bool = False


PINS = (
    Pin("D15", 15, adc2=True, boot_strap=True),
    Pin("D2", 2, adc2=True, boot_strap=True),
    Pin("D4", 4, adc2=True),
    Pin("RX2", 16),
    Pin("TX2", 17),
    Pin("D5", 5, boot_strap=True),
    Pin("D18", 18),
    Pin("D19", 19),
    Pin("D21", 21),
    Pin("RX0", 3, console=True),
    Pin("TX0", 1, console=True),
    Pin("D22", 22),
    Pin("D23", 23),
    Pin("D13", 13, adc2=True),
    Pin("D12", 12, adc2=True, boot_strap=True),
    Pin("D14", 14, adc2=True),
    Pin("D27", 27, adc2=True),
    Pin("D26", 26, adc2=True),
    Pin("D25", 25, adc2=True),
    Pin("D33", 33, adc1_channel=5),
    Pin("D32", 32, adc1_channel=4),
    Pin("D35", 35, adc1_channel=7, input_only=True, no_internal_pull=True),
    Pin("D34", 34, adc1_channel=6, input_only=True, no_internal_pull=True),
    Pin("VN", 39, adc1_channel=3, input_only=True, no_internal_pull=True),
    Pin("VP", 36, adc1_channel=0, input_only=True, no_internal_pull=True),
)

NON_CONFIGURABLE = frozenset(("3V3", "VIN", "GND", "EN"))
RESERVED_NAMES = frozenset(("availability", "config", "request", "response"))


def pin(label: str) -> Pin | None:
    return next((candidate for candidate in PINS if candidate.label == label), None)


def allowed_functions(candidate: Pin) -> tuple[Function, ...]:
    if candidate.console or candidate.boot_strap:
        return ()
    result = [Function.DIGITAL_INPUT]
    if not candidate.input_only:
        result.extend((Function.DIGITAL_OUTPUT, Function.PWM))
    if candidate.adc1_channel is not None and not candidate.adc2:
        result.append(Function.ADC)
    return tuple(result)


def function_error(candidate: Pin, function: Function) -> str | None:
    if candidate.console:
        return f"{candidate.label} is reserved for the UART0 console"
    if candidate.boot_strap:
        return f"{candidate.label} is a reserved boot-strapping pin"
    if function in (Function.DIGITAL_OUTPUT, Function.PWM) and candidate.input_only:
        return f"{candidate.label} is input-only and does not support {function.value}"
    if function is Function.ADC:
        if candidate.adc2:
            return f"{candidate.label} is an ADC2 pin; ADC2 is not supported"
        if candidate.adc1_channel is None:
            return f"{candidate.label} has no ADC1 channel"
    return None


def pull_error(candidate: Pin, pull: Pull) -> str | None:
    if pull is not Pull.NONE and candidate.no_internal_pull:
        return f"{candidate.label} has no internal pull-up or pull-down"
    return None
