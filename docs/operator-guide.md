# Station operator and integrator guide

**Draft, not a release qualification.** This describes the current ESP32-WROOM-32 30-pin firmware. Recorded target evidence includes [serial Wi-Fi commissioning](../TASKS.md#m32-f2-serial-wi-fi-commissioning), [empty-map management](../TASKS.md#m54-configget-and-configset), and the [ADC divider and digital loopback](../TASKS.md#m61-integration-test-plan-and-reproducible-procedures). The complete worked sequence below, PWM, TLS, broker-only outage and several recovery cases have not been run end-to-end on target. See the individual task evidence; host tests and builds are not hardware verification.

## Safety and preparation

- Inspect the actual board, pin labels and wiring before enabling outputs. Use 3.3 V logic, never 5 V; do not connect an output to a driven source. Power off before rewiring. The output level during reset and boot is not guaranteed: use external circuitry if a safe boot state is required.
- `D2`, `D5`, `D12`, `D15` are reserved boot-strapping pins; `RX0` and `TX0` are reserved for the console. `D4` is allowed for digital input, output and PWM but its behavior on this board across reset is still unverified. `D34`, `D35`, `VN`, `VP` are input-only and have no internal pulls. ADC is restricted to ADC1: `D32`, `D33`, `D34`, `D35`, `VP`, `VN`. The [board table](../README.md#board-definition-m05-host-tested-labels-physically-confirmed-in-m08) lists the other GPIO labels.
- Protect the serial host, cable, board and broker. UART credentials are plaintext and NVS is not encrypted by these commands. Use an authenticated broker and topic ACLs; `mqtt://` is unencrypted and suitable only on a trusted network. `mqtts://` and `wss://` use the ESP-IDF certificate bundle for server verification; test your broker's certificate and access before deployment.
- Use a serial terminal at **115200 baud, 8-N-1**, and disable terminal local echo and recording. The console itself never echoes input, has no history or cursor editing, and supports backspace; asynchronous logs can interleave with the prompt. Press Enter to submit. Opening some USB serial adapters can reset the board.
- Build and authorized flash/monitor instructions are in [README](../README.md#build-flash-and-monitor). Do not erase flash for ordinary recovery: it destroys Wi-Fi, MQTT and I/O settings.

## Serial console and commands

Wi-Fi commissioning uses `wifi_set`, not SoftAP. A missing SSID leaves local I/O and the serial console available. Wi-Fi uses DHCP; changing settings or restarting can affect attached equipment. Commands have a 1,024-byte text limit, excluding the terminator. Double-quote arguments containing spaces; supported backslash escapes include space, quote and backslash. Never put real credentials in a shell command, shell history, screenshots or logs.

| Syntax | Availability | Example response | Settings write / reboot |
|---|---|---|---|
| `help` | Serial and MQTT `request` | Command list, then `OK` | Neither |
| `status` | Serial and MQTT | `Wi-Fi: IP acquired; MQTT settings: loaded at startup` then `OK` | Neither; MQTT settings status is not a broker-connection test |
| `reboot` | Serial and MQTT | `OK` | Reboots; no settings write |
| `flush_all` | Serial and MQTT | `OK`, or `ERROR MQTT unavailable` | Neither; requests an input flush |
| `wifi_set "SSID" "PASSWORD"` | Serial only | `OK rebooting` | Stores SDK-managed Wi-Fi settings and reboots on success |
| `wifi_reset` | Serial only | `OK rebooting` | Restores SDK Wi-Fi settings and reboots on success |
| `mqtt_get` | Serial only | `uri=<redacted> username=<redacted> password=<redacted> base-path=home station=node` then `OK` | Neither; reads **stored**, not necessarily active, settings |
| `mqtt_set --uri URI --base-path PATH --station NAME [--username USER] [--password PASSWORD]` | Serial only | `OK reboot required` | Stores MQTT settings; no automatic reboot |

On an error, expect `ERROR` and a reason; invalid input or a failed Wi-Fi write/reset does not reboot. A failed storage operation does not guarantee old flash contents survived. `mqtt_get` may return `ERROR settings unavailable` and never reveals the URI or credentials. `mqtt_set` replaces the settings as a whole: omitted username/password become empty. URI is at most 256 printable ASCII bytes, no spaces, with `mqtt://`, `mqtts://`, `ws://` or `wss://`, a nonempty host and optional port 1–65535. Each optional credential is at most 128 printable ASCII bytes. Avoid embedding credentials in the URI.

For `wifi_set`, SSID is 1–32 printable ASCII bytes; password is empty for an open network, 8–63 printable ASCII bytes, or 64 hexadecimal digits. For example, enter `wifi_set "My SSID" "your-password"` **in the serial terminal**, replacing both placeholders; success immediately restarts. `wifi_reset` clears SDK Wi-Fi settings, not intentionally the separate MQTT or I/O settings; re-enter credentials afterward. No full NVS erase is implied. Open-network setup and preservation across reset still need target checks.

## MQTT contract

Set the station prefix `P = <base-path>/iodev/<station>/`, for example `home/iodev/node/`. Base path has 1–128 bytes, slash-separated nonempty segments; each segment and station name uses 1–32 ASCII letters, digits, `_` or `-`, case-sensitive. There is no leading/trailing slash. The station uses a clean session, 30-second keepalive, automatic reconnect and starts MQTT after acquiring an IP.

| Topic after `P` | Direction | Payload | QoS | Retain |
|---|---|---|---:|---|
| `availability` | station → broker | `1` online; `0` offline | 1 | Yes |
| `<digital-input-name>` | station → broker | Debounced `0` or `1` | 1 | Yes |
| `<adc-name>` | station → broker | Completed filtered raw decimal value, nominally 0–4095 | 1 | Yes |
| `<digital-output-name>` | controller → station | `0` or `1` | 1 subscription | Publisher choice |
| `<pwm-name>` | controller → station | Duty `0` through `2^resolution_bits - 1` | 1 subscription | Publisher choice |
| `config/get` | controller → station | Empty payload | 2 | No |
| `config/set` | controller → station | Complete JSON configuration | 2 | No |
| `config` | station → controller | Stored normalized JSON for a successful get | 2 | No |
| `config/result` | station → controller | JSON result of set or get error | 2 | No |
| `request` | controller → station | `help`, `status`, `reboot`, or `flush_all` | 2 | No |
| `response` | station → controller | Plain text command result | 2 | No |

Subscribe at the indicated QoS to receive the publisher's QoS; a broker can grant or deliver less and a downgraded grant is logged. Output payloads are **1–10 ASCII decimal digits only**: no sign, spaces or newline. Invalid or out-of-range commands do not change the output. Outputs have no state or acknowledgment topic; observe the physical effect separately. Retained output commands are accepted and can override the configured initial output on subscription, including after reconnect. Inspect retained commands before enabling a pin.

Never retain management requests. The station rejects requests it can identify as retained, but MQTT 3.1.1 may clear the retain flag on live delivery, so that protection cannot identify every retained request. Serialize management operations: a concurrent request may return `ERROR busy` or a JSON busy error, and a full bounded queue/outbox can prevent a reply. MQTT reboot attempts to send its response, waits at most 5 seconds for QoS 2 completion, then attempts offline availability for up to 1 second before restart.

Online `1` is published after subscriptions are established; a retained QoS 1 last will publishes `0` on unexpected loss, and graceful shutdown attempts `0`. Allow for detection delay; a broker that is itself down cannot serve availability. Local I/O is designed to continue with the last output values during network loss. On connection/reconnection the station flushes latest inputs, bypassing thresholds; `flush_all` requests the same kind of input-only flush, not a separate topic. No offline history is kept; intermediate values can be coalesced. The device does not clear old retained inputs, even after a pin is removed: the broker owner manages them. A fresh subscription receives the broker's retained value, which might predate the current boot.

Digital input state starts at 0 until debounced. ADC is not published until a filter block has completed using successful samples; its first valid result is published even if zero. Afterward the last completed result survives read errors and reconnects. A retained value already at the broker may still be older than that first valid result. Outbox behavior across repeated outages and continuous sampling/output retention remain hardware checks, not guarantees demonstrated by the smoke tests.

## Configuration JSON

Save a complete replacement; there are no patches. This example uses all four functions and the shared PWM timer. **Do not activate it until its pin wiring and output loads are safe.** The example is validated against the parser but has not been run as a complete map on target.

```json
{
  "version": 1,
  "scan_interval_ms": 20,
  "pwm": {"frequency_hz": 1000, "resolution_bits": 10},
  "pins": {
    "D18": {"function": "digital_input", "name": "switch", "debounce_scans": 2, "pull": "none"},
    "D19": {"function": "digital_output", "name": "relay", "initial_value": 0},
    "D25": {"function": "pwm", "name": "motor", "initial_value": 0},
    "D34": {"function": "adc", "name": "sensor", "median_length": 5, "average_length": 10, "threshold": 5, "attenuation": "12db"}
  }
}
```

| Field | Requirement and behavior |
|---|---|
| `version` | Required; version 1. |
| `scan_interval_ms` | Required, 1–2,147,483,640 before rounding; common to ADC and digital inputs. Rounded up to a 10 ms tick: 7 → 10, 15 → 20. Actual timing and jitter are not hard real-time guarantees. |
| `pwm` | Optional object; `frequency_hz` defaults to 1000, range 1–40,000,000; `resolution_bits` defaults independently to 10, range 1–20. The pair must also be achievable with the 80 MHz APB clock, even with no PWM pins. One shared low-speed timer, at most eight PWM outputs. |
| `pins` | Required object, may be empty; keys are exact board labels. At most 19 eligible pins, subject to function limits. Each pin requires `function` and a unique `name`. |
| Digital input | `function: "digital_input"`; required `debounce_scans` 1–2,147,483,646; optional `pull` `none` (default), `up`, `down`, subject to pin capability. A change requires that many consecutive scans. |
| Digital output | `function: "digital_output"`; optional `initial_value` 0 or 1, default 0. |
| PWM output | `function: "pwm"`; optional `initial_value` 0 through `2^resolution_bits - 1`, default 0. Per-pin `frequency_hz` and `resolution_bits` are rejected. |
| ADC input | `function: "adc"`; required `median_length` 1–255 and `average_length` 1–65535. Even median lengths are increased by one. Optional `threshold` 0–2,147,483,646 (default 0); optional `attenuation` `0db`, `2.5db`, `6db`, `12db` (default `12db`). |

Names use 1–32 case-sensitive ASCII letters, digits, `_` or `-`; `availability`, `config`, `request`, `response` are reserved. Each pin accepts only its own fields; unknown or duplicate keys and invalid pins reject the entire document. JSON and normalized output are each limited to 8,192 bytes. Numeric JSON fields use cJSON integer conversion: fractions truncate toward zero before validation (e.g. 10.5 → 10), and exponents are accepted; use integers to avoid surprises. Huge saturated values are rejected.

For each ADC, non-overlapping blocks of N successful raw samples produce medians, then M medians produce an integer average; one result takes N × M successful samples, nominally N × M × scan interval. Failed reads do not contribute. A normal ADC update publishes only when the absolute difference from the last accepted publication is **greater than** `threshold`; equality does not publish. Digital changes are debounced independently.

Raw ADC codes are not calibrated voltages. The [ESP32 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf) gives eFuse-Vref-calibrated effective ranges of 100–950 mV (`0db`), 100–1250 mV (`2.5db`), 150–1750 mV (`6db`), and 150–2450 mV (`12db`). These are not guarantees for raw readings or GPIO electrical limits; do not assume 3.3 V is measurable.

`config/set` validates then saves the **whole** normalized configuration. Success is `{"success":true,"reboot_required":true}` on `config/result`; an invalid set returns `{"success":false,"error":"..."}` and leaves the prior stored configuration unchanged. A storage failure is reported but its persistent outcome is not guaranteed. Saving does **not** change active I/O. `config/get` with an empty payload returns the stored configuration on `config`, with defaults, rounded scan interval, normalized median and shared PWM settings included. It may differ from active I/O until an explicit reboot; if none is stored, the result topic reports `no stored configuration`. On boot a missing/invalid stored map uses an empty I/O map and preserves the stored data for diagnosis.

## Worked setup and operation

This example assumes an authorized, safely wired board, an anonymous broker at `192.168.77.1:1883` on a trusted network and Mosquitto clients. Adjust the broker and prefix for your site. The **combined** example and PWM/ADC parts still await a target run; see [recorded evidence](../TASKS.md#m61-integration-test-plan-and-reproducible-procedures).

1. In a trusted serial terminal, enter `wifi_set "My SSID" "your-password"` with actual credentials; wait for `OK rebooting` and IP acquisition. Then enter `mqtt_set --uri mqtt://192.168.77.1:1883 --base-path home --station node`; expect `OK reboot required`. Enter `mqtt_get` for the redacted stored settings and `reboot` to apply them. The firmware connects after IP acquisition.
2. Save the JSON example above as `station.json`. In a separate shell, start this observer **before** requests; it displays QoS and retain flags. Wait for availability `1`. A new subscription can receive a previously retained availability value, so confirm current connectivity when in doubt.

   ```sh
   mosquitto_sub -h 192.168.77.1 -p 1883 -q 2 -F '%I %t qos=%q retain=%r payload=%p' -t 'home/iodev/node/#'
   ```

3. Before replacing a map, request and preserve the existing one if present. Send the get below and copy the response from `config` to a safe file; an error on `config/result` can mean none was stored. Wait for each reply before the next request.

   ```sh
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/config/get -n
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/config/set -f station.json
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/config/get -n
   ```

   Expect `config/result` success, then the normalized map on `config`. The old active map still controls the pins. After confirming wiring and retained output commands, explicitly reboot:

   ```sh
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/request -m reboot
   ```

   Expect `response OK`, best-effort availability `0`, then `1`. New inputs are flushed when valid. Observe `switch` and `sensor` on the continuous subscriber. To read the broker's latest retained sensor value separately:

   ```sh
   mosquitto_sub -h 192.168.77.1 -p 1883 -q 1 -t home/iodev/node/sensor -F 'qos=%q retain=%r payload=%p' -C 1 -W 10
   ```

4. With the D19 load verified safe, command it and independently observe the load or a probe:

   ```sh
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 1 -t home/iodev/node/relay -m 1
   mosquitto_pub -h 192.168.77.1 -p 1883 -q 1 -t home/iodev/node/relay -m 0
   ```

   There is no output acknowledgment. To request fresh input publications use `mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/request -m flush_all`; wait for `response OK` and input messages. When finished, restore the saved complete map using `config/set`, verify `config/get`, reboot, and verify again. If no map was stored initially, an empty map is a safe I/O fallback, but storing it is a change rather than restoring absence. Retained input topics remain at the broker.

## Troubleshooting and recovery

- **Wi-Fi loss:** check local `status`, AP power, credentials and DHCP. The station retries automatically; the console should remain available. Re-enter correct credentials with `wifi_set` if necessary, or use `wifi_reset` only when intentionally clearing SDK Wi-Fi settings, then commission again. Expect a reboot on successful change. Never assume a write failure preserved old credentials.
- **Broker loss:** verify host, port, authentication, TLS trust and network access. `status` reports loaded settings, not MQTT connectivity. Inspect broker subscriptions and availability, wait for reconnect and a fresh input flush; retain/LWT can be delayed. No historical input events are replayed. Before restoring service, account for retained output commands.
- **Rejected configuration:** read `config/result`, correct the reported field, pin, size, name or shared PWM pair, and resend the complete document. Use `config/get` to check the stored map; a successful save still needs reboot. If storage itself failed or power was interrupted, do not assume either old or new map survived: inspect the stored response and boot logs, keep wiring safe, and restore a known valid map. Do not erase flash as a first step.
- **No expected input:** confirm the active map was rebooted in, wiring and input levels are safe, topic/prefix matches, and the ADC has completed N × M successful samples. A threshold can suppress a normal update; issue `flush_all`. Compare live messages with fresh retained reads: retained data alone may be old. Digital startup 0 is not proof of a measured low level. See the [divider follow-up procedure](../README.md#confirmed-divider-fixture--adc-and-digital-loopback).
