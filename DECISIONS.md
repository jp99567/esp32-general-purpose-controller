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
| D-001 | **ESP-IDF v6.1.1 is the project baseline.** No other ESP-IDF version may be installed or switched to without explicit user approval. | Baseline (2026-11-28); **verified by M0.1 on 2026-11-28** | Activated environment reports `ESP-IDF v6.1.1` (`idf.py --version`); SDK checkout `git describe --tags` → `v6.1.1`; actual tool versions in V-009. Host Linux. The local SDK path is machine-specific and deliberately not recorded in README. |
| D-002 | **Managed components are required**, because v6.x removed them from the SDK: `espressif/mqtt` (ESP-MQTT), `espressif/cjson` (cJSON), `espressif/network_provisioning` (renamed from `wifi_provisioning`; APIs renamed `wifi_prov_*` → `network_prov_*`). | Baseline (2026-11-28), consequence of D-001 | See V-001..V-003. Satisfies "native ESP-MQTT" and "Espressif-supported cJSON" in the plan, but these are no longer part of the SDK tree. Exact versions to be pinned (with `dependencies.lock` kept un-ignored for the user to commit) in M0.3. |
| D-003 | Target chip: `esp32` (classic ESP32-WROOM-32, 30-pin board). | Baseline; **chip confirmed by M0.6 on 2026-11-28 (hardware)**; module/board identity pending M0.8 | Observed: **ESP32-D0WDQ6, revision v1.0 (ECO1), dual core, 240 MHz, 40 MHz crystal, 4 MB flash** (manufacturer ID `5e`, device `4016`, 3.3 V flash), **CP2102 USB-UART bridge** (USB ID `10c4:ea60`, `cp210x` driver; appears as a `/dev/ttyUSB*` device on Linux). Consistent with a WROOM-32 module, but esptool identifies the chip, not the module or the pin layout; those remain for M0.8. |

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
| C-010 | Configuration changes activate only after reboot (explicit; Q-017). | §2.4, §5, §11; Q-017 confirmed by user 2026-11-28 |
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
| C-021 | Q-013 provisioning: native Espressif SoftAP provisioning, secure (security scheme and per-device secret handling still open: OQ-002, OQ-003). | User, 2026-11-28 (listed as provisional in PLAN.md as stored in the repository; see §6) |
| C-022 | Q-014 IP: DHCP only; DHCP reservations for fixed addresses; no static IP. | User, 2026-11-28 |
| C-023 | Q-015 Wi-Fi credentials: SDK-managed Wi-Fi NVS storage. | User, 2026-11-28 |
| C-024 | Q-016 JSON configuration updates: complete replacement (no patches). | User, 2026-11-28 |
| C-025 | Q-018 `config/get` returns the stored (normalized) configuration. | User, 2026-11-28 |
| C-026 | Q-019 persistence: one normalized JSON value in NVS (size limit and power-loss behavior still to be verified: OQ-016). | User, 2026-11-28 |
| C-027 | Q-020 management messages are not retained. | User, 2026-11-28 |
| C-028 | Q-021 initial I/O configuration: empty pin map (safe empty configuration). | User, 2026-11-28 |
| C-029 | C++ exceptions **off** and RTTI **off**, i.e. the ESP-IDF v6.1.1 defaults (`CONFIG_COMPILER_CXX_EXCEPTIONS=n`, `CONFIG_COMPILER_CXX_RTTI=n`). Errors are reported via return values / `esp_err_t`; no `throw`, `dynamic_cast` or `typeid`. Language standard stays the SDK default, which M0.2 confirmed is `-std=gnu++26` for chip targets (V-011). | User, 2026-11-28 (resolves OQ-010) |
| C-030 | OTA / firmware update over the network is **out of scope** for v1 (the plan neither included nor excluded it); firmware is updated by USB reflash. The partition table therefore has no OTA slots or `otadata`; it is a single-application layout (factory app, NVS, PHY init data) whose sizes are chosen in M0.2 **after** the flash size has been read from the board in M0.6. The agent does not choose a layout or flash size before M0.6. | User, 2026-11-28 (resolves OQ-011) |
| C-031 | ESP32 minimum chip revision stays the SDK default (`CONFIG_ESP32_REV_MIN_0`, v0.0); not raised to v1.0. | User, 2026-11-28 (resolves OQ-017, minimum-revision part) |

Q-017 (explicit reboot activation) is recorded as C-010. IDs P-006…P-013 were retired when their content moved here.

## 3. Provisional defaults (adopted, not frozen)

Items Q-013…Q-021 were moved to §2 on 2026-11-28 after the user confirmed them; only genuinely unresolved details remain here or in §5.

"Needed before" = the task at which the user should confirm, or the default is recorded as accepted by silence only if the user says so.

| ID | Provisional choice | Needed before | Notes |
|---|---|---|---|
| P-001 | SDK/board: pinned ESP-IDF, verify ESP32-WROOM-32 board | M0.8 | SDK part resolved by D-001; chip/flash confirmed by M0.6 (D-003); module marking and pin labels pending M0.8. |
| P-002 | ADC: oneshot, raw 12-bit, integer truncation toward zero, one fixed documented attenuation | M2.4 | Attenuation value not chosen yet. Do not assume full 3.3 V range. |
| P-003 | Digital inputs: initial reported state 0; pull none/up/down, default none | M1.4 (initial state), M1.5 (pull in schema) | |
| P-004 | PWM defaults 1000 Hz, 10 bits; duty 0…(2^bits−1); digital outputs 0/1 only | M1.5 | LEDC resource limits to be verified in M2.1. |
| P-005 | Outputs: QoS 1; accept retained commands (master decides); may override initial values on subscription; document it | M4.3 | |
| P-014 | Scan interval 10 ms for the empty configuration and the schema example (detail of C-028) | M1.5 | Interacts with OQ-004. |
| P-015 | Topic names `availability`, `config/get`, `config/set`, `config`, `config/result`, `request`, `response`; command set and grammar as in §6 | M4.1 (I/O topics), M5.3 (management) | |
| P-016 | One outstanding management operation per station; no correlation IDs | M5.2 | |
| P-017 | Limits and retry timing chosen from SDK constraints and measurements; documented | per task | |
| P-018 | MQTT clean session, bounded outgoing queues/outbox, explicit subscriptions | M4.1 | ESP-MQTT outbox behavior must be verified experimentally (M4.5). |
| P-019 | JSON schema as in §5 (`version: 1`, `scan_interval_ms`, `pins{}`), required vs defaulted fields as in §5 | M1.5 | |
| P-020 | Console commands `help, mqtt_get, mqtt_set, wifi_reset, status, reboot, flush_all`; responses `OK` / `ERROR <reason>`; credential arguments and limits to be finalized | M3.3, M5.3 | |
| P-021 | Concrete 4 MB flash layout (`partitions.csv`, M0.2): `nvs` 64 KB at 0x9000, `phy_init` 4 KB, `factory` app 2 MB at 0x20000; no OTA slots (C-030); about 1.9 MB of flash left unallocated. The user agreed to the principle (single app, larger NVS, no OTA) but had not seen these exact sizes. Sizes are placeholders to be revisited with measured firmware size (M3/M6) and the config size limit (OQ-007, OQ-016). | M3.2 (first large app) and M1.6 (NVS size) | Flash for a core dump or a larger app can be added without any OTA structure. |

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
| V-008 | The activation script sets `IDF_COMPONENT_LOCAL_STORAGE_URL=file:///<IDF tools path>` (confirmed set in an activated shell by M0.1), but that directory contained no registry data (`api/`, `components/`) when inspected. Component downloads may therefore fail in an activated shell until resolved. **Fetching was not attempted** (M0.1 forbids it); to be tested in M0.3. | `activate_idf_v6.1.1.sh`; activation output; directory listing. See OQ-001. |
| V-009 | **Activated toolchain (M0.1, 2026-11-28, evidence level H: commands executed):** ESP-IDF v6.1.1 (`IDF_VERSION=6.1.1`); `xtensa-esp32-elf-g++` = `xtensa-esp-elf-g++ (crosstool-NG esp-15.2.0_20251204) 15.2.0` (GCC 15, target triple `xtensa-esp-elf`; default `__cplusplus` = 201703L when invoked bare — the language standard used by the IDF build is not yet determined, see OQ-010); CMake 3.30.5 (system `/usr/bin/cmake`, not from the IDF tools directory); Ninja 1.12.1 (IDF tools); Python 3.12.3 (IDF venv); Git 2.43.0 (system); esptool v5.7.0 (the `esptool.py` wrapper prints a deprecation warning; use `esptool`); `idf_tools.py check-python-dependencies` → "Python requirements are satisfied". Without activation `IDF_PATH` is unset. | Commands recorded in TASKS.md M0.1 evidence. |
| V-010 | **Board hardware (M0.6, 2026-11-28, evidence level T):** ESP32-D0WDQ6 rev v1.0, 4 MB flash, CP2102 bridge — see D-003. ESP-IDF v6.1.1 offers `ESP32_REV_MIN_*` choices (default `ESP32_REV_MIN_0`, i.e. v0.0, which forces brownout detection via interrupt) and lists v1.0 as supported. Whether to raise the minimum revision to v1.0 is an M0.2 build-setting choice (see OQ-017). The `esptool` command from the activation script still prints the "esptool.py wrapper is deprecated" warning; harmless. | M0.6 evidence in TASKS.md; `Kconfig.hw_support`; `COMPATIBILITY.md`. |
| V-011 | **Skeleton build facts (M0.2, 2026-11-28, evidence level H):** for chip targets ESP-IDF v6.1.1 hard-codes `-std=gnu23` (C) and `-std=gnu++26` (C++) in `tools/cmake/build.cmake`; actual flags for `main.cpp` are `-std=gnu++26 -fno-exceptions -fno-rtti -Wall -Werror -Og`. `-fno-rtti` is delivered through the toolchain flag files (`build/toolchain/cxxflags`, `ldflags`), not through the per-file compile command. Default `CONFIG_FREERTOS_HZ=100` (OQ-004). A trivial app builds to 0x22ba0 bytes. A build with no managed dependencies needs no network access and produced no `dependencies.lock`. Host-test code (M0.4) must stay valid for the host compiler as well as `gnu++26`. | TASKS.md M0.2 evidence. |

## 5. Open questions and spec issues (found 2026-11-28)

Each needs a user answer, or an explicit instruction to adopt the proposed resolution, before the "Needed before" task.

| ID | Issue | Proposed resolution | Needed before |
|---|---|---|---|
| OQ-001 | **Managed components acquisition.** mqtt/cjson/network_provisioning must come from the component registry (V-008 suggests an offline-registry env var that appears empty). Is network access to the registry allowed, or is an offline mirror intended? | Test in M0.3 with the project; if it fails, ask the user whether to unset/replace `IDF_COMPONENT_LOCAL_STORAGE_URL` or vendor components. Do not change the user's environment without approval. | M0.3 |
| OQ-002 | **Provisioning security.** PLAN §4 requires "supported security and per-device proof of possession". PoP = protocomm security 1, off by default in v6.x; security 2 (SRP6a username + password, salt/verifier) is the current default scheme. Which scheme, and how is the per-device secret generated/stored/shown (console print? label?) without logging secrets? | Prefer security 2 if the Espressif client supports it; decide secret handling with the user. | M3.2 |
| OQ-003 | **Provisioning transport and client.** PLAN says SoftAP; the component also supports BLE, but "Bluetooth application interface" is out of scope. "Existing client" = `esp_prov` CLI and/or Espressif phone apps — which one is the documented client? | SoftAP only; document `esp_prov` as the primary client (it is Linux-friendly). Confirm. | M3.2 |
| OQ-004 | **Scan interval vs. FreeRTOS tick.** Plan default T = 10 ms, requires `xTaskDelayUntil "where tick resolution permits"`, yet allows any positive T. With default `FREERTOS_HZ=100` (V-006), T < 10 ms or non-multiples of 10 ms cannot be honored by tick delay. Options: raise `CONFIG_FREERTOS_HZ` to 1000 (1 ms granularity), reject T not multiple of tick, or drive scans with `esp_timer`/gptimer. Also needs a maximum T (overflow in `N×M×T` arithmetic) or 64-bit math. | Set tick to 1000 Hz and validate T ≥ 1 ms integer; measure jitter. Needs confirmation because it affects the config schema range. | M1.5, M2.5 |
| OQ-005 | **Name syntax.** Logical names, station name and base MQTT path: allowed charset, max length, case sensitivity, and the reserved-name list (at least `availability`, `config`, `request`, `response`; names containing `/`, `+`, `#` already excluded). Output name collisions with input names. | Propose `[A-Za-z0-9_-]{1,32}`; base path may contain `/`-separated segments of the same charset. Confirm. | M1.5 |
| OQ-006 | **JSON strictness vs. cJSON.** Requirements: reject duplicate keys, unknown fields, non-integer numbers ("exact integer types/ranges"). cJSON parses numbers as double and tolerates duplicates (V-002). How are `1.0`, `1e1`, `-0`, and values above 2^53 treated? | Reject anything that is not a plain integer literal; implement duplicate-key detection in our own pass over the parsed tree (or a pre-scan). Confirm. | M1.5 |
| OQ-007 | **Size limits.** Max JSON payload, max pins, max name length, max command length, NVS partition size. NVS blob limit is partition-dependent (V-005). | Derive from the partition table and measurement; record in README. | M1.6, M5.1 |
| OQ-008 | **Warnings in `config/result`.** Plan says warn about boot-strapping pins but the result format has only `success`/`error`. Where do warnings go (log only, or an extra `warnings` field)? | Log only in v1 (no schema addition). Confirm. | M1.5 |
| OQ-009 | **Host-test framework.** Plan requires host tests for pure logic; no framework specified and no software may be installed without approval. Candidates: plain CMake + Unity (Unity ships in the SDK), or ESP-IDF's `linux` target (`components/linux` present; suitability not yet verified). | Evaluate both in M0.4 using only what is already installed; ask before installing anything. | M0.4 |
| OQ-010 | **C++ settings.** *Resolved 2026-11-28 by the user: exceptions and RTTI both off (SDK defaults), see C-029.* The C++ standard was read from the v6.1.1 build in M0.2: `-std=gnu++26` (SDK default, no override), see V-011. | — | — |
| OQ-011 | **Partition table / flash size.** *Resolved 2026-11-28 by the user, see C-030:* OTA out of scope; layout follows from the flash size read in M0.6. Remaining detail (not a question for the user unless it proves tight): the actual NVS and app partition sizes, to be recorded in M0.2 together with the measured app size. | — | — |
| OQ-012 | **M0 vs. M2 board resolver overlap.** M0 says "board definition", M2 says "board resolver". | M0.5 = static board data + label lookup + capability/reservation queries (host-tested); M2 wires the result to drivers and resource conflict checks. | M0.5 |
| OQ-013 | **Table notation.** In the topic table QoS 2 rows carry an asterisk (provisional) while the footnote says QoS 2 for management is *required*. | Read as: QoS 2 required; topic names and retain policy provisional. Recorded as C-014, P-015, C-027. | — |
| OQ-014 | **Retained output + clean session.** Retained output commands delivered at subscription may override the initial value shortly after boot (documented by plan) and ESP-MQTT retained-flag availability in events must be checked for rejecting retained management requests ("where detectable"). | Verify the event structure in M4.3/M5.6 once `espressif/mqtt` is fetched. | M4.3 |
| OQ-015 | **Attenuation and ADC range.** Plan forbids assuming full 3.3 V range; attenuation not chosen. | Choose and document at M2.4 using SDK documentation for the ESP32; ask the user for the intended input voltage range. | M2.4 |
| OQ-016 | **NVS persistence details (Q-019 follow-up).** Behavior of `nvs_set_blob`/`nvs_commit` on power loss during update (old value kept, new value, or neither), maximum blob size for the chosen partition, and write-wear policy. | Read NVS documentation for v6.1.1 in M1.6; verify power-loss behavior on target in M6.2. | M1.6 |
| OQ-017 | **Minimum chip revision and partition sizes.** *Resolved 2026-11-28:* minimum revision stays at the SDK default (C-031); partition layout principle confirmed, concrete sizes recorded as provisional P-021. | — | — |

## 6. Deviations from `PLAN.md`

None to the specification.

**Document discrepancy (2026-11-28):** the user states that Q-013…Q-021 are confirmed as of PLAN.md iteration 8. The `PLAN.md` stored in this repository still reads "iteration 7" and lists them as provisional (§11). `PLAN.md` was not modified (agents may not edit it); this file follows the user's statement. The user may wish to update `PLAN.md` themselves.
