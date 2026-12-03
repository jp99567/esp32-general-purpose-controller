# ESP32 controller configuration tool

Status: proposed companion plan for review  
Repository destination: `tool/PLAN.md`  
Date: 2026-11-30

## 1. Goal and dependencies

Build a Python desktop tool that creates, validates, imports, and exports configuration JSON for the project's classic ESP32-WROOM-32 30-pin board. It can read the stored configuration from a running controller, send a complete replacement over MQTT, and issue an explicit reboot to activate a saved configuration.

The offline editor is useful on its own. The MQTT transport can be implemented against a test broker and a simulated station while the firmware is in development. Real-device verification depends on firmware M5.4 for stored configuration get/set and M5.5 for reboot behavior. Confirm the deployed topic, result, and command formats against M5 before marking integration complete.

The firmware repository is authoritative for accepted values and board capabilities. The inspected `master` commit `f86b2a2` still models PWM frequency and resolution per pin. The project owner has since approved one shared timer. This plan targets the approved top-level `pwm` object, with integration gated on the firmware schema change landing. The tool exports one schema shape for the supported firmware.

### v1 scope

- One board profile and one selected station at a time.
- Offline form editor, JSON preview, import, export, and copy.
- MQTT read stored configuration, send replacement, and a separate reboot action.
- Linux first, using a Python virtual environment.

Future scope includes station discovery, fleet management, other board profiles, live I/O control or monitoring, a broker bundled with the tool, credential provisioning, and installer builds.

## 2. Stack and project layout

Use **Python 3.11+**, **PySide6 with Qt Widgets**, and **Eclipse Paho MQTT 2.x** with callback API VERSION2. Qt Widgets fits a native desktop application built around forms, tables, file dialogs, and keyboard navigation. Keep Python package metadata and a tested dependency set in `tool/`, independent of the ESP-IDF build. Use the standard library for JSON and files, and use pytest for headless tests.

| Location | Responsibility |
|---|---|
| `tool/PLAN.md`, `tool/README.md` | Implementation plan and setup, usage, test, and compatibility instructions |
| `tool/pyproject.toml` | Python package, entry point, and dependencies |
| `tool/controller_config/board.py` | Board label and capability table traceable to the firmware |
| `tool/controller_config/config.py` | Plain Python configuration model, validation, and JSON import/export |
| `tool/controller_config/mqtt_client.py` | Paho adapter and management operation state |
| `tool/controller_config/window.py` | Qt window, form, preview, and message rendering |
| `tool/tests/` | Fixtures, unit tests, and optional broker integration tests |

Keep schema logic independent of Qt and Paho. Use one configuration model and one JSON serializer for the editor preview, export, and MQTT payload. Start with the small modules above and split them only when the code needs it.

## 3. Editor and user workflow

Use one main window with connection controls, a pin table, an editor for the selected pin, and a read-only JSON preview. Show configuration-wide scan interval and PWM settings above the pin table.

1. **New** opens an empty pin map. **Open JSON** loads a previously saved document. Both work offline.
2. The pin table uses printed labels, shows the selected function and logical name, and offers **Unused** plus only the functions allowed on that pin. Changing the function displays its relevant fields. Reserved pins are visible with a reason and cannot be assigned.
3. The preview shows the effective JSON, including a scan interval adjusted to the tick grid and any changed ADC median length. Put validation messages next to the affected pin or configuration field. **Save JSON** and **Copy JSON** use the validated payload. Save, copy, and send require a valid document.
4. **Read stored config** fetches a configuration from the selected station. If the editor has unsaved changes, confirm before replacing the draft. Label the result **Stored on controller**.
5. **Send configuration** identifies the station and confirms that the entire stored pin map will be replaced. A successful device response is shown as **Stored** with the reported reboot requirement. Keep the draft visible on failure and show the controller's error.
6. **Reboot controller** is a separate explicit action with the station shown in the confirmation. Enable it after a confirmed save that requires reboot. A command reply confirms the response the firmware sent. Label actual activation as unverified unless supported by a separate device observation.

Keep file and firmware state distinct. Saving a local file, getting a broker acknowledgment, persisting on the device, and activating configuration are different events.

## 4. JSON contract

Root fields are required `version: 1`, `scan_interval_ms` and `pins`, plus optional `pwm`. Prefer a compact, deterministic UTF-8 payload with explicit defaults and the effective values. The preview may display an indented rendering. Show the size of the payload actually sent. Enforce the firmware's **8,192-byte** limit before import parsing and on the outgoing encoded JSON.

~~~json
{
  "version": 1,
  "scan_interval_ms": 20,
  "pwm": {"frequency_hz": 1000, "resolution_bits": 10},
  "pins": {
    "D34": {"function": "adc", "name": "adc1", "median_length": 5, "average_length": 10, "threshold": 0},
    "D18": {"function": "digital_input", "name": "in0", "debounce_scans": 3, "pull": "none"},
    "D19": {"function": "digital_output", "name": "out0", "initial_value": 0},
    "D25": {"function": "pwm", "name": "pwm0", "initial_value": 512}
  }
}
~~~

| Field or rule | Editor behavior |
|---|---|
| `scan_interval_ms` | Default 10. Positive integer request up to 2,147,483,640 ms, rounded up to a 10 ms multiple. Show examples such as 7 → 10 and 15 → 20. |
| Pin labels | Use exact printed labels such as `RX2` and `VP`. Omit unused pins. Reserve `D2`, `D5`, `D12`, `D15`, `RX0`, and `TX0`. Exclude power and EN from assignments. |
| Functions | ADC only on the six exposed ADC1 pins. `D4` supports digital input, digital output, and PWM. GPIO34/35/36/39 are input-only and have no internal pulls. Use the board table for the remaining pin restrictions. |
| Logical name | Required, case-sensitive ASCII `[A-Za-z0-9_-]{1,32}`, unique across all configured pins. Reserve `availability`, `config`, `request`, and `response`. |
| ADC | Require median length 1–255 and average length 1–65,535. Normalize an even median length to the next odd value. Threshold defaults to 0 and accepts 0–2,147,483,646. |
| Digital input | Require `debounce_scans` in 1–2,147,483,646. Pull defaults to `none`. Offer `up` and `down` where internal pulls are supported. |
| Digital output | `initial_value` defaults to 0 and accepts 0 or 1. |
| Shared PWM | `frequency_hz` defaults to 1,000 and `resolution_bits` to 10. Validate the pair against the final firmware rule for the 80 MHz APB clock, with an eight-output limit. Each PWM pin retains its own `initial_value`, default 0 and maximum `2^resolution_bits − 1`. Export shared settings once at the root. |

The tool generates only integer JSON values. Support import of that canonical integer form, including normalized documents returned by the device. Report invalid input, duplicate keys, unknown fields, and old per-pin PWM settings without partially loading the draft. Canonical integer import is a proposed v1 simplification. Firmware may also accept fractional or exponent-form number tokens through cJSON. The firmware remains the final validator of the sent document.

Use fixture-based parity checks against firmware expectations for reserved pins, ADC1 and pull restrictions, PWM limits, and numeric normalization. Keep the small Python board table aligned with `components/board/include/board.hpp`. Avoid building a separate schema generation system for v1.

## 5. MQTT integration

Connection fields are broker host, port, TLS, optional username and password, base path, and station name. Use MQTT 3.1.1 initially, subject to the deployed firmware contract. When TLS is enabled, verify the broker certificate and hostname, with a CA file when required. Keep passwords in memory and out of exported configurations, connection logs, and stored preferences. Persisting the last non-secret endpoint is optional.

Base path segments and station name use the same ASCII name rule. The base path is required, has no empty segments or leading/trailing slash, and is at most 128 bytes. Show the exact target prefix before sending.

For `P = <base_mqtt_path>/iodev/<station_name>/`, the current proposed firmware mapping is:

| Action | Publish | Wait for |
|---|---|---|
| Read stored configuration | `P + config/get` with an empty payload | `P + config` with stored normalized JSON, or an error on `P + config/result` |
| Send full replacement | `P + config/set` with validated UTF-8 JSON | `P + config/result` with application success or error and any reboot requirement |
| Reboot | `P + request` with the plain text `reboot` | `P + response` with the command result defined in M5 |

Use QoS 2 for management publishes and subscriptions, and retain=false for every outgoing management message. Wait for the reply subscriptions to be acknowledged before enabling operations. Treat failure to receive the requested subscription QoS as a connection/configuration error. Keep one outstanding operation, bound the response wait, and handle disconnects and a no-response timeout visibly. A broker acknowledgment confirms transport progress. The matching controller response is the evidence for save success.

Until the firmware defines correlation IDs, use a single management client per station during an operation. Handle only the expected topic for the pending operation and ignore retained management replies. After a timeout or disconnect during a save, mark the result **Unknown** and let the user read stored configuration to resolve it. Do not automatically resend a save or reboot. Keep the timed-out operation from accepting later replies as current results.

Drive network work through Paho's background loop and forward events to the Qt main thread through signals. The UI must remain responsive while connecting or awaiting a device reply. Use a fake transport for routine tests and a broker plus simulator for end-to-end protocol tests without hardware.

## 6. Implementation and acceptance

| Step | Deliverable | Acceptance |
|---|---|---|
| 1. Offline model | Board table, schema validation, load/save, normalization | Empty and mixed-pin fixtures round-trip deterministically. Invalid and oversized imports leave the draft intact. Test reserved labels, ADC2 rejection, input-only and pull restrictions, duplicate/reserved names, 254 → 255, 15 → 20, PWM duty bounds, and rejection of a ninth PWM pin. |
| 2. Desktop editor | Qt window, pin editor, preview, file dialogs | Create a mixed configuration from scratch, correct an invalid field in place, export, reopen, and get the same effective configuration. All offline actions work with the broker unavailable. |
| 3. MQTT transport | Connection, read, send, and reboot controls | A broker and simulated station confirm exact topics, payloads, QoS, non-retention, application success/error handling, and timeout/disconnect behavior. A save never triggers a reboot by itself. |
| 4. ESP32 integration | Test against real firmware with shared PWM and M5 management support | Read the stored configuration, send a change, verify normalized read-back using a fresh get, and show that it activates after an explicit reboot. Record the firmware commit, tool version, broker version, tested station, and results. |

Complete steps 1 and 2 independently of M5. Review the firmware's final MQTT contract before declaring steps 3 and 4 complete. Record any differences between the simulator and the real station explicitly.

## Sources

- [Firmware baseline reviewed](https://github.com/jp99567/esp32-general-purpose-controller/commit/f86b2a2aed99dd1e826c0bb8468df1fe452e5ae5)
- [Firmware plan](https://github.com/jp99567/esp32-general-purpose-controller/blob/master/PLAN.md)
- [Firmware decisions](https://github.com/jp99567/esp32-general-purpose-controller/blob/master/DECISIONS.md)
- [Board definition](https://github.com/jp99567/esp32-general-purpose-controller/blob/master/components/board/include/board.hpp)
- [Qt for Python](https://doc.qt.io/qtforpython-6/)
- [Eclipse Paho MQTT Python client](https://eclipse.dev/paho/files/paho.mqtt.python/html/client.html)
