# Generic ESP32 I/O device — development plan

Status: final planning baseline, iteration 7. Target: version 1. This is a specification and implementation roadmap, not an implementation. Requirements marked **Required** reflect agreed behavior; **Default** denotes an implementation choice proposed during planning and adopted provisionally to unblock development. Review defaults before freezing the protocol. Do not silently expand scope.

## 1. Goal and platform

Build a generic, remotely configurable I/O station with digital inputs, digital outputs, PWM outputs and filtered ADC inputs. MQTT is the default remote interface. A minimal line-oriented local console supports commissioning and management. The device must continue local I/O processing independently of network connectivity.

**Default:** target the classic ESP32-WROOM-32 30-pin development board, Linux development host, native ESP-IDF and C++ (no Arduino). Use native ESP-IDF drivers and FreeRTOS; select and pin a supported ESP-IDF release before implementation, recording component versions and build instructions. Avoid unnecessary abstraction layers and third-party frameworks. Board labels are translated at the configuration boundary; core code uses native ESP-IDF identifiers.

## 2. Functional requirements

### 2.1 GPIO and board mapping (IO-001–002)

**Required:** each configured physical pin has one function and a logical name. Supported functions: digital input, digital output, PWM and ADC. Unconfigured pins are not application I/O. Use the physical labels printed on the board in configuration and logical names in MQTT. The board-specific mapping is separate from the core.

**Default:** validate unique logical names, reserved names, GPIO capabilities, peripheral resource conflicts and console pin reservations. Reject invalid configurations as a whole. Reserve UART0 GPIO1/3 for console. Warn about boot-strapping pins and electrical startup constraints. GPIO34/35/36/39 are input-only and lack internal pulls. Use ADC1 with Wi-Fi; reject ADC2 configurations in v1 rather than promise reliable concurrent operation. Verify actual board and pin labels before freezing the board definition.

Candidate board mapping (USB at top, top-to-bottom; verify against hardware):

| Left | Right |
|---|---|
| 3V3 | VIN |
| GND | GND |
| D15 | D13 |
| D2 | D12 |
| D4 | D14 |
| RX2 (16) | D27 |
| TX2 (17) | D26 |
| D5 | D25 |
| D18 | D33 |
| D19 | D32 |
| D21 | D35 |
| RX0 (3) | D34 |
| TX0 (1) | VN (39) |
| D22 | VP (36) |
| D23 | EN |

ADC1 exposed channels: VP/GPIO36 ch0, VN/GPIO39 ch3, D32 ch4, D33 ch5, D34 ch6, D35 ch7. Power and EN are not configurable GPIOs. Boot straps include GPIO0, 2, 5, 12 and 15; GPIO0 is not on the listed headers. Hardware must respect 3.3 V logic and ADC input limits; do not assume full 3.3 V ADC measurement range.

### 2.2 Periodic acquisition (ADC-001–009)

**Required:** one configurable positive sampling interval T, common to all enabled ADC and digital inputs. Each ADC channel has independent median block length N, average block length M and integer publication threshold H. Acquire one raw integer sample per enabled ADC channel per scan. Use non-overlapping median blocks followed by non-overlapping average blocks of medians. No sliding windows.

- N: 1–255; even values within range are automatically increased by one. Reject zero, negative and out-of-range values before narrowing.
- M: 1–65535 (unsigned 16-bit limit); reject zero and out-of-range values.
- H: nonnegative integer, default 0. Compare absolute difference between newly completed result and last published value; publish only when difference > H.
- A completed result consumes exactly N × M raw samples, nominally every N × M × T. Channels operate independently. N or M equal to 1 is valid.
- Initialize ADC result to 0. Flush publishes latest completed result (0 if none), not partial results, and does not reset filters.
- Do not impose arbitrary practical limits merely because a valid setting produces slow or undesirable behavior. Prevent overflow, division by zero and resource failures.

**Default:** use ADC oneshot, raw 12-bit counts, fixed attenuation selected and documented for target hardware; integer average truncates toward zero. Use a preallocated uint16 median buffer (max 510 bytes/channel), running uint32 sum and counter for average; no average sample buffer. Maximum sum at 12 bits is 4095 × 65535 = 268365825. Use widened arithmetic for comparisons and interval calculations. Validate all conversions and scheduler limits. Failed samples must not be treated as valid zero readings; log rate-limited errors and document timing impact. Use monotonic periodic scheduling, no unbounded catch-up bursts, and measure scan overruns. No dynamic allocation or network waits in the periodic acquisition path.

### 2.3 Digital inputs

**Required:** scan at the same interval as ADC. Per-input debounce is a positive integer number of consecutive scans with the same candidate value; 1 means immediate acceptance. Publish on debounced state change and flush. Reset candidate count when raw value changes; accept a new state only after the configured count.

**Default:** initial reported state 0 until debounced reading established; support configurable pull none/up/down, default none; reject unsupported pulls. Saturate counters or otherwise prevent overflow.

### 2.4 Digital and PWM outputs (OUT-001–002)

**Required:** each output has configurable initial value, default 0. PWM frequency and resolution configurable with moderate defaults. Master sends raw integer value on logical output topic. Strictly one-way: no output state topic, no application-level acknowledgement, no output in flush_all. Preserve current outputs during network loss. Configuration changes activate after reboot.

**Default:** digital values only 0 or 1; PWM duty integer 0 through (2^resolution_bits − 1), default frequency 1000 Hz, resolution 10 bits. Use native GPIO and LEDC, validate actual frequency/resolution and shared timer/channel constraints. Reject invalid payloads or ranges rather than clamp. Apply initial values before connecting to network; electrical state before firmware initialization is not guaranteed. Use external circuitry where safe boot state is necessary. Output commands are idempotent.

## 3. MQTT protocol

**Required:** station prefix P = `<base_mqtt_path>/iodev/<station_name>/`. Input and output payloads are plain decimal integer strings (like std::to_string), not JSON. Publish inputs on change and flush, retained. Never clear obsolete retained input topics; master manages them. Output updates are one-way. No dedicated flush_all topic.

| Relative topic | Direction | QoS | Retain |
|---|---|---:|---|
| `<adc_name>` | Device → master | 1 | Yes |
| `<digin_name>` | Device → master | 1 | Yes |
| `<digout_name>` | Master → device | 1* | Master choice* |
| `<pwm_name>` | Master → device | 1* | Master choice* |
| `availability` | Device → master | 1 | Yes |
| `config/get`* | Master → device | 2 | No* |
| `config/set`* | Master → device | 2 | No* |
| `config`* | Device → master | 2 | No* |
| `config/result`* | Device → master | 2 | No* |
| `request`* | Master → device | 2 | No* |
| `response`* | Device → master | 2 | No* |

*Provisional defaults: management topic names, output QoS/retention and non-retained management policy. QoS 2 for all configuration and management messages is required; both publisher and subscriber must use QoS 2. MQTT QoS 2 is not a guarantee of exactly-once application execution across crashes or new sessions. Use native ESP-MQTT.

**Required:** automatic reconnect, keepalive 30 seconds, retained availability `1` online and `0` offline, retained QoS 1 last will `0`; publish `0` on graceful shutdown when possible. Automatically flush inputs after connection/reconnection. No offline history; keep latest input state in RAM. I/O continues independently of MQTT.

**Default:** clean session, explicit subscriptions to configured outputs and management topics, bounded outgoing queues/outbox; prevent stale offline data replay from superseding fresh state. Do not enqueue ordinary input history while disconnected. Track last successfully accepted publication for threshold purposes; do not advance baseline on enqueue failure. Flush bypasses thresholds and updates baseline for accepted publications. Serialize publication bookkeeping and handle connection generations; verify ESP-MQTT outbox behavior experimentally. Publish online after subscriptions are established; synchronize latest inputs without losing concurrent updates. Accept retained output commands (master controls retain), which may override configured initial values on subscription; document this behavior. Reject retained management requests delivered on subscription where detectable; broker/master must never retain management requests. Reserve management topic names and disallow logical names containing MQTT separators/wildcards.

## 4. Commissioning and network management

**Required direction:** maximize reuse of existing Espressif Wi-Fi/network setup mechanisms; MQTT settings initially configured through minimal local command interface; remote application configuration uses JSON on dedicated MQTT topics. Do not implement a custom provisioning protocol or complex CLI.

**Default commissioning sequence:**

1. Flash identical firmware for board type. Initialize native NVS, console and network components.
2. If Wi-Fi not provisioned, start native Espressif provisioning (SoftAP preferred; confirm supported component/API for pinned SDK). Use existing Espressif client/tool, not a custom web portal. Protect provisioning with supported security and per-device proof of possession; document setup and recovery.
3. Native Wi-Fi driver persists credentials. Station mode and DHCP via esp_netif/lwIP. Use DHCP reservations if fixed addresses needed; static IP support deferred.
4. Configure MQTT broker URI, optional credentials, base path and station name via USB/UART console. Store independently in application NVS. Reboot to apply.
5. Establish MQTT after IP acquired. Device with empty I/O configuration remains manageable.
6. Master sends application JSON, receives validation/persistence result, then explicitly requests reboot to activate.

Use esp_wifi, esp_netif, esp_event, native provisioning and ESP-MQTT. Implement only a thin event-driven network lifecycle coordinator with bounded retry/backoff; do not recreate network protocols. Console remains available offline. Wi-Fi credentials remain SDK-managed, separate from MQTT and I/O configuration. Provide Wi-Fi reset/reprovisioning through local console. Never expose credentials in logs or ordinary configuration retrieval. Use authenticated broker access and topic ACLs; document TLS setup for untrusted networks and protect NVS secrets as appropriate. Plain MQTT should be limited to trusted test networks.

## 5. JSON application configuration

**Required direction:** dedicated MQTT get/set configuration, JSON format, activation after reboot. Physical board labels map to function and logical name. The exact schema and protocol below are provisional defaults.

```json
{
  "version": 1,
  "scan_interval_ms": 10,
  "pins": {
    "D34": {"function": "adc", "name": "adc1", "median_length": 5, "average_length": 10, "threshold": 0},
    "D35": {"function": "adc", "name": "adc2", "median_length": 3, "average_length": 4, "threshold": 5},
    "D18": {"function": "digital_input", "name": "digin0", "debounce_scans": 3, "pull": "none"},
    "D19": {"function": "digital_output", "name": "digout0", "initial_value": 0},
    "D25": {"function": "pwm", "name": "pwm0", "frequency_hz": 1000, "resolution_bits": 10, "initial_value": 0}
  }
}
```

**Default:** complete replacement, no JSON patches. Use Espressif-supported cJSON or equivalent native component. Validate syntax, exact integer types/ranges, duplicate keys, unknown fields, schema version, board mapping, logical names and resource constraints before saving. Require scan interval, pin function/name and filter/debounce lengths; apply documented defaults to threshold, pull and output settings. Initial empty map uses 10 ms scan interval. Reject invalid input without modifying previous valid configuration. Normalize even median lengths before storing. Persist normalized JSON as one NVS value (verify size limits and power-loss behavior); commit before reporting success, skip identical writes. Keep active and stored configurations distinct. On startup, validate stored configuration again; if missing or invalid, use empty safe I/O configuration and preserve management access; log failure, do not silently erase stored data. Bound payload size and reassemble fragmented MQTT messages safely before parsing; document limits.

`config/get` accepts empty payload and publishes stored normalized JSON on `config`. `config/set` accepts full JSON and publishes `config/result`, e.g. `{"success":true,"reboot_required":true}` or `{"success":false,"error":"D34 does not support digital output"}`. Get failures use result topic. No automatic reboot. No Wi-Fi/MQTT secrets in this document. Default to one outstanding management operation per station; correlation IDs deferred unless needed. Report persistence failures explicitly. Serialize management operations.

## 6. Minimal command interface (CMD-001–005)

**Required:** text/line-oriented commands with arguments, compatible with local console; one MQTT request and one response topic for management commands. No separate flush_all topic. Keep v1 minimal; no custom general-purpose language. Reuse native esp_console and argument parsing where practical; handlers return responses through originating transport rather than writing directly to UART. JSON configuration is separate from textual commands.

**Default command set:**

| Command | Local | MQTT | Purpose |
|---|---|---|---|
| help | Yes | Yes | List allowed commands |
| mqtt_get | Yes | No | Display MQTT settings, redacted |
| mqtt_set | Yes | No | Set MQTT settings persistently |
| wifi_reset | Yes | No | Reset provisioning, reboot/reprovision |
| status | Yes | Yes | Basic system/network status, no secrets |
| reboot | Yes | Yes | Restart, activate stored configuration |
| flush_all | Yes | Yes | Publish all enabled input values |

Provisional grammar: native console-style whitespace-separated arguments and quoting, one command per line/message. Responses plain text `OK` or `ERROR <reason>` with optional command-specific text. Example `mqtt_set --uri mqtt://192.168.1.100:1883 --base-path home --station station1`; finalize credential arguments and limits before implementation. No remote Wi-Fi/MQTT credential changes. Reject malformed or unauthorized commands. Ensure reboot response has a bounded opportunity to complete QoS 2 exchange before restart; no indefinite wait. Flush publishes latest ADC and debounced digital input values regardless of threshold; excludes outputs, never restarts acquisition. Internal automatic flush calls operation directly, not textual parser. Offline local flush may report unavailable; no historical queue.

## 7. Logging (LOG-001–008)

**Required:** standard ESP-IDF logger to console. Log network, configuration and management command events, significant errors; not ordinary published values or individual packets. Event-oriented rather than data-oriented.

**Default:** INFO normal level, WARN recoverable errors/disconnections/invalid input, ERROR driver or persistence failures. Log startup/version, initialization summary, provisioning lifecycle, Wi-Fi association/disconnection reason, IP acquired/lost, MQTT connection/subscription/reconnection, flush summary, configuration receipt/normalization/validation/save, command name and result, reboot and hardware failures. Never log passwords, tokens, credential-bearing URIs, full sensitive arguments or full JSON at INFO. Do not log routine ADC samples/filter values, digital changes, output updates, scans, MQTT packets or acknowledgements. Rate-limit repeated errors; avoid logging from time-sensitive loops. Suggested tags APP, BOARD, WIFI, NET, MQTT, CFG, CMD, IO, ADC, GPIO, PWM. No remote logging in v1. Verify UART console usability with asynchronous log messages; avoid credential echo where possible.

## 8. Architecture and concurrency

Keep components small and native; component boundaries do not imply separate tasks.

| Component | Responsibility |
|---|---|
| Board definition | Resolve printed pin labels; capabilities and reservations |
| Configuration | JSON validation/normalization, NVS, active/stored snapshots |
| I/O manager | Initialize GPIO/ADC/LEDC; own acquisition/filter/debounce state and output application |
| Network coordinator | Provisioning, Wi-Fi/IP events and retry policy |
| MQTT transport | Connection, subscriptions, bounded publication and dispatch |
| Command processor | Shared command handlers and transport-specific response routing |
| Application bootstrap | Initialization ordering and lifecycle |

Suggested execution model: one periodic FreeRTOS acquisition task using absolute-period scheduling (xTaskDelayUntil where tick resolution permits); management worker for JSON/NVS and commands; native Wi-Fi/MQTT tasks and event loop. MQTT callbacks copy/dispatch bounded messages, never block on flash or acquisition. Serialize output writes and shared state access using queues or short locks; no network or flash operations while holding I/O locks. Use latest-state snapshots/coalescing for input publication; avoid unbounded queues. Define ownership and synchronization explicitly. Allocate filter buffers during initialization. No hard real-time claim; measure jitter and resource usage. Do not pin tasks to cores without evidence. Use RAII where appropriate for C++ resources and check all SDK return values.

## 9. Development milestones and acceptance gates

### M0 — Toolchain and board bring-up
- Pin SDK/toolchain, create native C++ project, build/flash/monitor instructions and board definition. Verify chip/flash, UART bridge and physical labels on actual hardware.
- Gate: reproducible build and flash, boot log, native console responds; board mapping tests pass.

### M1 — Configuration and pure logic
- Implement schema validation, normalization, median/average/debounce/threshold logic, NVS configuration and safe empty default. Host-test pure logic without hardware dependencies.
- Gate: even N normalized (254→255), 256/0/negative rejected; M=65535 works without overflow, M=0/65536 rejected; N=M=1 works; independent channels and exact block boundaries; strict threshold equality does not publish; debounce rejects unstable sequences; invalid config leaves prior stored config intact.

### M2 — Hardware I/O
- Implement board resolver, native GPIO, ADC1 oneshot, LEDC, common scan and initial outputs. Measure timing and memory.
- Gate: three or more configured ADC channels operate independently; digital debounce follows scan count; PWM and digital outputs match commands and initial settings; unsupported pins/timer conflicts rejected; flush does not disturb filters; no unbounded allocation in scan loop.

### M3 — Commissioning and networking
- Integrate native provisioning, persistent Wi-Fi settings, DHCP, console MQTT settings, reconnect policy and event logs.
- Gate: erased device can be commissioned using documented existing client plus console; credentials survive reboot; AP loss/recovery does not stop local I/O; console works offline; no secrets in logs.

### M4 — MQTT I/O
- Implement retained input values, strict threshold, output subscriptions, availability/LWT, automatic flush and bounded reconnect handling.
- Gate: broker confirms QoS/retain; no output state topics; duplicate output updates harmless; reconnect flush sends latest inputs only; no stale retained cleanup; network outage preserves outputs and sampling; queue memory remains bounded.

### M5 — Remote management
- Implement JSON get/set and common request/response commands, QoS 2, validation and reboot lifecycle.
- Gate: empty device remotely configurable; invalid JSON rejected without overwrite; valid JSON persists but does not activate before reboot; get returns stored config; reboot activates; fragmented/oversize payloads handled; no dedicated flush_all topic; command responses use correct transport; no retained management messages.

### M6 — Integration and release
- Test power cycles, interrupted writes, broker/AP outages, repeated reconnects, maximum filter sizes, malformed messages, scan overruns, and sustained operation. Verify log volume and absence of secrets. Document commissioning, schema, topic contract, command syntax, electrical limits and recovery.
- Gate: all previous gates pass on real target; record measured scan timing, heap/stack usage, firmware size, known limitations and reproducible test steps. Do not claim hardware validation from host tests alone.

## 10. Agent working rules

1. Implement milestones in order, keeping builds and tests runnable. Prefer small reviewable changes.
2. Treat required behavior as authoritative. Record any deviation or new decision in a decision log; do not silently add requirements.
3. Confirm pinned SDK APIs against official documentation and installed headers; use native examples where helpful.
4. Test pure logic on host and hardware behavior on target. Mock only at clear boundaries; no unnecessary HAL.
5. Validate external input before narrowing or allocating. Reject unsafe configurations, not merely impractical valid ones.
6. Keep networking, flash writes and verbose logs outside acquisition critical path. Bound memory and queues.
7. Do not expose secrets, invent successful tests or claim measurements not performed.
8. Maintain README, schema/protocol examples, test instructions and decision log as implementation evolves.

## 11. Decision register and provisional defaults

Confirmed: block median then block average; N max 255 and even normalization; M max unsigned 16-bit; integer raw values and strict threshold; common scan; digital debounce in scans; per-output initial value default 0; board labels resolved to native identifiers; reboot-only configuration activation; retained input values; master owns stale retained cleanup; MQTT QoS 1 input/availability, reconnect/flush/LWT policy; one-way outputs without state; unified text command topics; native-first commissioning; separate JSON configuration topics; QoS 2 management; event-oriented console logging.

The following were not individually confirmed before planning ended. Adopt as provisional v1 defaults, not user-approved protocol guarantees. Review at M0/M1 or before the relevant interface is frozen:

| Item | Provisional choice |
|---|---|
| SDK/version and actual board | Supported pinned ESP-IDF; verify ESP32-WROOM-32 board |
| ADC rounding/attenuation | Integer truncation; documented fixed attenuation, 12-bit raw |
| Digital startup/pulls | Initial 0; configurable pull, default none |
| PWM defaults | 1 kHz, 10 bits |
| Output QoS/retained commands | QoS 1; accept retained commands, master decides |
| Q-013 provisioning | Native SoftAP, secure provisioning |
| Q-014 IP | DHCP only, reservations for fixed addresses |
| Q-015 credentials | SDK-managed Wi-Fi NVS |
| Q-016 JSON updates | Complete replacement |
| Q-017 activation | Explicit reboot |
| Q-018 get | Stored configuration |
| Q-019 persistence | One normalized JSON NVS value |
| Q-020 management retain | No retain |
| Q-021 initial I/O | Empty pin map |
| Topic names and command grammar | As proposed in sections 3, 5, 6 |
| Management correlation | One outstanding request per station |
| Limits and retry timing | Choose based on SDK constraints and measured resources; document |

Out of scope for v1: Arduino, custom provisioning protocol/app, web portal, REST, Bluetooth application interface, static IP configuration, multiple Wi-Fi profiles, remote network credential changes, runtime pin reconfiguration, JSON patches, individual I/O configuration commands, output feedback, remote logging, offline event history and hard real-time guarantees. Native provisioning may temporarily use SoftAP; no general AP service is required.
