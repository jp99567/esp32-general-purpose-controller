# TASKS.md — implementation backlog

Derived from `PLAN.md` §9 (milestones M0–M6). `PLAN.md` is authoritative; this file is the working backlog. Rules for maintaining it are in `AGENTS.md` §9.

## Status legend

| Status | Meaning |
|---|---|
| `Pending` | Not started. |
| `In progress` | An agent is actively working on it (only one task at a time unless the user says otherwise). |
| `Implemented` | Code/docs exist and build/host tests pass; hardware-dependent acceptance criteria **not yet** demonstrated on the target. |
| `Verified` | **Every** acceptance criterion demonstrated at the stated evidence level, with evidence recorded in the task. |

Evidence levels: **R** reviewed only · **H** host-tested / target-built · **T** hardware-verified on the real ESP32. Each task states the level required for `Verified`.

Git: only the user commits (`AGENTS.md` §10). Where a criterion says a file is "tracked-ready", it means the file exists in the working tree, is not matched by `.gitignore`, and is listed in the task report for the user to commit. Agents never commit.

Task fields: **Depends** (task IDs that must be at least `Implemented`, unless stated), **Decisions** (entries in `DECISIONS.md` that must be settled), **Acceptance** (minimum, from `PLAN.md`), **Evidence** (filled in by the agent; empty until work is done).

Task statuses below are authoritative; the evidence recorded in each task is the only basis for `Implemented`/`Verified`.

---

## M0 — Toolchain and board bring-up

Gate (PLAN §9): reproducible build and flash, boot log, native console responds; board mapping tests pass.

### M0.1 Record the toolchain baseline
- **Status:** Verified (2026-11-28)
- **Depends:** —
- **Decisions:** D-001
- **Acceptance:**
  - In an activated shell, `idf.py --version`, the compiler version, CMake, Ninja, Python and Git versions are captured and recorded in `README.md` and `DECISIONS.md` D-001. — **Met.**
  - Confirms that the installed SDK is exactly v6.1.1; no software was installed or switched. — **Met.**
- **Verify at:** H
- **Evidence (2026-11-28, evidence level H — commands executed; nothing installed, changed, fetched, built or flashed):**
  - Shell used: `bash -c '. ~/.espressif/tools/activate_idf_v6.1.1.sh; ...'` run from `/tmp` (activation script read first; it only sets environment variables and PATH). Activation exit code 0; reported "You are now using IDF version 6.1.1".
  - `idf.py --version` → `ESP-IDF v6.1.1`; `IDF_VERSION=6.1.1`; `git -C $IDF_PATH describe --tags` → `v6.1.1`.
  - `xtensa-esp32-elf-g++ --version` → `xtensa-esp-elf-g++ (crosstool-NG esp-15.2.0_20251204) 15.2.0`; `-dumpmachine` → `xtensa-esp-elf`.
  - `cmake --version` → `cmake version 3.30.5` (`/usr/bin/cmake`); `ninja --version` → `1.12.1` (IDF tools dir); `python --version` → `Python 3.12.3` (IDF venv); `git --version` → `git version 2.43.0`; `esptool version` → `esptool v5.7.0`.
  - `python $IDF_PATH/tools/idf_tools.py check-python-dependencies` → exit 0, "Python requirements are satisfied."
  - Scratch output files written only to `/tmp`. `git status` afterwards showed only documentation edits.
  - Not done (out of scope for M0.1): no project created, no build, no managed-component fetch, no hardware access.
  - Observations: `esptool.py` is a deprecated wrapper (use `esptool`); CMake comes from the system, not the IDF tools directory; the IDF build's C++ standard is still to be determined in M0.2 (OQ-010); `IDF_COMPONENT_LOCAL_STORAGE_URL` is set by activation (V-008, untested).

### M0.2 Create the native C++ project skeleton
- **Status:** Verified (2026-11-28; evidence level H — built, not flashed)
- **Depends:** M0.1. The partition-table step needs the flash size from M0.6, which may (and preferably should) be done first; if M0.6 has not been done, M0.2 must not select a partition table or flash size and must ask the user. (M0.6 was done first: 4 MB.)
- **Decisions:** C-029 (exceptions and RTTI off; SDK default C++ standard to be recorded), C-030 (no OTA; layout from M0.6 flash size), D-003
- **Acceptance:**
  - Minimal ESP-IDF project (CMake, `main` component, `app_main` that logs a startup banner with tag `APP`) for target `esp32`, native C++, no Arduino. — **Met** (builds; the banner has **not** been run on the board, that is M0.7).
  - `sdkconfig.defaults` is tracked-ready; generated `sdkconfig` is git-ignored; chosen C++ settings and partition table (single-app, no OTA slots per C-030; sized from the flash size read in M0.6) recorded in `DECISIONS.md`. — **Met** (C-029, C-031, C-032, V-011).
  - `idf.py set-target esp32 && idf.py build` succeeds from a clean working tree (no `build/` or `sdkconfig`); the exact commands and result are recorded in `README.md`. — **Met.**
  - No empty component directories or stubs. — **Met** (`find` for empty directories outside `build/` and `.git` returned nothing; no `idf_component.yml`, no extra components).
- **Verify at:** H
- **Files created (for the user to commit):** `CMakeLists.txt`, `main/CMakeLists.txt`, `main/main.cpp`, `partitions.csv`, `sdkconfig.defaults`. Generated and git-ignored: `build/`, `sdkconfig`.
- **Evidence (2026-11-28, evidence level H — executed on host; nothing flashed, no managed component involved, no network access needed):**
  - Preconditions checked: no `build/` or `sdkconfig` existed. Shell: `bash` after `. ~/.espressif/tools/activate_idf_v6.1.1.sh`.
  - `idf.py set-target esp32` → exit 0 ("Set Target to: esp32, new sdkconfig will be created"; CMake configuring/generating succeeded). The component list contained only SDK components plus `main`.
  - `idf.py build` → exit 0, 1038 build steps; "Successfully created ESP32 image"; `wroom_io_controller.bin binary size 0x22ba0 bytes. Smallest app partition is 0x200000 bytes. 0x1dd460 bytes (93%) free.` Zero lines containing `warning:` in the build log (only Kconfig NOTE lines from SDK files). This is the size of a trivial app, not a prediction for the final firmware.
  - Generated `sdkconfig` contains: `CONFIG_IDF_TARGET="esp32"`, `CONFIG_ESPTOOLPY_FLASHSIZE="4MB"`, `CONFIG_PARTITION_TABLE_CUSTOM=y`, `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"`, `# CONFIG_COMPILER_CXX_EXCEPTIONS is not set`, `# CONFIG_COMPILER_CXX_RTTI is not set`, `CONFIG_ESP32_REV_MIN_0=y`, `CONFIG_FREERTOS_HZ=100`.
  - Actual compiler flags for `main/main.cpp` (from `build/compile_commands.json` and `build/toolchain/cxxflags`): `-std=gnu++26 -fno-exceptions -fno-rtti -Wall -Werror -Og`. (-Werror is on, so the code is warning-free by construction.)
  - Partition table decoded with `gen_esp32part.py`: `nvs 0x9000 64K`, `phy_init 0x19000 4K`, `factory 0x20000 2M`.
  - `git status`: new untracked files are exactly those listed above; `build/`, `sdkconfig` and `.vscode/` are ignored; no `dependencies.lock` was generated (no managed dependencies yet).
  - Not done: no flashing, no run of the banner, no managed-component fetch (M0.3), no host test (M0.4).

### M0.3 Resolve and pin managed dependencies
- **Status:** Verified (2026-11-28; evidence level H, performed in a scratch project outside the repository)
- **Depends:** M0.2
- **Decisions:** D-002, OQ-001 (resolved), C-034
- **Acceptance:**
  - `espressif/mqtt`, `espressif/cjson` and `espressif/network_provisioning` (plus transitive dependencies) resolve and build, with versions pinned and a lockfile produced. Dependencies not yet needed by the application were **not** added to the real project: resolution was checked in a scratch project in `/tmp`, as the acceptance text allows. Per the user's follow-up decision (C-034, same day) the three dependencies were then also declared in the real project: `main/idf_component.yml` and `dependencies.lock` exist and are tracked-ready. — **Met.**
  - Relevant public headers (`mqtt_client.h`, `cJSON.h`, `network_provisioning/*.h`) inspected, signatures recorded in `DECISIONS.md`. — **Met** (V-013).
  - Registry/offline problems reported rather than worked around. — **Met** (none occurred; V-008).
- **Verify at:** H
- **Evidence (2026-11-28, evidence level H — executed on host; no hardware, nothing flashed; user authorized registry access and the downloads):**
  - Scratch project `/tmp/m03_scratch` (not in repo): same `sdkconfig.defaults`/`partitions.csv` as the real project; `main/idf_component.yml` with `espressif/mqtt "^1.1.0"`, `espressif/cjson "^1.7.19"`, `espressif/network_provisioning "^1.4.0"`.
  - Activated shell, no environment changes. `idf.py set-target esp32` → exit 0 on the first attempt. Log: "Dependencies lock doesn't exist, solving dependencies … Processing 5 dependencies: cjson (1.7.19~2), json_generator (2.1.0), mqtt (1.1.0), network_provisioning (1.4.0), idf (6.1.1)". `IDF_COMPONENT_LOCAL_STORAGE_URL` caused no failure (V-008).
  - Resolved versions and hashes are in the scratch `dependencies.lock` (summary in V-012). Registry: `https://components.espressif.com/`.
  - Build A (dependencies resolved, none referenced): `idf.py build` exit 0, 142,112 bytes. Build B (11 dependency symbols referenced from `app_main`): `idf.py build` exit 0, 739,024 bytes (V-014; indicative only, **not** final firmware size). One compiler warning appeared only in the scratch code (`sink` set but not used) — scratch code, irrelevant.
  - Notes: first attempt to force linking via an unreferenced static array did not link the code (GC of unreferenced sections), so the first "B" number was discarded; the number reported is from the second, valid attempt.
  - Follow-up (user decision C-034, 2026-11-28): added `main/idf_component.yml` (the three constraints above) to the real project and ran `idf.py build` in an activated shell → exit 0; solver output identical to the scratch run (cjson 1.7.19~2, json_generator 2.1.0, mqtt 1.1.0, network_provisioning 1.4.0, idf 6.1.1); `dependencies.lock` generated and identical to the scratch lock apart from `manifest_hash`; `managed_components/` fetched (cjson source at `managed_components/espressif__cjson/cJSON/cJSON.c`); app size unchanged at 0x22ba0 bytes (dependencies unreferenced). `git status`: new untracked `main/idf_component.yml` and `dependencies.lock`; `managed_components/`, `build/`, `sdkconfig` ignored.
  - Files for the user to commit: `main/idf_component.yml`, `dependencies.lock`.
  - SDK compatibility: all four components solved against `idf 6.1.1` and compile/link for esp32 with the v6.1.1 toolchain; their manifests require idf >=5.0 / 5.1 / 5.3.

### M0.4 Host-test infrastructure
- **Status:** Verified (2026-11-28; evidence level H)
- **Depends:** M0.2
- **Decisions:** OQ-009 and OQ-018 (resolved by P-022, P-023), C-033
- **Acceptance:**
  - One documented command builds and runs host tests of pure C++ logic with no hardware dependency, using only already-installed software. — **Met:** `host_test/run.sh` (activated shell). Nothing was installed.
  - A single trivial test demonstrates a pass and a failing test demonstrates a non-zero exit. — **Met** (see evidence).
  - Chosen approach recorded in `DECISIONS.md`; run instructions in `README.md`. — **Met** (P-022, P-023).
- **Verify at:** H
- **Files created (for the user to commit):** `host_test/CMakeLists.txt`, `host_test/run.sh`, `host_test/test_smoke.cpp`, `host_test/test_demo_fail.cpp`. `host_test/build/` is git-ignored.
- **Evidence (2026-11-28, evidence level H — host only, no hardware):**
  - Inventory of installed host software (no installation performed): g++ 13.3.0 (accepts up to `-std=gnu++20`, **not** `gnu++26`), cmake 3.30.5, ctest, make, catch2 3.4.0 package, Unity 2.6.0 inside the ESP-IDF tree.
  - `host_test/run.sh` in an activated shell → exit 0; `test_smoke` (3 tests: framework sanity, `4095*65535 == 268365825` in `uint32_t`, real cJSON parse of `{"version":1}`) → "3 Tests 0 Failures 0 Ignored OK"; ctest "100% tests passed, 0 tests failed out of 1". Built with `-Wall -Wextra -Werror -std=c++20`.
  - `host_test/run.sh -DHOST_TEST_DEMO_FAIL=ON` → **exit 8**; ctest "50% tests passed, 1 tests failed out of 2"; Unity output `test_always_fails:FAIL: Expected 1 Was 2`. Re-running with `-DHOST_TEST_DEMO_FAIL=OFF` → exit 0 again.
  - Without `IDF_PATH` the script stops with "IDF_PATH is not set: activate ESP-IDF first".
  - `idf.py build` still succeeds after adding `host_test/` (app size unchanged, 0x22ba0 bytes); `host_test/` is not an ESP-IDF component.
  - Limits: the host standard is C++20 while the target uses `gnu++26`; code is compiled with both only once real logic exists (M1). The tests exercise no project logic yet.

### M0.5 Board definition (static data and label lookup)
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; the physical labels of the board data were confirmed separately by M0.8 on 2026-11-29)
- **Depends:** M0.4
- **Decisions:** OQ-012 (resolved 2026-11-29), P-001, P-025; candidate table in PLAN §2.1 (unverified until M0.8)
- **Acceptance:**
  - Printed label (`D2`, `D34`, `VP`, `RX0`, …) → native GPIO number lookup; unknown labels rejected; power/EN pins are not configurable. — **Met** (`board::lookup`; host tests `test_every_supported_label_resolves_to_native_gpio`, `test_unknown_and_invalid_labels_rejected`, `test_power_ground_and_en_are_not_configurable`).
  - Per-pin capabilities: digital input, digital output, PWM-capable, ADC1 channel (GPIO36 ch0, 39 ch3, 32 ch4, 33 ch5, 34 ch6, 35 ch7 — re-checked against `soc/adc_channel.h`, V-017), input-only flag (34/35/36/39), no-internal-pull flag, boot-strap flag (0, 2, 5, 12, 15), console reservation (GPIO1/3). — **Met** (`board::Pin` flags plus `check_function` / `check_pull`; boot-strap flags follow PLAN and the ESP32 datasheet, they cannot be checked against the SDK, V-017; GPIO0 is not on the header).
  - Host tests pass, including: each label in the candidate table resolves; GPIO34 rejects output and pull; GPIO1/3 reserved; ADC2 pins rejected for ADC. — **Met** (22 tests, see evidence).
  - Board data lives separately from core logic. — **Met** (`components/board/`, no dependency on any other project code; no core logic exists yet).
- **Verify at:** H (physical label check is M0.8)
- **Files created (for the user to commit):** `components/board/CMakeLists.txt`, `components/board/include/board.hpp`, `components/board/board_sdk_check.cpp`, `host_test/test_board.cpp`. **Modified:** `host_test/CMakeLists.txt`.
- **Evidence (2026-11-29, evidence level H; nothing flashed, no GPIO initialized or driven, no hardware access):**
  - Design: header-only, constexpr, platform-independent C++20 (`board.hpp`, no ESP-IDF headers). Native numbers are stored as plain `int8_t` equal to the `gpio_num_t` / `adc_channel_t` enumerator values. `board_sdk_check.cpp` (target build only, contains no code) `static_assert`s the table against the installed SoC headers. Public interface and decisions: P-025.
  - SDK facts verified from the installed v6.1.1 tree and docs: V-017.
  - `host_test/run.sh` (activated shell) → exit 0; ctest "100% tests passed, 0 tests failed out of 2" (`test_smoke`, `test_board`); `./host_test/build/test_board` → "22 Tests 0 Failures 0 Ignored OK". Built with `-Wall -Wextra -Werror -std=c++20`.
  - Test sensitivity (mutation check on copies in `/tmp`, repository untouched): 8 deliberate data/logic mutations of the host-tested header (wrong ADC channel, missing no-pull flag, ADC2 flag removed, spurious strap flag, console flag removed, wrong GPIO number, EN removed from the non-configurable list, prefix-matching lookup) each made `test_board` fail (exit codes 1–3).
  - `idf.py build` (activated shell) → exit 0, no warnings (`-Werror`); `board_sdk_check.cpp.obj` compiled; `wroom_io_controller.bin` 0x2f540 bytes, unchanged (the check emits no code). Observation: with an existing `build/` directory the new component was **not** compiled until `idf.py reconfigure` was run (CMake did not re-scan `components/`); after `idf.py reconfigure` it was part of the build. A clean `set-target` build was not re-run in this task.
  - Target-side check sensitivity: replaying the real compile command for `board_sdk_check.cpp` with 6 mutated copies of `board.hpp` (in `/tmp`) failed the compilation with the expected `static_assert` message each time (ADC1 duplicate/table inconsistency, ADC2 flag, console flag, input-only vs SDK output mask, invalid GPIO number, output-capable pin marked input-only); the unmutated copy compiled with exit 0.
  - Not done / not claimed: the physical labels were confirmed by the user in M0.8 (not by these tests); no GPIO, ADC or LEDC runtime behavior was exercised; boot-strap flags are not SDK-checked; electrical behavior of any pin was not tested.

### M0.6 Identify the physical board and chip
- **Status:** Verified (2026-11-28)
- **Depends:** M0.1 only. May be performed **before M0.2** so that flash capacity is known before the partition table is selected. It needs no project; it uses the esptool already installed with the SDK.
- **Decisions:** D-003, P-001, C-030
- **Acceptance:**
  - With user-approved read-only commands, the chip type and revision, flash size and USB-UART bridge are recorded (MAC address deliberately not recorded). — **Met.**
  - Serial device is documented generically (no machine-specific path in tracked files). — **Met.**
  - D-003 updated from "pending" to confirmed or contradicted. — **Met** (chip confirmed; module/board identity remains for M0.8, see D-003).
- **Verify at:** T
- **Evidence (2026-11-28, evidence level T — executed against the real board; user approved read-only access and supplied the port):**
  - Port `/dev/ttyUSB0` (user-supplied; runtime detail only), mode `crw-rw---- root:dialout`, user is in `dialout`. udev properties: Silicon Labs CP2102 USB-to-UART bridge, USB ID `10c4:ea60`, driver `cp210x`.
  - `esptool --port /dev/ttyUSB0 chip-id` (esptool v5.7.0) → exit 0: `Detecting chip type... ESP32`; `Chip type: ESP32-D0WDQ6 (revision v1.0)`; features `Wi-Fi, BT, Dual Core, 240MHz, Vref calibration in eFuse, Coding Scheme None`; crystal 40 MHz. (esptool notes "ESP32 has no chip ID" and reads the MAC instead; the MAC is not recorded.)
  - `esptool --port /dev/ttyUSB0 flash-id` → exit 0: flash manufacturer ID `5e`, device `4016`, **detected flash size 4MB**, flash voltage set by strapping pin 3.3 V.
  - Only the read-only subcommands `chip-id` and `flash-id` were run. esptool uploads its RAM stub and ends with a "Hard resetting via RTS pin", so the board was **reset** twice; nothing was written to or erased from flash (no `write-flash`, `erase-flash`, `erase-region`, eFuse commands).
  - SDK support check (reviewed, not built): `components/esp_hw_support/port/esp32/Kconfig.hw_support` offers minimum-revision choices v0.0 … v3.1 with default `ESP32_REV_MIN_0`; `COMPATIBILITY.md` lists ESP32 v1.0 as supported.
  - Not determined by these commands: the module marking (WROOM-32 vs other), the pin-label layout, and whether the board is the 30-pin variant — visual/user confirmation is M0.8.

### M0.7 Minimal native UART console, flash and boot log on target
- **Status:** Verified (2026-11-29)
- **Depends:** M0.2 (Verified), M0.6 (Verified) — both satisfied.
- **Decisions:** C-037 (target code may use newer C++), P-024; flashing and reset authorized by the user for this task (normal flash and reset only; no full erase, no eFuse changes).
- **Scope:** implement the minimal native console in firmware with the SDK's `esp_console` REPL facilities on the default console (UART0), keep the existing banner and standard logging, register only the SDK `help` command. No Wi-Fi, MQTT, GPIO, ADC or PWM initialization; no custom console abstraction; no custom commands.
- **Acceptance:**
  - Console code implemented (REPL initialized in `app_main`) and the project builds. — **Met.**
  - `idf.py -p <PORT> flash` flashes the image; boot log captured. — **Met** (flash run once; full boot log quoted below).
  - The console accepts a typed line and answers `help` over the USB-UART bridge. — **Met:** `help` returns the help command's own usage text; unknown commands return `Unrecognized command`.
  - The prompt remains usable while asynchronous log lines appear (PLAN §7). — **Not applicable to M0.7; deferred to M3.5** (user decision 2026-11-29): the application emits no log lines after startup, so there is no asynchronous log traffic to test with yet. The check is added to M3.5's acceptance.
  - Steps in `README.md` marked verified only after being run exactly as written. — **Met** (flash, monitor and all build steps verified).
- **Verify at:** T
- **Files changed (for the user to commit):** `main/main.cpp`, `main/CMakeLists.txt` (`PRIV_REQUIRES console`).
- **Evidence (2026-11-29, evidence level T; all items executed and verified on the real board by the user):**
  - Build: clean and incremental builds verified; no warnings.
  - Flash: `idf.py -p /dev/ttyUSB0 flash` verified; bootloader, partition table and app image flashed successfully.
  - Boot log: standard ESP-IDF v6.1.1 bootloader output, partition table reads correctly (`nvs / phy_init / factory`), application banner appears.
  - Console on target: `idf.py monitor` run in a real terminal confirmed the `esp> ` prompt, `help` command returns expected usage text, unknown commands return `Unrecognized command`. Line editing and history confirmed working.
  - Reset behavior: multiple reset cycles verified; each produces one clean boot (no garbage, no reset loops).
  - Host tests: `host_test/run.sh` still passes after M0.7 changes.
  - **Open observation (unresolved, kept open per user instruction; OQ-019):** the first agent capture after flashing on 2026-11-28 showed garbage/reset-loop-like output for about 6 s. The user's manual verification on 2026-11-29 (clean/incremental build, flash, `idf.py monitor`, reset cycles) saw clean single boots and no recurrence. The cause was never identified (candidates: DTR/RTS auto-reset transient or the CP2102 right after flashing; an intermittent fault is not ruled out). It did not block `Verified` for M0.7, which is based on the user's manual results; watch for recurrence on later flashes.
- **Legacy evidence from agent execution (2026-11-28):**
  - SDK API check (installed headers/source, evidence R): `components/console/esp_console.h` provides `esp_console_new_repl_stdio(const esp_console_repl_config_t*, esp_console_repl_t**)` ("uses the active stdio driver", used by the v6.1.1 console example), `ESP_CONSOLE_REPL_CONFIG_DEFAULT()`, `esp_console_register_help_command(void)`, `esp_console_start_repl(esp_console_repl_t*)`. `esp_console_new_repl_uart()` also exists but sits in a section marked `TODO IDF-14810: Remove`; therefore the stdio variant was used. It runs on UART0 because `CONFIG_ESP_CONSOLE_UART_DEFAULT=y`, `CONFIG_ESP_CONSOLE_UART_NUM=0`, baud 115200 (generated sdkconfig). The header notes the REPL helpers are intended for examples/compactness; they were used here as requested. Error handling: each call's `esp_err_t` is checked; failure is logged (no abort).
  - `idf.py build` → exit 0, no warnings (`-Werror`); `wroom_io_controller.bin` 0x2f540 bytes (was 0x22ba0), 91 % of the 2 MiB partition free.
  - `idf.py -p /dev/ttyUSB0 flash` → exit 0: bootloader 25,904 bytes at 0x1000, partition table 3,072 bytes at 0x8000, app 193,856 bytes at 0x20000, "Hash of data verified." for each, "Hard resetting via RTS pin". No erase command was run.
  - Boot log after a reset pulse (captured with pyserial; ROM lines, bootloader, then the app): `rst:0x1 (POWERON_RESET),boot:0x13 (SPI_FAST_FLASH_BOOT)`; `I (29) boot: ESP-IDF v6.1.1 2nd stage bootloader`; `SPI Flash Size : 4MB`; partitions `nvs 00009000 00010000`, `phy_init 00019000 00001000`, `factory 00020000 00200000`; `Loaded app from partition at offset 0x20000`; `cpu_start: GPIO 3 and 1 are used as console UART I/O pins`; `app_init: Project name: wroom_io_controller`; `ESP-IDF: v6.1.1`; `Chip rev: v1.0`; `main_task: Calling app_main()`; `I (255) APP: wroom_io_controller starting (ESP-IDF v6.1.1)`; then the console text "Type 'help' to get the list of commands. … Line editing and history features are disabled." and the prompt `esp> `; `I (1275) main_task: Returned from app_main()`. No `W` or `E` lines in the bootloader or application part.
  - Console: `help` → `help  [<string>] [-v <0|1>]` plus the description lines of the SDK help command and a new `esp> ` prompt; `nosuchcmd` → `Unrecognized command`.
  - Reboot-loop check: after the console tests, 30 s idle capture → 0 bytes, 0 bootloader banners. Five further resets, each observed for 15 s → exactly one bootloader banner and one application start per reset (about 3,100 bytes each time).
  - **Anomaly (unexplained, reported honestly):** my very first capture script (opened the port, then set DTR/RTS) printed a stream of garbage characters and about forty repeated "rst:ets Jun  8 2016 00:22:57" fragments during its 6 s window, i.e. what looked like repeated resets. It ran right after the flash. The same script rerun later, and all cleaner scripts, showed one normal boot. I could not reproduce it in 6 further attempts and did not identify the cause (candidates: a transient from the auto-reset DTR/RTS lines or the CP2102 right after flashing; a real intermittent fault is not ruled out).
  - Host tests: `host_test/run.sh` → exit 0 (1 of 1 test executable passed) after the change.
  - Not done: no Wi-Fi/MQTT/GPIO/ADC/PWM initialization; no custom commands; no `idf.py monitor`; no erase.

### M0.8 Verify physical pin labels
- **Status:** Verified (2026-11-29; evidence level T = visual inspection of the real board by the user, reported to the agent; the agent did not observe the board)
- **Depends:** M0.5, M0.6
- **Decisions:** PLAN §2.1 candidate table; D-003; P-001, P-025, OQ-020, OQ-021 (resolved)
- **Acceptance:**
  - The board's printed labels, header order and the ADC1 channel pins are compared with the candidate table in PLAN §2.1; discrepancies recorded. — **Met:** the user compared all 30 header positions (USB connector at top) with the mapping table in `README.md` (identical to PLAN §2.1) and reported that everything matches; no discrepancies.
  - Board data in M0.5 corrected where the hardware differs (and PLAN discrepancy reported to the user, not edited in PLAN.md). — **Met, nothing to correct:** no difference found, so `board.hpp` and `test_board.cpp` are unchanged and there is no PLAN discrepancy to report.
  - Procedure and results documented without requiring unsafe electrical tests. — **Met** (README "Physical pin-label verification (M0.8)": visual inspection only; result recorded there).
- **Verify at:** T (visual inspection plus user confirmation where needed)
- **Evidence (2026-11-29, evidence level T, user-reported visual inspection; no firmware, probing or electrical test involved):**
  - Module marking: **WROOM-32** (as reported; the exact suffix such as -32D/-32E was not stated). Not a WROVER, so GPIO16/17 (`RX2`/`TX2`) are not used for PSRAM and OQ-021 is resolved.
  - 15 header pins per side (30 in total).
  - Printed labels: `VN` / `VP` (not `SVN`/`SVP`) and the `D<n>` style (e.g. `D15`).
  - After a follow-up confirmation question, the user reported that **all** remaining items match the README table: all 30 positions in the same order, `RX2`/`TX2`/`RX0`/`TX0` printed without extra text, `EN`, `3V3`, `VIN` and both `GND` positions, and the ADC1 pins (`VP`, `VN`, `D32`, `D33`, `D34`, `D35`) in the table's positions.
  - Not covered by this task: electrical behavior of any pin, the boot-strap flags (taken from PLAN and the datasheet, V-017), OQ-020 (GPIO4), and the exact module suffix.

### M0.9 M0 documentation and gate review
- **Status:** Pending
- **Depends:** M0.1–M0.8
- **Acceptance:** `README.md` build/flash/monitor/test instructions verified end-to-end from a clean checkout; all M0 gate items shown with evidence; open questions for M1 listed.
- **Verify at:** T
- **Evidence:** —

---

## M1 — Configuration and pure logic

Gate (PLAN §9): even N normalized (254→255), 256/0/negative rejected; M=65535 works without overflow, M=0/65536 rejected; N=M=1 works; independent channels and exact block boundaries; strict threshold equality does not publish; debounce rejects unstable sequences; invalid config leaves prior stored config intact.

### M1.1 ADC block filter (median then average)
- **Status:** Pending
- **Depends:** M0.4
- **Decisions:** C-001, C-002, C-003, C-006, P-002
- **Acceptance (host tests):**
  - Median block of N raw samples followed by average of M medians; a result consumes exactly N×M samples; non-overlapping; no sliding windows.
  - Result produced exactly at block boundaries (not before, not after); partial blocks are never reported; initial result 0.
  - N=M=1 valid; M=65535 with maximum 12-bit samples (4095) produces no overflow (sum ≤ 268365825 in `uint32_t`); average truncates toward zero.
  - Two or more channels with different N/M run independently.
  - Preallocated buffers only; no allocation after construction/initialization.
- **Verify at:** H
- **Evidence:** —

### M1.2 Filter parameter validation and normalization
- **Status:** Pending
- **Depends:** M0.4
- **Decisions:** C-002, C-003, C-004
- **Acceptance (host tests):**
  - N: 254→255 (even increased by one), 1 stays 1, 255 stays 255; 0, negative, 256 and larger values (including values that would wrap if narrowed) rejected **before** narrowing.
  - M: 1 and 65535 accepted; 0, negative, 65536 and larger rejected.
  - H: nonnegative integer; negative rejected; default 0.
- **Verify at:** H
- **Evidence:** —

### M1.3 Publication threshold and baseline tracking
- **Status:** Pending
- **Depends:** M1.1
- **Decisions:** C-004, C-006
- **Acceptance (host tests):**
  - Publish only when `abs(new − last_published) > H`; equality does not publish; H=0 publishes any change; widened arithmetic for the difference.
  - Baseline is advanced only on a successfully accepted publication (not on enqueue failure); flush bypasses the threshold and updates the baseline for accepted publications.
  - Flush returns the latest completed result (0 if none) and does not reset filters.
- **Verify at:** H
- **Evidence:** —

### M1.4 Digital input debounce
- **Status:** Pending
- **Depends:** M0.4
- **Decisions:** C-007, P-003
- **Acceptance (host tests):**
  - Count of 1 accepts immediately; count K accepts a new state only after K consecutive scans of the same candidate; any differing raw value resets the candidate count; unstable sequences never change the state.
  - Initial reported state 0 until a state is established; counters saturate (no overflow).
  - Flush returns current debounced state.
- **Verify at:** H
- **Evidence:** —

### M1.5 Configuration schema: parse, validate, normalize
- **Status:** Pending
- **Depends:** M0.3, M0.5, M1.2
- **Decisions:** C-024, C-028, P-014, P-019, P-003, P-004, OQ-004, OQ-005, OQ-006, OQ-008
- **Acceptance (host tests):**
  - Accepts the example JSON in PLAN §5; empty pin map is valid with 10 ms default scan interval.
  - Rejects: syntax errors, wrong types, non-integer numbers, out-of-range values, duplicate keys, unknown fields, unsupported `version`, unknown board labels, unsupported function for a pin (e.g. output on GPIO34, ADC on ADC2 pin, console pins), unsupported pull, duplicate/reserved/invalid logical names, PWM timer/channel resource conflicts (as far as pure logic can determine), oversize payload — each with a specific error string; the whole configuration is rejected on any error.
  - Required fields enforced; documented defaults applied to threshold, pull, output initial value, PWM frequency/resolution; digital output initial values 0/1; PWM initial value within `0…2^bits−1`.
  - Even N normalized in the stored output; normalized JSON is deterministic.
  - Boot-strap pin use produces a warning (per OQ-008 resolution), not a rejection.
  - Parser uses cJSON only after bounded-size input check; no unbounded allocation from input size.
- **Verify at:** H
- **Evidence:** —

### M1.6 Configuration persistence in NVS with safe default
- **Status:** Pending
- **Depends:** M1.5
- **Decisions:** C-026, C-028, OQ-007, OQ-016, V-005
- **Acceptance:**
  - Normalized JSON stored as one NVS value; commit completes before success is reported; identical writes are skipped (no flash wear).
  - Stored configuration is re-validated at startup; if missing or invalid, an empty safe I/O configuration is used, management access is preserved, the failure is logged, and stored data is **not** erased.
  - Active and stored configurations are separate objects.
  - Storage is behind a narrow interface so host tests can fake it (host: invalid set leaves prior stored config intact, write failure reported explicitly, identical write skipped).
  - On target: store, reboot, read back (T).
- **Verify at:** H for logic; T for NVS behavior (power-loss behavior is M6.2)
- **Evidence:** —

### M1.7 M1 gate review
- **Status:** Pending
- **Depends:** M1.1–M1.6
- **Acceptance:** Every M1 gate item mapped to a named passing test (or marked unmet); host test command and output recorded; target NVS read/write evidence recorded or explicitly marked not done.
- **Verify at:** H (+T for NVS)
- **Evidence:** —

---

## M2 — Hardware I/O

Gate (PLAN §9): three or more configured ADC channels operate independently; digital debounce follows scan count; PWM and digital outputs match commands and initial settings; unsupported pins/timer conflicts rejected; flush does not disturb filters; no unbounded allocation in scan loop.

### M2.1 Resource plan and conflict validation
- **Status:** Pending
- **Depends:** M0.5, M1.5
- **Decisions:** P-004
- **Acceptance:**
  - Verified from `driver/ledc.h` and docs: number of LEDC timers/channels, speed modes and frequency/resolution relationship on ESP32; the actual achievable frequency/resolution is checked at configuration time (e.g. via `ledc_find_suitable_duty_resolution` or equivalent) and invalid combinations rejected.
  - PWM pins sharing a timer require identical frequency/resolution; conflicts rejected with a specific error.
  - Host tests for the pure part; ADC1-only and input-only rules reused from the board definition.
- **Verify at:** H (hardware behavior in M2.3)
- **Evidence:** —

### M2.2 Digital input and output drivers
- **Status:** Pending
- **Depends:** M2.1
- **Decisions:** P-003
- **Acceptance:**
  - `esp_driver_gpio` configuration for inputs (pull none/up/down) and outputs with initial level; all `esp_err_t` checked.
  - Initial outputs applied before any network start.
  - On target: input reads a known level; output drives its initial value (T).
- **Verify at:** T
- **Evidence:** —

### M2.3 PWM outputs (LEDC)
- **Status:** Pending
- **Depends:** M2.1
- **Decisions:** P-004
- **Acceptance:**
  - Configured frequency/resolution applied; duty 0…(2^bits−1) accepted, out-of-range rejected, not clamped; initial duty applied at startup; calls serialized (duty APIs are not thread-safe per the header).
  - On target: measured/observed output matches commanded duty at the default and at least one non-default frequency/resolution (T); measurement method recorded.
- **Verify at:** T
- **Evidence:** —

### M2.4 ADC1 oneshot sampling
- **Status:** Pending
- **Depends:** M2.1
- **Decisions:** P-002, OQ-015
- **Acceptance:**
  - Attenuation chosen and documented in `DECISIONS.md` and `README.md` including the measurable input range and the limit that full 3.3 V is not assumed.
  - ADC1 unit and configured channels initialized via `esp_adc` oneshot API; ADC2 never used; raw 12-bit values returned.
  - A failed read is reported as a failure, never as 0; errors are rate-limited.
  - On target: at least three channels read plausible values at known inputs (T).
- **Verify at:** T
- **Evidence:** —

### M2.5 Periodic acquisition task
- **Status:** Pending
- **Depends:** M1.1, M1.3, M1.4, M2.2, M2.4
- **Decisions:** C-005, OQ-004
- **Acceptance:**
  - One periodic FreeRTOS task, absolute-period scheduling, no unbounded catch-up; common interval T for all ADC and digital inputs; overruns counted.
  - Per scan: one raw sample per enabled ADC channel; digital inputs debounced by scan count; filter buffers allocated at init only; no network, flash or verbose logging in the loop.
  - Latest results available via snapshot/coalescing (no unbounded queue).
  - On target: three or more ADC channels with different N/M operate independently; debounce follows scan count (T).
- **Verify at:** T
- **Evidence:** —

### M2.6 Output command and input flush interfaces (internal)
- **Status:** Pending
- **Depends:** M2.2, M2.3, M2.5
- **Decisions:** C-006, C-008
- **Acceptance:**
  - Single internal entry point to apply an output value (digital 0/1, PWM range checked); serialized with a short lock or queue; idempotent; never blocks on network/flash.
  - Internal flush returns latest ADC/debounced digital values without resetting filters and excludes outputs (called directly, not through a text parser).
  - On target: repeated identical commands harmless; flush during acquisition leaves filter results unchanged (T).
- **Verify at:** T
- **Evidence:** —

### M2.7 Application bootstrap: stored config to active I/O
- **Status:** Pending
- **Depends:** M1.6, M2.5, M2.6
- **Acceptance:**
  - Startup order: NVS, console, load/validate stored config (empty safe fallback), apply initial outputs, start acquisition; I/O runs with no network code present yet.
  - Invalid or missing stored config produces a logged warning/error and an empty active configuration without erasing storage.
  - On target: reboot with a stored valid config activates it; with corrupted stored data, device boots with empty config (T).
- **Verify at:** T
- **Evidence:** —

### M2.8 Timing and memory measurement
- **Status:** Pending
- **Depends:** M2.5
- **Acceptance:**
  - Scan period jitter, overrun count, free heap before/after configuration, task stack high-water marks, and firmware size are measured on the target with the method stated; only measured numbers are recorded; limitations noted (no hard real-time claim).
- **Verify at:** T
- **Evidence:** —

### M2.9 M2 gate review
- **Status:** Pending
- **Depends:** M2.1–M2.8
- **Acceptance:** Every M2 gate item shown with target evidence; unsupported pin/timer-conflict rejections demonstrated; no unbounded allocation in the scan loop justified by code review plus a heap-stability observation.
- **Verify at:** T
- **Evidence:** —

---

## M3 — Commissioning and networking

Gate (PLAN §9): erased device can be commissioned using documented existing client plus console; credentials survive reboot; AP loss/recovery does not stop local I/O; console works offline; no secrets in logs.

### M3.1 Network lifecycle coordinator
- **Status:** Pending
- **Depends:** M2.7
- **Decisions:** C-022, C-023, P-017
- **Acceptance:**
  - Thin event-driven coordinator on `esp_event`/`esp_netif`/`esp_wifi`: STA mode, DHCP, IP acquired/lost events, bounded retry with backoff, disconnect reason logged.
  - Local I/O and console unaffected by connection state.
  - On target: AP loss and recovery observed with I/O running (T).
- **Verify at:** T
- **Evidence:** —

### M3.2 Native provisioning (SoftAP)
- **Status:** Pending
- **Depends:** M3.1, M0.3
- **Decisions:** C-021, OQ-002, OQ-003, V-003, V-004
- **Acceptance:**
  - `espressif/network_provisioning` API names, headers and required Kconfig verified against the fetched component before use.
  - Unprovisioned device starts SoftAP provisioning with the agreed security scheme and per-device secret; provisioned device skips provisioning; credentials persist across reboot and never appear in logs.
  - Existing Espressif client (as decided in OQ-003) successfully provisions an erased device (T).
- **Verify at:** T
- **Evidence:** —

### M3.3 Local console commands and MQTT settings storage
- **Status:** Pending
- **Depends:** M2.7
- **Decisions:** P-020, OQ-007
- **Acceptance:**
  - `esp_console` commands `help`, `status`, `reboot`, `mqtt_get`, `mqtt_set` (broker URI, optional credentials, base path, station name) with argument parsing via the SDK's argtable/console facilities; `flush_all` may be registered later in M5.3.
  - MQTT settings stored in a separate application NVS namespace; credentials never printed (`mqtt_get` redacts); full arguments never logged; changes apply after reboot.
  - Validation of station name/base path per OQ-005; malformed arguments rejected with `ERROR <reason>`.
  - On target: set, reboot, read back (redacted) (T).
- **Verify at:** T
- **Evidence:** —

### M3.4 Wi-Fi reset and reprovisioning
- **Status:** Pending
- **Depends:** M3.2, M3.3
- **Acceptance:**
  - Console `wifi_reset` clears SDK-managed Wi-Fi credentials (verified API) and reboots into provisioning; it does not touch MQTT or I/O configuration.
  - On target: reset then reprovision works (T).
- **Verify at:** T
- **Evidence:** —

### M3.5 Logging conventions and secret hygiene
- **Status:** Pending
- **Depends:** M3.1
- **Acceptance:**
  - Tags per PLAN §7 in use; INFO/WARN/ERROR semantics followed; startup/version, Wi-Fi association/disconnection reason, IP events, command name/result logged; no routine data logging; repeated errors rate-limited.
  - Review (code grep plus captured log from a full commissioning run) shows no passwords, tokens, credential-bearing URIs, or PoP/credential material.
  - **Deferred from M0.7 (user decision 2026-11-29):** asynchronous logging and the console coexist: while asynchronous log lines appear (e.g. Wi-Fi/IP events), the `esp> ` prompt stays usable and typed input is not corrupted (PLAN §7), observed on the target in a real terminal.
- **Verify at:** T (captured log)
- **Evidence:** —

### M3.6 Commissioning and recovery documentation
- **Status:** Pending
- **Depends:** M3.2–M3.4
- **Acceptance:** `README.md` documents erase → flash → provision → console MQTT setup → reboot, plus recovery (Wi-Fi reset, NVS erase); each documented step was executed as written on target.
- **Verify at:** T
- **Evidence:** —

### M3.7 M3 gate review
- **Status:** Pending
- **Depends:** M3.1–M3.6
- **Acceptance:** all M3 gate items shown with target evidence, including AP-loss test and offline console use.
- **Verify at:** T
- **Evidence:** —

---

## M4 — MQTT I/O

Gate (PLAN §9): broker confirms QoS/retain; no output state topics; duplicate output updates harmless; reconnect flush sends latest inputs only; no stale retained cleanup; network outage preserves outputs and sampling; queue memory remains bounded.

### M4.1 MQTT transport: connection, availability, LWT
- **Status:** Pending
- **Depends:** M3.1, M3.3, M0.3
- **Decisions:** C-013, P-015, P-018
- **Acceptance:**
  - `mqtt_client.h` API verified from the fetched component. Client starts only after IP acquired, uses stored settings, keepalive 30 s, automatic reconnect, clean session, bounded outbox/queues.
  - Retained QoS 1 last will `0` on `<P>availability`; `1` published (retained, QoS 1) after subscriptions are established; `0` on graceful shutdown when possible.
  - Callbacks copy/dispatch bounded data and never block on flash or acquisition.
  - With an actual broker (available tooling to be identified, not assumed): availability and LWT observed (T).
- **Verify at:** T
- **Evidence:** —

### M4.2 Input publication
- **Status:** Pending
- **Depends:** M4.1, M2.5, M1.3
- **Acceptance:**
  - ADC and digital inputs published as plain decimal strings on `<P><name>`, QoS 1, retained, on completed result passing strict threshold / debounced change.
  - Baseline advanced only on accepted publication; no enqueue of ordinary input history while disconnected; latest state kept in RAM; bookkeeping serialized and aware of connection generation.
  - Broker observation confirms topics, payload format, QoS and retain flag (T).
- **Verify at:** T
- **Evidence:** —

### M4.3 Output subscriptions and dispatch
- **Status:** Pending
- **Depends:** M4.1, M2.6
- **Decisions:** P-005, OQ-014
- **Acceptance:**
  - Explicit subscriptions (QoS 1) to each configured output topic; payload parsed as a strict decimal integer; invalid or out-of-range payloads rejected (logged, no clamp, no state change); no output state topic, no acknowledgement published.
  - Retained commands accepted on subscription; behavior (may override initial value) documented in `README.md`.
  - Duplicate updates harmless; outputs preserved across disconnection (T).
- **Verify at:** T
- **Evidence:** —

### M4.4 Automatic flush after (re)connection
- **Status:** Pending
- **Depends:** M4.2
- **Acceptance:**
  - After connection/reconnection the internal flush publishes the latest ADC and debounced digital values (not outputs), bypassing thresholds and updating the baseline for accepted publications, without losing concurrent updates.
  - Online (`availability = 1`) is published after subscriptions are established.
  - Reconnect flush sends latest values only; no stale replay observed (T).
- **Verify at:** T
- **Evidence:** —

### M4.5 Experimental verification of ESP-MQTT outbox and reconnect behavior
- **Status:** Pending
- **Depends:** M4.2
- **Decisions:** P-018
- **Acceptance:**
  - Experiments (broker outage with queued publishes, reconnect, outbox size/expiry settings) are run on the target; observed behavior, chosen outbox/queue limits and rationale recorded in `DECISIONS.md`; heap use remains bounded under repeated outages.
- **Verify at:** T
- **Evidence:** —

### M4.6 M4 gate review
- **Status:** Pending
- **Depends:** M4.1–M4.5
- **Acceptance:** each M4 gate item demonstrated against a real broker with recorded evidence; confirmation that no topics are cleared and no output state topics exist.
- **Verify at:** T
- **Evidence:** —

---

## M5 — Remote management

Gate (PLAN §9): empty device remotely configurable; invalid JSON rejected without overwrite; valid JSON persists but does not activate before reboot; get returns stored config; reboot activates; fragmented/oversize payloads handled; no dedicated flush_all topic; command responses use correct transport; no retained management messages.

### M5.1 Bounded message reassembly
- **Status:** Pending
- **Depends:** M4.1
- **Decisions:** OQ-007
- **Acceptance:**
  - Fragmented MQTT messages (using the event's offset/total length fields, verified in the header) are reassembled into a bounded buffer; oversize or inconsistent fragment sequences are rejected without allocation proportional to the claimed size; maximum documented.
  - Host tests for the reassembly logic; target test with a payload larger than one MQTT event chunk (T).
- **Verify at:** H + T
- **Evidence:** —

### M5.2 Management worker and serialization
- **Status:** Pending
- **Depends:** M5.1
- **Decisions:** P-016
- **Acceptance:**
  - A management worker task processes one operation at a time; a second request while busy gets a defined busy response; no blocking of the MQTT callback; no flash writes under I/O locks.
- **Verify at:** T
- **Evidence:** —

### M5.3 Shared command processor
- **Status:** Pending
- **Depends:** M3.3, M5.2
- **Decisions:** P-020
- **Acceptance:**
  - One set of handlers for `help`, `status`, `reboot`, `flush_all` reachable from the local console and from the MQTT `request` topic; `mqtt_get`, `mqtt_set`, `wifi_reset` are local-only and rejected over MQTT; responses return through the originating transport (not direct UART writes for MQTT requests); `OK` / `ERROR <reason>` format.
  - Malformed or unauthorized commands rejected; `status` shows no secrets.
  - Internal automatic flush does not go through the text parser.
  - **QoS 2 for textual commands (C-014):** the device subscribes to `<P>request` at QoS 2 and publishes every response on `<P>response` at QoS 2, non-retained. Verified against a real broker by observation (subscription QoS granted, published QoS and retain flag of the response); the ESP-MQTT subscribe/publish API and event fields used are verified from the fetched headers first. If the broker downgrades QoS, that is reported rather than hidden.
- **Verify at:** T
- **Evidence:** —

### M5.4 `config/get` and `config/set`
- **Status:** Pending
- **Depends:** M5.2, M1.6
- **Decisions:** C-025, C-027, P-015
- **Acceptance:**
  - Subscriptions at QoS 2; replies at QoS 2, not retained. `config/get` (empty payload) publishes stored normalized JSON on `config`; failures reported on `config/result`.
  - `config/set` validates (M1.5), persists (M1.6), and publishes `config/result` such as `{"success":true,"reboot_required":true}` or `{"success":false,"error":"..."}`; persistence failure reported explicitly; no automatic reboot; active configuration unchanged until reboot.
  - Empty device can be configured remotely; invalid JSON leaves the prior stored config intact (T).
- **Verify at:** T
- **Evidence:** —

### M5.5 Reboot lifecycle
- **Status:** Pending
- **Depends:** M5.3
- **Decisions:** C-010
- **Acceptance:**
  - `reboot` over MQTT sends its response and allows a bounded (documented) time for the QoS 2 exchange before restart; no indefinite wait; availability `0` published on graceful shutdown when possible.
  - After reboot the stored configuration is active (T).
- **Verify at:** T
- **Evidence:** —

### M5.6 Retained management request rejection
- **Status:** Pending
- **Depends:** M5.3, M5.4
- **Decisions:** OQ-014
- **Acceptance:**
  - Retained requests delivered on subscription are detected (flag verified in the fetched ESP-MQTT event structure) and rejected without execution; device never publishes retained management messages.
  - Demonstrated against a broker with a deliberately retained request (T).
- **Verify at:** T
- **Evidence:** —

### M5.7 M5 gate review
- **Status:** Pending
- **Depends:** M5.1–M5.6
- **Acceptance:** each M5 gate item demonstrated on target with evidence, including oversize/fragmented payloads and the absence of a dedicated `flush_all` topic.
- **Verify at:** T
- **Evidence:** —

---

## M6 — Integration and release

Gate (PLAN §9): all previous gates pass on real target; measured scan timing, heap/stack usage, firmware size, known limitations and reproducible test steps recorded. Host tests alone are not hardware validation.

### M6.1 Integration test plan and reproducible procedures
- **Status:** Pending
- **Depends:** M5.7
- **Acceptance:** a written test plan (in-repo) listing each test, setup, steps, pass/fail criteria and where results are recorded; steps are executable by a person with the board and a broker.
- **Verify at:** R
- **Evidence:** —

### M6.2 Power-cycle and interrupted-write tests
- **Status:** Pending
- **Depends:** M6.1
- **Acceptance:** repeated power cycles, including power removal during configuration writes, leave either the old or the new valid configuration, or (if neither is readable) the safe empty configuration with management access; observed results recorded; V-005 power-loss question answered from evidence.
- **Verify at:** T
- **Evidence:** —

### M6.3 Broker/AP outage and repeated reconnect
- **Status:** Pending
- **Depends:** M6.1
- **Acceptance:** repeated broker and AP outages; sampling and outputs continue; reconnect flush correct; heap does not grow; no stale data replay (T).
- **Verify at:** T
- **Evidence:** —

### M6.4 Extreme parameters and malformed input
- **Status:** Pending
- **Depends:** M6.1
- **Acceptance:** maximum filter sizes (N=255, M=65535), N=M=1, malformed/oversize MQTT payloads, malformed commands and JSON behave as specified; scan overruns measured under load (T).
- **Verify at:** T
- **Evidence:** —

### M6.5 Sustained operation, log volume and secret audit
- **Status:** Pending
- **Depends:** M6.1
- **Acceptance:** a long run (duration recorded, not assumed) with heap/stack monitoring; log volume measured and event-oriented; full captured logs from commissioning through remote management contain no secrets.
- **Verify at:** T
- **Evidence:** —

### M6.6 Release measurements
- **Status:** Pending
- **Depends:** M6.2–M6.5
- **Acceptance:** scan timing, heap, stack high-water marks and firmware size recorded with the method and conditions used; only measured values stated.
- **Verify at:** T
- **Evidence:** —

### M6.7 Release documentation
- **Status:** Pending
- **Depends:** M6.6
- **Acceptance:** `README.md`/docs cover commissioning, JSON schema with examples, MQTT topic contract, command syntax, electrical limits (3.3 V logic, ADC range, strapping pins, startup states), recovery procedures, known limitations and the retained-output behavior; each example validated against the implementation.
- **Verify at:** T
- **Evidence:** —

### M6.8 Final gate review
- **Status:** Pending
- **Depends:** M6.1–M6.7
- **Acceptance:** all gates M0–M6 re-checked on the real target with recorded evidence; remaining deviations and limitations listed; every task is `Verified` or has a stated reason.
- **Verify at:** T
- **Evidence:** —
