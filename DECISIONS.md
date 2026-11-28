# DECISIONS.md — decision log

Companion to `PLAN.md` (authoritative). This file records decisions, their status, verified SDK facts, and open questions. It never overrides a **Required** item in `PLAN.md`.

Status legend:

- **Confirmed** — confirmed by the user / marked confirmed in `PLAN.md` §11, or **Required** in `PLAN.md`.
- **Baseline** — directed by the user in session, outside `PLAN.md`.
- **Provisional** — a default adopted to unblock development (`PLAN.md` §11 table). Not a user-approved guarantee. Review before the relevant interface is frozen.
- **Open** — gap, ambiguity or contradiction found while reading the plan or SDK. Needs an answer before the task named in "Needed before".
- **Verified fact** — observed in the installed SDK / registry; evidence recorded.

Date format: YYYY-MM-DD. Add new entries at the end of their section; do not renumber.

---

## 1. Baseline (user-directed)

| ID | Decision | Status | Notes |
|---|---|---|---|
| D-001 | **ESP-IDF v6.1.1 is the project baseline.** No other ESP-IDF version may be installed or switched to without explicit user approval. | Baseline (2026-11-28) | Host Linux, Git 2.43.0 (as reported by the user). Evidence observed by the agent: `git describe --tags` in the SDK checkout → `v6.1.1`; SDK installed via EIM; toolchain directory `xtensa-esp-elf/esp-15.2.0_20251204`; Python 3.12.3 venv. Local SDK path is machine-specific and deliberately not recorded in README. `idf.py --version` has **not** yet been run by the agent (task M0.1). |
| D-002 | **Managed components are required**, because v6.x removed them from the SDK: `espressif/mqtt` (ESP-MQTT), `espressif/cjson` (cJSON), `espressif/network_provisioning` (renamed from `wifi_provisioning`; APIs renamed `wifi_prov_*` → `network_prov_*`). | Baseline (2026-11-28), consequence of D-001 | See V-001..V-003. Satisfies "native ESP-MQTT" and "Espressif-supported cJSON" in the plan, but these are no longer part of the SDK tree. Exact versions to be pinned (and `dependencies.lock` committed) in M0.3. |
| D-003 | Target chip: `esp32` (classic ESP32-WROOM-32, 30-pin board). | Baseline, **pending physical verification** (M0.6) | Chip revision, flash size and USB-UART bridge unknown until hardware is inspected. |

## 2. Confirmed decisions (from `PLAN.md` §11 and **Required** items)

| ID | Decision | Source |
|---|---|---|
| C-001 | Signal chain: non-overlapping median blocks, then non-overlapping average blocks of medians. No sliding windows. | §2.2, §11 |
| C-002 | Median length N: 1–255; even values in range are increased by one (254→255); zero, negative and out-of-range rejected before narrowing. | §2.2, §11 |
| C-003 | Average length M: 1–65535 (unsigned 16-bit); 0 and out-of-range rejected. | §2.2, §11 |
| C-004 | Integer raw values; publish only when `abs(new − last_published) > H` (strict); H nonnegative integer, default 0. | §2.2, §11 |
| C-005 | One common positive scan interval T for all enabled ADC and digital inputs. | §2.2, §11 |
| C-006 | ADC result initialized to 0; flush publishes latest completed result (0 if none), never partial, never resets filters. | §2.2 |
| C-007 | Digital input debounce = positive integer number of consecutive scans; 1 = immediate; publish on debounced change and flush. | §2.3, §11 |
| C-008 | Each output has a configurable initial value, default 0; outputs strictly one-way (no state topic, no ack, not in flush); outputs preserved during network loss. | §2.4, §3, §11 |
| C-009 | Board printed labels are used in configuration and resolved at the config boundary to native ESP-IDF GPIO identifiers; board mapping separate from core. | §1, §2.1, §11 |
| C-010 | Configuration changes activate only after reboot (explicit). | §2.4, §5, §11 |
| C-011 | Input and availability topics are retained, QoS 1; payloads are plain decimal integer strings (not JSON). Master owns cleanup of stale retained topics; device never clears them. | §3, §11 |
| C-012 | Station prefix `P = <base_mqtt_path>/iodev/<station_name>/`. | §3 |
| C-013 | MQTT: native ESP-MQTT, automatic reconnect, keepalive 30 s, retained availability `1`/`0`, retained QoS 1 last will `0`, publish `0` on graceful shutdown when possible, automatic flush after (re)connect, no offline history, I/O independent of MQTT. | §3, §11 |
| C-014 | Management/configuration messages use QoS 2 on both publisher and subscriber side. | §3, §11 |
| C-015 | No dedicated `flush_all` topic; one MQTT request topic and one response topic for text commands; flush excludes outputs and never restarts acquisition. | §3, §6, §11 |
| C-016 | Commissioning is native-first: reuse Espressif Wi-Fi/network setup; MQTT settings via a minimal local console; remote application configuration as JSON on dedicated topics. No custom provisioning protocol or complex CLI. | §4, §11 |
| C-017 | Wi-Fi credentials are SDK-managed and separate from MQTT and I/O configuration; never exposed in logs or ordinary config retrieval; Wi-Fi reset via local console. | §4 |
| C-018 | Logging is event-oriented via the standard ESP-IDF logger; no secrets; no routine sample/packet logging. | §7, §11 |
| C-019 | Out of scope for v1 (binding): Arduino, custom provisioning protocol/app, web portal, REST, Bluetooth application interface, static IP, multiple Wi-Fi profiles, remote network credential changes, runtime pin reconfiguration, JSON patches, individual I/O config commands, output feedback, remote logging, offline event history, hard real-time guarantees. | §11 |
| C-020 | Reserve UART0 (GPIO1/3) for console; ADC1 only (ADC2 rejected in v1); input-only GPIO34/35/36/39 lack internal pulls; reject invalid configuration as a whole. | §2.1 (Default text, stated as firm behavior) |

## 3. Provisional defaults (adopted, not frozen)

"Needed before" = the task at which the user should confirm, or the default is recorded as accepted by silence only if the user says so.

| ID | Provisional choice | Needed before | Notes |
|---|---|---|---|
| P-001 | SDK/board: pinned ESP-IDF, verify ESP32-WROOM-32 board | M0.6 | SDK part resolved by D-001; board part pending hardware. |
| P-002 | ADC: oneshot, raw 12-bit, integer truncation toward zero, one fixed documented attenuation | M2.4 | Attenuation value not chosen yet. Do not assume full 3.3 V range. |
| P-003 | Digital inputs: initial reported state 0; pull none/up/down, default none | M1.4 | |
| P-004 | PWM defaults 1000 Hz, 10 bits; duty 0…(2^bits−1); digital outputs 0/1 only | M1.4 | LEDC resource limits to be verified in M2.1. |
| P-005 | Outputs: QoS 1; accept retained commands (master decides); may override initial values on subscription; document it | M4.3 | |
| P-006 | Q-013 provisioning: native SoftAP, secure provisioning with per-device proof of possession | M3.2 | **See OQ-002** — "proof of possession" maps to a protocomm security scheme that is disabled by default in v6.x. |
| P-007 | Q-014 IP: DHCP only | M3.1 | |
| P-008 | Q-015 Wi-Fi credentials in SDK-managed Wi-Fi NVS | M3.1 | |
| P-009 | Q-016 config updates: complete replacement | M1.4 | |
| P-010 | Q-017 activation: explicit reboot | M5.5 | Also listed under C-010. |
| P-011 | Q-018 `config/get` returns stored (not active) configuration | M5.4 | |
| P-012 | Q-019 persistence: one normalized JSON value in NVS; skip identical writes; commit before reporting success | M1.6 | NVS blob limits to be checked (V-005). |
| P-013 | Q-020 management messages not retained | M5.4 | |
| P-014 | Q-021 initial I/O configuration: empty pin map; scan interval 10 ms when empty | M1.6 | |
| P-015 | Topic names `availability`, `config/get`, `config/set`, `config`, `config/result`, `request`, `response`; command set and grammar as in §6 | M4.1 (I/O topics), M5.3 (management) | |
| P-016 | One outstanding management operation per station; no correlation IDs | M5.2 | |
| P-017 | Limits and retry timing chosen from SDK constraints and measurements; documented | per task | |
| P-018 | MQTT clean session, bounded outgoing queues/outbox, explicit subscriptions | M4.1 | ESP-MQTT outbox behavior must be verified experimentally (M4.5). |
| P-019 | JSON schema as in §5 (`version: 1`, `scan_interval_ms`, `pins{}`), required vs defaulted fields as in §5 | M1.4 | |
| P-020 | Console commands `help, mqtt_get, mqtt_set, wifi_reset, status, reboot, flush_all`; responses `OK` / `ERROR <reason>`; credential arguments and limits to be finalized | M3.3, M5.3 | |

## 4. Verified SDK / registry facts

Evidence level for all entries below: **reviewed** (files inspected / registry queried on 2026-11-28); nothing built or executed yet.

| ID | Fact | Evidence |
|---|---|---|
| V-001 | ESP-MQTT is **not** in the v6.1.1 SDK `components/` tree. Header name is unchanged (`mqtt_client.h`) per the SDK migration guide; added via `idf.py add-dependency espressif/mqtt`. Registry listing showed latest `1.1.0`, requires ESP-IDF ≥ 5.3, supports MQTT 3.1.1 and 5.0. | SDK `docs/en/migration-guides/release-6.x/6.0/protocols.rst`, `docs/en/api-reference/protocols/mqtt.rst`, `examples/protocols/mqtt/main/idf_component.yml`; ESP Component Registry query. Header content **not yet inspected** (not fetched). |
| V-002 | The built-in `json` component was removed; use `espressif/cjson` (SDK guide shows `"^1.7.19"`; registry listing showed `1.7.19~2`). cJSON stores numbers as `double`; it **accepts duplicate object keys** (lookup returns the first). Both matter for exact-integer and duplicate-key validation (OQ-006). | SDK migration guide; registry README for cjson. |
| V-003 | `wifi_provisioning` was removed from the SDK; replacement is `espressif/network_provisioning` (registry latest `1.4.0`; depends on `espressif/json_generator ^2.0.0`; supports SoftAP and BLE transports on ESP32; client tool `esp_prov` ships in that component's repo). `protocomm` remains in the SDK (`components/protocomm`). Renamed APIs include `network_prov_mgr_is_wifi_provisioned`, `network_prov_mgr_configure_wifi_sta`, `network_prov_mgr_reset_wifi_provisioning`. | SDK `docs/en/migration-guides/release-6.x/6.0/provisioning.rst`; registry; `components/protocomm` present. Component headers **not yet inspected**. |
| V-004 | In v6.x protocomm security versions 0 and 1 default to **disabled** (`CONFIG_ESP_PROTOCOMM_SUPPORT_SECURITY_VERSION_0/1 = n`); security 2 (SRP6a username/password) is the default-capable scheme. Proof-of-possession is the security 1 mechanism. | SDK `provisioning.rst` migration guide. |
| V-005 | NVS blob values: documented limit up to 508000 bytes or 97.6 % of partition size − 4000 bytes; strings limited to 4000 bytes; large blobs can fail from page fragmentation. Power-loss behavior still to be verified. | `components/nvs_flash/include/nvs.h`. |
| V-006 | Default `CONFIG_FREERTOS_HZ` is 100 (10 ms tick); allowed range 1–1000. | `components/freertos/Kconfig`. Relevant to OQ-004. |
| V-007 | Present in the SDK: `esp_adc` (`esp_adc/adc_oneshot.h`: `adc_oneshot_new_unit`, `adc_oneshot_config_channel`, `adc_oneshot_read`, `adc_oneshot_io_to_channel`), `esp_driver_gpio` (`driver/gpio.h`), `esp_driver_ledc` (`driver/ledc.h`: `ledc_timer_config`, `ledc_set_duty`, `ledc_find_suitable_duty_resolution`; duty setters documented as not thread-safe), `console` (`esp_console.h`: `esp_console_new_repl_uart`, `esp_console_cmd_register`, `esp_console_run`, `esp_console_split_argv`; argtable3 bundled), `nvs_flash`, `esp_wifi`, `esp_netif`, `esp_event`, `protocomm`, `unity`/`cmock`. `ADC_ATTEN_DB_12` is defined in `esp_hal_ana_conv/include/hal/adc_types.h`. Signatures taken from headers only for the symbols named here. | Header/file inspection. |
| V-008 | The activation script sets `IDF_COMPONENT_LOCAL_STORAGE_URL=file:///<IDF tools path>`, but that directory contained no registry data (`api/`, `components/`) when inspected. Component downloads may therefore fail in an activated shell until resolved. **Not yet tested.** | `activate_idf_v6.1.1.sh`; directory listing. See OQ-001. |

## 5. Open questions and spec issues (found 2026-11-28)

Each needs a user answer, or an explicit instruction to adopt the proposed resolution, before the "Needed before" task.

| ID | Issue | Proposed resolution | Needed before |
|---|---|---|---|
| OQ-001 | **Managed components acquisition.** mqtt/cjson/network_provisioning must come from the component registry (V-008 suggests an offline-registry env var that appears empty). Is network access to the registry allowed, or is an offline mirror intended? | Test in M0.3 with the project; if it fails, ask the user whether to unset/replace `IDF_COMPONENT_LOCAL_STORAGE_URL` or vendor components. Do not change the user's environment without approval. | M0.3 |
| OQ-002 | **Provisioning security.** PLAN §4 requires "supported security and per-device proof of possession". PoP = protocomm security 1, off by default in v6.x; security 2 (SRP6a username + password, salt/verifier) is the current default scheme. Which scheme, and how is the per-device secret generated/stored/shown (console print? label?) without logging secrets? | Prefer security 2 if the Espressif client supports it; decide secret handling with the user. | M3.2 |
| OQ-003 | **Provisioning transport and client.** PLAN says SoftAP; the component also supports BLE, but "Bluetooth application interface" is out of scope. "Existing client" = `esp_prov` CLI and/or Espressif phone apps — which one is the documented client? | SoftAP only; document `esp_prov` as the primary client (it is Linux-friendly). Confirm. | M3.2 |
| OQ-004 | **Scan interval vs. FreeRTOS tick.** Plan default T = 10 ms, requires `xTaskDelayUntil "where tick resolution permits"`, yet allows any positive T. With default `FREERTOS_HZ=100` (V-006), T < 10 ms or non-multiples of 10 ms cannot be honored by tick delay. Options: raise `CONFIG_FREERTOS_HZ` to 1000 (1 ms granularity), reject T not multiple of tick, or drive scans with `esp_timer`/gptimer. Also needs a maximum T (overflow in `N×M×T` arithmetic) or 64-bit math. | Set tick to 1000 Hz and validate T ≥ 1 ms integer; measure jitter. Needs confirmation because it affects the config schema range. | M1.4, M2.5 |
| OQ-005 | **Name syntax.** Logical names, station name and base MQTT path: allowed charset, max length, case sensitivity, and the reserved-name list (at least `availability`, `config`, `request`, `response`; names containing `/`, `+`, `#` already excluded). Output name collisions with input names. | Propose `[A-Za-z0-9_-]{1,32}`; base path may contain `/`-separated segments of the same charset. Confirm. | M1.4 |
| OQ-006 | **JSON strictness vs. cJSON.** Requirements: reject duplicate keys, unknown fields, non-integer numbers ("exact integer types/ranges"). cJSON parses numbers as double and tolerates duplicates (V-002). How are `1.0`, `1e1`, `-0`, and values above 2^53 treated? | Reject anything that is not a plain integer literal; implement duplicate-key detection in our own pass over the parsed tree (or a pre-scan). Confirm. | M1.4 |
| OQ-007 | **Size limits.** Max JSON payload, max pins, max name length, max command length, NVS partition size. NVS blob limit is partition-dependent (V-005). | Derive from the partition table and measurement; record in README. | M1.6, M5.1 |
| OQ-008 | **Warnings in `config/result`.** Plan says warn about boot-strapping pins but the result format has only `success`/`error`. Where do warnings go (log only, or an extra `warnings` field)? | Log only in v1 (no schema addition). Confirm. | M1.4 |
| OQ-009 | **Host-test framework.** Plan requires host tests for pure logic; no framework specified and no software may be installed without approval. Candidates: plain CMake + Unity (Unity ships in the SDK), or ESP-IDF's `linux` target (`components/linux` present; suitability not yet verified). | Evaluate both in M0.4 using only what is already installed; ask before installing anything. | M0.4 |
| OQ-010 | **C++ settings.** C++ standard, exceptions and RTTI (ESP-IDF default exceptions off) are unspecified; "RAII where appropriate" works without exceptions. | Exceptions and RTTI off; use the SDK default language standard (to be read from the v6.1.1 build system in M0.2). Confirm. | M0.2 |
| OQ-011 | **Partition table / flash size.** Not specified. Default single-app layout may be tight with Wi-Fi + provisioning + MQTT + cJSON, and OTA is not mentioned in or out of scope. Flash size is unknown until hardware is read. | Choose in M0.2/M0.6 from measured size; treat OTA as out of scope (reflash via USB). Confirm. | M0.2 |
| OQ-012 | **M0 vs. M2 board resolver overlap.** M0 says "board definition", M2 says "board resolver". | M0.5 = static board data + label lookup + capability/reservation queries (host-tested); M2 wires the result to drivers and resource conflict checks. | M0.5 |
| OQ-013 | **Table notation.** In the topic table QoS 2 rows carry an asterisk (provisional) while the footnote says QoS 2 for management is *required*. | Read as: QoS 2 required; topic names and retain policy provisional. Recorded as C-014/P-015/P-013. | — |
| OQ-014 | **Retained output + clean session.** Retained output commands delivered at subscription may override the initial value shortly after boot (documented by plan) and ESP-MQTT retained-flag availability in events must be checked for rejecting retained management requests ("where detectable"). | Verify the event structure in M4.3/M5.6 once `espressif/mqtt` is fetched. | M4.3 |
| OQ-015 | **Attenuation and ADC range.** Plan forbids assuming full 3.3 V range; attenuation not chosen. | Choose and document at M2.4 using SDK documentation for the ESP32; ask the user for the intended input voltage range. | M2.4 |

## 6. Deviations from `PLAN.md`

None.
