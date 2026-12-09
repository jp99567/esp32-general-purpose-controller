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
- **Decisions:** OQ-012 (resolved 2026-11-29), P-001, C-047 (formerly P-025); candidate table in PLAN §2.1 (confirmed on the board by M0.8)
- **Acceptance:**
  - Printed label (`D2`, `D34`, `VP`, `RX0`, …) → native GPIO number lookup; unknown labels rejected; power/EN pins are not configurable. — **Met** (`board::lookup`; host tests `test_every_supported_label_resolves_to_native_gpio`, `test_unknown_and_invalid_labels_rejected`, `test_power_ground_and_en_are_not_configurable`).
  - Per-pin capabilities: digital input, digital output, PWM-capable, ADC1 channel (GPIO36 ch0, 39 ch3, 32 ch4, 33 ch5, 34 ch6, 35 ch7 — re-checked against `soc/adc_channel.h`, V-017), input-only flag (34/35/36/39), no-internal-pull flag, boot-strap flag (0, 2, 5, 12, 15), console reservation (GPIO1/3). — **Met** (`board::Pin` flags plus `check_function` / `check_pull`; boot-strap flags follow PLAN and the ESP32 datasheet, they cannot be checked against the SDK, V-017; GPIO0 is not on the header).
  - Host tests pass, including: each label in the candidate table resolves; GPIO34 rejects output and pull; GPIO1/3 reserved; ADC2 pins rejected for ADC. — **Met** (22 tests, see evidence).
  - Board data lives separately from core logic. — **Met** (`components/board/`, no dependency on any other project code; no core logic exists yet).
- **Verify at:** H (physical label check is M0.8)
- **Files created (for the user to commit):** `components/board/CMakeLists.txt`, `components/board/include/board.hpp`, `components/board/board_sdk_check.cpp`, `host_test/test_board.cpp`. **Modified:** `host_test/CMakeLists.txt`.
- **Follow-up (2026-11-29, user decision C-042):** the boot-strap pins `D2`, `D5`, `D12`, `D15` will be reserved for all functions (this task left them configurable, flagged only) and `D4` is confirmed as allowed; the change was made in M0.10 (Verified 2026-11-29, level H). The evidence below describes the M0.5 code as implemented and verified before that change (22 tests); the current state is 26 tests.
- **Evidence (2026-11-29, evidence level H; nothing flashed, no GPIO initialized or driven, no hardware access):**
  - Design: header-only, constexpr, platform-independent C++20 (`board.hpp`, no ESP-IDF headers). Native numbers are stored as plain `int8_t` equal to the `gpio_num_t` / `adc_channel_t` enumerator values. `board_sdk_check.cpp` (target build only, contains no code) `static_assert`s the table against the installed SoC headers. Public interface and decisions: C-047 (formerly P-025).
  - SDK facts verified from the installed v6.1.1 tree and docs: V-017.
  - `host_test/run.sh` (activated shell) → exit 0; ctest "100% tests passed, 0 tests failed out of 2" (`test_smoke`, `test_board`); `./host_test/build/test_board` → "22 Tests 0 Failures 0 Ignored OK". Built with `-Wall -Wextra -Werror -std=c++20`.
  - Test sensitivity (mutation check on copies in `/tmp`, repository untouched): 8 deliberate data/logic mutations of the host-tested header (wrong ADC channel, missing no-pull flag, ADC2 flag removed, spurious strap flag, console flag removed, wrong GPIO number, EN removed from the non-configurable list, prefix-matching lookup) each made `test_board` fail (exit codes 1–3).
  - `idf.py build` (activated shell) → exit 0, no warnings (`-Werror`); `board_sdk_check.cpp.obj` compiled; `wroom_io_controller.bin` 0x2f540 bytes, unchanged (the check emits no code). Observation: with an existing `build/` directory the new component was **not** compiled until `idf.py reconfigure` was run (CMake did not re-scan `components/`); after `idf.py reconfigure` it was part of the build. A clean `set-target` build was not re-run in this task (it was re-run later, in the M0.9 review on 2026-11-29: the component compiled).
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
- **Decisions:** PLAN §2.1 candidate table; D-003; P-001, C-047 (formerly P-025), OQ-020 (resolved by C-042), OQ-021 (resolved)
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
  - Not covered by this task: electrical behavior of any pin, the boot-strap flags (taken from PLAN and the datasheet, V-017), OQ-020 (GPIO4; resolved later by the user, C-042), and the exact module suffix.

### M0.9 M0 documentation and gate review
- **Status:** Verified (2026-11-29; evidence level **H** for build and host tests from a clean checkout; the fresh flash, boot-log, `esp> ` prompt and `help` checks are **waived by the user** (explicit waiver, 2026-11-29), so no target evidence is claimed for M0.9 itself; the M0.7 hardware evidence keeps its original attribution)
- **Depends:** M0.1–M0.8 (all Verified) and M0.10 (Verified 2026-11-29, level H)
- **Decisions:** OQ-022 (resolved by P-026 (6)), OQ-019 (open observation, unchanged), DECISIONS §6 (PLAN iteration 8 baseline confirmed by the user, 2026-11-29; repository copy still reads iteration 7)
- **Acceptance:** `README.md` build/flash/monitor/test instructions verified end-to-end from a clean checkout; all M0 gate items shown with evidence; open questions for M1 listed.
  - Build instructions from a clean checkout of commit `6cdced08f53b06319440fbfcd628527492aad4e0` — **Met at level H** (evidence below).
  - Host-test instructions from a clean checkout of the same commit — **Met at level H** (evidence below), including all 26 `test_board` tests.
  - Flash and monitor instructions (`idf.py -p <PORT> flash`, `idf.py -p <PORT> monitor`) — **Waived by the user** (2026-11-29: "I waive the fresh flash, boot, and UART console checks for M0.9 and accept proceeding without them"). **Not executed.** The README steps keep only their earlier evidence levels (M0.7 build/flash/monitor, attributed to the M0.7 working-tree build, not to commit `6cdced08`).
  - All M0 gate items shown with evidence — see the gate list below; the flash/boot/console gate items rest on the earlier M0.7 hardware evidence and the user's waiver for the fresh checks.
  - Open questions for M1 listed — **Met** (list below).
- **Verify at:** T (planned); **closed at H with an explicit user waiver of the target checks** (2026-11-29).
- **Evidence (clean checkout, 2026-11-29, level H; commit `6cdced08f53b06319440fbfcd628527492aad4e0` ("decided"), HEAD, clean working tree; clone under `/tmp/m09_final/repo`; nothing flashed, nothing installed):**
  - Toolchain: `idf.py --version` → `ESP-IDF v6.1.1` in the activated shell (activation exit 0).
  - Prerequisite check, README order: `host_test/run.sh` before any `idf.py` step → exit 1, "cJSON sources not found … run `idf.py reconfigure` in the repository root first" (as documented).
  - `idf.py set-target esp32` → exit 0; CMake processed 5 dependencies (cjson 1.7.19~2, json_generator 2.1.0, mqtt 1.1.0, network_provisioning 1.4.0, idf 6.1.1); `managed_components/` created.
  - `idf.py build` → exit 0; 1208 build steps; **0 lines containing `warning:`**; `board_sdk_check.cpp` compiled.
  - Firmware size: `wroom_io_controller.bin` **0x2f540 bytes (193,856 bytes)**, 91 % of the 2 MiB factory partition free (0x1d0ac0 bytes); bootloader 0x6530 bytes (10 % free in its region).
  - Build configuration (generated `sdkconfig`): `CONFIG_IDF_TARGET="esp32"`, `CONFIG_ESPTOOLPY_FLASHSIZE="4MB"`, `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"`, C++ exceptions and RTTI not set, `CONFIG_ESP32_REV_MIN_0=y`, `CONFIG_FREERTOS_HZ=100`, `CONFIG_ESP_CONSOLE_UART_NUM=0`, `CONFIG_ESP_CONSOLE_UART_BAUDRATE=115200`. `main.cpp` compiled with `-std=gnu++26 -fno-exceptions -Og -Wall -Werror` (`-fno-rtti` via the toolchain flag files, V-011).
  - Partition table: `nvs 0x9000 64K`, `phy_init 0x19000 4K`, `factory 0x20000 2M`.
  - Host tests, README command `host_test/run.sh` → exit 0; ctest "100% tests passed, 0 tests failed out of 2"; `test_board` → "**26 Tests 0 Failures 0 Ignored OK**" (all 26 tests registered in `main()`); `test_smoke` → "3 Tests 0 Failures 0 Ignored".
  - Demo-failure variant `host_test/run.sh -DHOST_TEST_DEMO_FAIL=ON` → exit 8, "67% tests passed, 1 tests failed out of 3"; back to `-DHOST_TEST_DEMO_FAIL=OFF` → exit 0.
  - Tracked files in the clone: 21; the clone's working tree after the build contains only ignored generated output.
  - Not done in this check: no flash, no boot log, no `esp> ` prompt, no `help` command (user waiver above); no `idf.py monitor`; no erase.
  - **PLAN baseline:** the user confirmed iteration 8 as the approved baseline, stated that §2.2, §2.3 and the M1 gate in §9 are unchanged from iteration 7, and that §5 follows the confirmed decisions in DECISIONS.md. `PLAN.md` in the repository (blob of commit `6cdced08`) is byte-identical to its first-commit copy and still reads "iteration 7". The iteration-8 text itself was not available to the agent, so this confirmation rests on the user's statement, not on a file comparison. PLAN.md is untouched.
- **M0 gate (PLAN §9):**
  - Reproducible build — **Met at H** as a repeatable successful build from a clean checkout with the pinned lockfile, same configuration and size, 0 warnings (P-026 (6)); byte-identical images are not required.
  - Flash — **T for the M0.7 build** (2026-11-28 agent flash with verified hashes; 2026-11-29 user flash verified). Not repeated for commit `6cdced08` (user waiver).
  - Boot log and native console responds — **T for the M0.7 build** (agent capture 2026-11-28; user `idf.py monitor` session 2026-11-29). Not repeated for commit `6cdced08` (user waiver).
  - Board mapping tests pass — **H** (26 tests in the clean checkout); physical labels confirmed on the board by the user (M0.8, T, user-reported).
- **Attribution rule:** the M0.7 hardware evidence (flash, boot log, console, reset cycles, OQ-019 observation) belongs to the M0.7 working-tree build (`main/main.cpp` as in commit `b88ddf9`). It is not evidence for commit `6cdced08`.
- **Documentation gaps:** the fixes made in the 2026-11-29 review are recorded earlier in this file. Cosmetic items accepted unchanged under P-026 (7): P-021 cross-reference wording, the stale "not yet inspected" wording in V-001/V-003/V-009, the README sentence in the configuration section, commit-message naming, and `AGENTS.md` §3 wording.
- **Open questions carried into M1:** OQ-025 (M1.6 target verification), OQ-019 (open observation), OQ-023 (c)–(e) and OQ-024 (PWM capacity limits to verify in M2.1; decided provisionally under P-026). The PLAN iteration is confirmed as 8 by the user; the repository copy is not updated (agents may not edit PLAN.md).
- **Evidence:** the clean-checkout evidence above (level H) and the M0.7 hardware evidence (level T, attributed to its original build).

---

## M1 — Configuration and pure logic

Gate (PLAN §9): even N normalized (254→255), 256/0/negative rejected; M=65535 works without overflow, M=0/65536 rejected; N=M=1 works; independent channels and exact block boundaries; strict threshold equality does not publish; debounce rejects unstable sequences; invalid config leaves prior stored config intact.

### M1.1 ADC block filter (median then average)
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; no hardware involved)
- **Depends:** M0.4
- **Decisions:** C-001, C-002, C-003, C-006, C-038, P-002 (unaffected, M2.4), P-027 (design)
- **Acceptance (host tests):**
  - Median block of N raw samples followed by average of M medians; a result consumes exactly N×M samples; non-overlapping; no sliding windows. — **Met** (`test_result_exactly_on_sample_n_times_m_across_successive_cycles`, `test_blocks_are_non_overlapping_and_do_not_leak_into_each_other`; the independent reference model in `test_independent_instances_with_different_n_and_m` uses `std::sort` and 64-bit sums, not the implementation's code).
  - Result produced exactly at block boundaries (not before, not after); partial blocks are never reported; initial result 0. — **Met** (`test_initial_result_is_zero_and_partial_input_never_reports`; `add_sample` returns true only on sample N×M of each cycle, checked for every sample of 3,000-sample streams; `latest()` is unchanged by partial blocks and partial groups).
  - N=M=1 valid; M=65535 with maximum 12-bit samples (4095) produces no overflow (sum ≤ 268365825 in `uint32_t`); average truncates toward zero. — **Met** (`test_n_equals_m_equals_1_reports_every_sample`, `test_m_65535_at_raw_4095_does_not_overflow` with N=1 and N=3 (196,605 samples), `test_m_65535_with_mixed_values_matches_the_reference`, `test_average_truncates_toward_zero` including 12284/3 → 4094).
  - Two or more channels with different N/M run independently. — **Met** (`test_independent_instances_with_different_n_and_m`: five instances (3/2, 5/1, 1/4, 3/2 on different data, 255/1) fed round-robin; after every round each instance's `latest()` equals its own reference).
  - Preallocated buffers only; no allocation after construction/initialization. — **Met** (`static_assert` that `BlockFilter` is trivially copyable and trivially destructible, so it owns no heap; `test_sample_ingestion_allocates_nothing` counts global `operator new` calls over 200,000 samples: zero; the 255-sample `uint16_t` buffer is a member of the object).
  - Filters are driven by sample and block counts only (no time, tick or scan-interval input): a result consumes exactly N×M samples regardless of T (C-038). — **Met** (structural: the interface `add_sample(uint16_t)` / `latest()` has no time parameter and the component includes no ESP-IDF or time header).
- **Verify at:** H
- **Interface (`components/block_filter/include/block_filter.hpp`, namespace `block_filter`):** `class BlockFilter` with `BlockFilter(uint8_t median_length, uint16_t average_length)`, `bool add_sample(uint16_t raw)` (true exactly on sample N×M of each cycle; the new value is then in `latest()`), `uint16_t latest() const` (0 until the first result; reads no partial state and changes nothing), and `kMaxMedianLength = 255`. Preconditions, established by M1.2 and **not checked** here: N odd 1…255, M 1…65535, raw samples valid 12-bit values. Internals: `uint16_t samples_[255]`, `uint32_t sum_`, `uint16_t` group counter, `uint8_t` block counter; the block median is taken in place with `std::nth_element` at the end of each block. `sizeof(BlockFilter)` is 524 bytes on the host (510-byte buffer plus 14 bytes of state and padding; the target layout is the same by member types, not measured).
- **Files created (for the user to commit):** `components/block_filter/CMakeLists.txt`, `components/block_filter/include/block_filter.hpp`, `components/block_filter/block_filter.cpp`, `host_test/test_block_filter.cpp`. **Modified:** `host_test/CMakeLists.txt` (adds `test_block_filter`, compiled together with the component's own `block_filter.cpp`), `TASKS.md`, `DECISIONS.md`, `README.md`.
- **Evidence (2026-11-29, evidence level H; working tree clean at the start; nothing flashed, no hardware access):**
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 3"; `test_block_filter` → "11 Tests 0 Failures 0 Ignored OK"; `test_board` → 26 tests and `test_smoke` → 3 tests, still passing. Built with `-Wall -Wextra -Werror -std=c++20`.
  - Test sensitivity (12 mutations of a `/tmp` copy of the implementation, repository untouched; each made `test_block_filter` fail, exit codes 1–8): average rounded to nearest; 16-bit sum; group counter not reset; sum not reset; result reported after every block; partial group reported; minimum instead of median; median index off by one; block completes one sample early; sum shared between instances (static); buffer size 254; one heap allocation per sample. The unmutated copy passed all 11.
  - Target: `idf.py reconfigure` (needed once for the new component directory) and `idf.py build` → exit 0, 0 lines containing `warning:`; `block_filter.cpp.obj` compiled with `-std=gnu++26 -fno-exceptions -Og -Wall -Werror`; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: the application does not reference the filter yet, so it is compiled into the component library but not linked).
  - Same implementation in both builds: the host compile database (`host_test/build/compile_commands.json`) and the target compile database (`build/compile_commands.json`) each contain exactly one entry for `block_filter.cpp`, and both resolve to `components/block_filter/block_filter.cpp`. There is no second copy or fork of the algorithm.
  - Not done / not claimed: no hardware test; the filter is not yet fed by the ADC (M2.4/M2.5); stack/heap use and run time on the target are not measured (M2.8); parameter validation and even-N normalization are M1.2.
### M1.2 Filter parameter validation and normalization
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; no hardware involved)
- **Depends:** M0.4
- **Decisions:** C-002, C-003, C-004, C-040, C-048, P-028 (design)
- **Acceptance (host tests):**
  - N: 254→255 (even increased by one), 1 stays 1, 255 stays 255; 0, negative, 256 and larger values (including values that would wrap if narrowed) rejected **before** narrowing. — **Met** (`test_median_length_accepts_both_ends_of_the_range`, `test_even_median_length_is_increased_by_one_after_the_range_check` (254→255, 2→3, 4→5, every N in 1…255 gives an odd result equal to N or N+1), `test_median_length_rejects_zero_negative_and_out_of_range`, `test_median_length_rejects_values_that_would_wrap_into_the_valid_range` (257, 511, 513, 25,601, −255, −1, 65537, 2^32+1, 2^32+255, 2^40+3, `int32`/`int64` extremes), `test_median_length_accepts_exactly_1_to_255_over_a_wide_sweep` (−70,000…70,000: accepted exactly for 1…255); plus `static_assert`s in the test file).
  - M: 1 and 65535 accepted; 0, negative, 65536 and larger rejected. — **Met** (`test_average_length_*`: 1, 2, 65534, 65535 accepted; 0, −1, −65535, −65536, 65536, 65537, 131071…131073 rejected; wrap cases 65537, 131073, −65535, 2^32+1, 2^32+65535, 2^40+7 and the `int` extremes rejected; sweep −140,000…140,000 accepted exactly for 1…65535).
  - H: nonnegative integer; negative rejected; default 0; maximum 2,147,483,646 (`INT_MAX − 1`, C-048): 2,147,483,646 accepted, 2,147,483,647 and larger rejected. — **Met** (`test_threshold_accepts_both_ends_and_has_default_zero`: 0, 1, 4095, 2,147,483,645, 2,147,483,646 accepted, `kDefaultThreshold == 0`, `kMaxThreshold == INT_MAX − 1`; `test_threshold_rejects_negative_and_larger_inputs`: −1, −2, −2,147,483,647, −2,147,483,648, 2,147,483,647 (the value cJSON saturates to), 2,147,483,648, 4,294,967,295 rejected; 2^32, 2^32+1, 2^40+5 (would wrap to 0, 1, 5 in 32 bits) rejected).
  - These checks operate on integers that are already converted; the JSON number → integer step (`cJSON_IsNumber()` check, `valueint` read, then these range checks; C-040) belongs to M1.5. Every field range must lie strictly inside (`INT_MIN`, `INT_MAX`) so that cJSON's saturated values fail the range check; the upper bounds for H and `debounce_scans` are fixed by C-048. — **Met** (no cJSON code in this task; the 2,147,483,647 rejection above is the saturated-value case).
  - Validated values construct the existing filter. — **Met** (`test_validated_lengths_construct_the_existing_filter`: N=4→5, M=2 gives the result exactly on sample 10, value 3; `test_validated_extremes_construct_the_existing_filter`: N=254→255, M=1 reports exactly on sample 255 (not 254), and N=1, M=65535 at raw 4095 reports once with 4095; `static_assert`s on the exact return types `uint8_t` / `uint16_t` and `std::is_constructible_v<BlockFilter, uint8_t, uint16_t>`).
- **Verify at:** H
- **API (`components/block_filter/include/block_filter.hpp`, namespace `block_filter`; header-only `constexpr`, platform-independent C++20):** inputs are `int64_t` and are range-checked **before** any narrowing; `std::nullopt` means rejected (nothing is clamped or rounded). `std::optional<uint8_t> normalize_median_length(int64_t n)` (1…255; even values +1 after the range check; the result is odd and 1…255), `std::optional<uint16_t> validate_average_length(int64_t m)` (1…65535), `std::optional<uint32_t> validate_threshold(int64_t h)` (0…2,147,483,646); constants `kMaxMedianLength = 255`, `kMaxAverageLength = 65535`, `kMaxThreshold = 2147483646` (with `static_assert(kMaxThreshold == INT_MAX − 1)`), `kDefaultThreshold = 0` (applied by the caller when the field is absent). The returned `uint8_t` / `uint16_t` are exactly the `BlockFilter` constructor's parameter types. M1.5 passes the `int` read from `valueint` directly (it widens implicitly) and reports a field-specific error on `nullopt`.
- **Files created (for the user to commit):** `host_test/test_filter_params.cpp`. **Modified:** `components/block_filter/include/block_filter.hpp` (adds the API; the filter class and `block_filter.cpp` are unchanged), `host_test/CMakeLists.txt` (adds `test_filter_params`, compiled with the component's own `block_filter.cpp`), `TASKS.md`, `DECISIONS.md`, `README.md`.
- **Evidence (2026-11-29, evidence level H; working tree clean at the start; nothing flashed, no hardware access):**
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 4"; `test_filter_params` → "13 Tests 0 Failures 0 Ignored OK"; `test_block_filter` 11, `test_board` 26 and `test_smoke` 3 tests still pass (the filter algorithm is untouched: `block_filter.cpp` is not modified). Built with `-Wall -Wextra -Werror -std=c++20`.
  - Test sensitivity (13 mutations of a `/tmp` copy of the header, repository untouched; each was detected): N narrowed before the check; even N not incremented; odd N incremented too; N clamped to 255; N=0 accepted; N upper limit 256; M=0 accepted; M upper limit 65536; M narrowed before the check; negative H accepted; H limit `INT_MAX`; H narrowed before the check; default threshold 1. Seven were caught at compile time by the `static_assert`s in the test file and six by the runtime tests (exit codes 1–3). The unmutated copy passed all 13.
  - Target: `idf.py build` (activated shell, existing build directory) → exit 0, 0 lines containing `warning:`; `block_filter.cpp.obj` recompiled with the new header under `-std=gnu++26 -fno-exceptions -Og -Wall -Werror`; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: the application does not reference the filter yet). The host and target compile databases both resolve to `components/block_filter/block_filter.cpp`.
  - Not done / not claimed: no cJSON parsing, no `debounce_scans` or other field validation (M1.5), no publication-threshold behavior (M1.3); no hardware test.
### M1.3 Publication threshold and baseline tracking
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; no hardware involved)
- **Depends:** M1.1
- **Decisions:** C-004, C-006, P-029 (design)
- **Acceptance (host tests):**
  - Publish only when `abs(new − last_published) > H`; equality does not publish; H=0 publishes any change; widened arithmetic for the difference. — **Met** (`test_h_zero_publishes_any_change_and_nothing_else`, `test_increases_decreases_and_equality_with_h` (H=5: difference 5 not published, 6 published, for increases and decreases), `test_difference_is_widened_so_large_decreases_and_extremes_are_correct` (baseline 4095 → 0 with H=4094 publishes and with H=4095 does not; baseline 65535 → 0 and 0 → 65535 with H=65534/65535; H=2,147,483,646 and H=UINT32_MAX never publish a 16-bit result); the difference is computed in `int64_t`).
  - Baseline is advanced only on a successfully accepted publication (not on enqueue failure); flush bypasses the threshold and updates the baseline for accepted publications. — **Met** (`test_checking_never_changes_the_baseline`, `test_baseline_moves_only_when_the_caller_reports_acceptance`, `test_failed_publication_leaves_the_baseline_and_a_retry_still_publishes`: baseline 10, result 50 recommended, enqueue fails (nothing reported), baseline stays 10, the retry is still recommended and the next result 52 is compared with 10, not with the failed 50; accepted 52 then moves the baseline; the flush tests below).
  - Flush returns the latest completed result (0 if none) and does not reset filters. — **Met** (`test_flush_before_the_first_result_publishes_the_initial_zero_and_bypasses_the_threshold`: `latest()` is 0, H=2,147,483,646 would block it, the flush path bypasses the threshold and an accepted flush leaves the baseline 0; `test_flush_during_a_partial_block_uses_latest_and_leaves_the_filter_intact`: N=3, M=1 stream, flush after two samples of the second block uses `latest()` = 20 (not a partial value), bypasses H=1000, moves the baseline to 20, and the filter then completes the block with 7, identical to an untouched twin filter after every sample).
  - Baseline initialized to 0; one baseline per channel. — **Met** (`test_baseline_starts_at_zero`, `test_channels_keep_independent_baselines`).
- **Verify at:** H
- **Interface (`components/block_filter/include/publication.hpp`, `publication.cpp`, namespace `block_filter`; platform-independent C++20, no MQTT, no time, no allocation; trivially copyable):** `class PublicationTracker` with `explicit PublicationTracker(uint32_t threshold)` (H from `validate_threshold()`), `bool should_publish(uint16_t new_value) const` (true iff `abs(new_value − baseline) > H`, computed in `int64_t`; never changes the baseline), `void accepted(uint16_t value)` (the caller reports that the publication of `value` was accepted for delivery; only this moves the baseline), `uint16_t baseline() const` (starts at 0). A **flush** is the caller taking `BlockFilter::latest()`, not calling `should_publish()`, and reporting `accepted(latest)` after a successful enqueue; the tracker never reads or changes the filter, so partial blocks are untouched. One instance per ADC channel. The existing filter and the parameter validation are unchanged. MQTT integration (retained publish, connection generations, flush after reconnect) is M4.
- **Files created (for the user to commit):** `components/block_filter/include/publication.hpp`, `components/block_filter/publication.cpp`, `host_test/test_publication.cpp`. **Modified:** `components/block_filter/CMakeLists.txt` (adds `publication.cpp`), `host_test/CMakeLists.txt` (adds `test_publication`), `TASKS.md`, `DECISIONS.md`, `README.md`.
- **Evidence (2026-11-29, evidence level H; working tree clean at the start; nothing flashed, no hardware access):**
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 5"; `test_publication` → "10 Tests 0 Failures 0 Ignored OK"; `test_smoke` 3, `test_board` 26, `test_block_filter` 11 and `test_filter_params` 13 still pass. Built with `-Wall -Wextra -Werror -std=c++20`. (The first run had one failure, caused by a wrong expectation in my own test — a difference of 4 against H=5 — corrected in the test, the implementation was not changed.)
  - Test sensitivity (9 mutations of a `/tmp` copy of the implementation/header, repository untouched; each made `test_publication` fail, exit codes 1–9): `>=` instead of `>`; 16-bit wrap in the difference; no absolute value (decreases lost); baseline moved by the check; `accepted()` ignored; `accepted()` storing a wrong value; initial baseline 1; threshold ignored; threshold narrowed to 16 bits. The unmutated copy passed all 10.
  - Target: `idf.py build` (activated shell) → exit 0, 0 lines containing `warning:`; `publication.cpp.obj` and `block_filter.cpp.obj` compiled with `-std=gnu++26 -fno-exceptions -Og -Wall -Werror`; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: not referenced by the application yet). The host and target compile databases resolve `publication.cpp` and `block_filter.cpp` to the same files under `components/block_filter/`.
  - Not done / not claimed: no MQTT, no retained publication, no connection-generation handling (M4); no hardware test. One consequence recorded for M4: because the baseline starts at 0, a first result of 0 is not recommended by the threshold check; the automatic flush after (re)connection (M4.4) is what publishes the initial value.
### M1.4 Digital input debounce
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; no hardware involved)
- **Depends:** M0.4
- **Decisions:** C-007, C-044, C-048, P-030 (design)
- **Acceptance (host tests):**
  - Count of 1 accepts immediately; count K accepts a new state only after K consecutive scans of the same candidate; any differing raw value resets the candidate count; unstable sequences never change the state. — **Met** (`test_count_of_one_accepts_immediately`, `test_count_k_accepts_only_after_k_consecutive_scans` (K=3, both directions), `test_a_differing_raw_value_restarts_the_count` (1,1,0,1,1,1 changes at scan 6, not 3), `test_unstable_sequences_never_change_the_state` (1,1,0 repeated 1,000 times from state 0; short zero runs from state 1), `test_matches_the_reference_model_on_pseudo_random_scans` (K=1…5, three run-length profiles, 20,000 scans each, compared with an independent run-length reference model)).
  - Initial reported state 0 until a state is established; counters saturate (no overflow); a debounce count of 2,147,483,646 (maximum, C-048) is supported and tested at its boundary. — **Met** (`test_initial_state_is_zero_and_raw_zero_never_reports`; the candidate counter never exceeds the required count (it is incremented only below it and cleared on acceptance or when the raw value equals the reported state); `test_maximum_count_boundary`: K=2,147,483,646, K−1 scans change nothing, the K-th changes the state, the counter restarts cleanly; `test_scan_count_validation`: 0, −1 and `INT_MIN` rejected; 1, 3 and 2,147,483,646 accepted; 2,147,483,647 (cJSON saturation), 2,147,483,648, 2^32 and 2^32+1 (wrap cases) and `INT64_MAX` rejected).
  - Flush returns current debounced state. — **Met** (`test_flush_reports_the_current_debounced_state_without_changing_it`: `state()` is a const read, shows 0 while a candidate is pending and does not disturb the count).
- **Verify at:** H
- **Interface (`components/debounce/include/debounce.hpp`, `debounce.cpp`, namespace `debounce`; platform-independent C++20, no allocation, no time input; trivially copyable):** `constexpr std::optional<uint32_t> validate_debounce_scans(int64_t)` (1…`kMaxScans` = 2,147,483,646; range-checked before narrowing); `class Debounce` with `explicit Debounce(uint32_t required_scans)`, `bool update(bool raw)` (feed one scan; true when the reported state changed on this scan) and `bool state() const` (current debounced state, also what a flush reports). Behavior: a raw value equal to the reported state clears the candidate count; a differing raw value increments it (saturating at the required count) and the state flips when it reaches the required count. The reported state starts at 0.
- **Files created (for the user to commit):** `components/debounce/CMakeLists.txt`, `components/debounce/include/debounce.hpp`, `components/debounce/debounce.cpp`, `host_test/test_debounce.cpp`. **Modified:** `host_test/CMakeLists.txt` (adds `test_debounce`, compiled with `-O2` so the 2.1×10^9-scan boundary test takes about 1.6 s), `TASKS.md`, `DECISIONS.md`, `README.md`.
- **Evidence (2026-11-29, evidence level H; working tree clean at the start; nothing flashed, no hardware access):**
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 6"; `test_debounce` → "10 Tests 0 Failures 0 Ignored OK"; `test_smoke` 3, `test_board` 26, `test_block_filter` 11, `test_filter_params` 13 and `test_publication` 10 still pass. Built with `-Wall -Wextra -Werror -std=c++20` (`test_debounce` with `-O2`).
  - Test sensitivity (9 behavior mutations of a `/tmp` copy, repository untouched; each made `test_debounce` fail): count not cleared when raw equals the state; count not cleared after acceptance; acceptance needs K+1 scans; acceptance after K−1 scans; 16-bit counter; initial state 1; validator allows 0; validator allows `INT_MAX`; validator narrows before the check. A tenth mutation (an unused method added to `state()`) changes no behavior and is not counted. The unmutated copy passed all 10.
  - Target: `idf.py build` (activated shell) → exit 0, 0 lines containing `warning:`; `debounce.cpp.obj` compiled with `-std=gnu++26 -fno-exceptions -Og -Wall -Werror`; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: not referenced by the application yet); host and target compile the same file `components/debounce/debounce.cpp`.
  - Not done / not claimed: no GPIO reading and no scan task (M2.2/M2.5); the pull setting is a configuration matter (M1.5); no hardware test. The reported state does not change while raw equals it, so "state established" has no separate flag: with raw 0 the reported 0 is simply unchanged.
### M1.5 Configuration schema: parse, validate, normalize
- **Status:** Verified (2026-11-29; evidence level H — host-tested and target-built; no hardware involved)
- **Schema follow-up:** the original M1.5 evidence below was gathered with per-pin PWM fields. C-049 and the 2026-11-30 M2.1 follow-up supersede that schema; the current acceptance and host tests use the optional shared top-level `pwm` object.
- **Depends:** M0.3, M0.5, M0.10, M1.2
- **Decisions:** C-024, C-028, C-038, C-039, C-040, C-041, C-042, C-044, C-045, C-046, C-047, C-048, P-026 (items 1–5, decided under the user's delegation)
- **Acceptance (host tests):**
  - Accepts the user-approved schema example documented in `README.md` (shared top-level PWM settings and per-pin names/duties). The empty pin map is valid. The built-in empty configuration uses a 10 ms scan interval. A submitted configuration must contain `version` (= 1), `scan_interval_ms` and `pins` (C-046).
  - `scan_interval_ms` (C-038, C-040): checked with `cJSON_IsNumber()`, read through `valueint`, range-checked, then a positive value is rounded **up** to the next 10 ms with exact multiples kept (7→10, 10→10, 15→20, 11→20, 20→20); fractional input is truncated by cJSON first (10.5 reads as 10 and stays 10; 0.9 reads as 0 and is rejected). Zero, negative, non-numbers and out-of-range values are rejected, including huge literals that saturate (`1e999`, `1e10`) and values equal to `INT_MAX`/`INT_MIN`. The rounding is computed in 64-bit. The largest accepted value is 2,147,483,640 ms (P-026 (4)): 2,147,483,640 is accepted and 2,147,483,641 … 2,147,483,646 are rejected, so rounding never leaves the `int` range. The effective (rounded) value is what the normalized JSON stores. Ticks are `ms / 10` (no multiplication, so no overflow), a separate tested step; the build-time `CONFIG_FREERTOS_HZ == 100` check belongs to M2.5.
  - Number handling (C-040): each numeric field is checked with `cJSON_IsNumber()` and anything else (string, boolean, null, object, array, missing) is an error; integers are read from `valueint` and then range-checked; fractions and exponents are accepted and truncated by cJSON (3.9→3, 1e2→100); consequences tested and documented: 0.9 rejected where the minimum is 1 (M, N, `debounce_scans`), 255.5 accepted as 255 for N, 65535.5 accepted as 65535 for M, −0.5 accepted as 0 for nonnegative fields, `"version": 1.9` accepted as 1 (confirmed, C-040); saturation covered: `1e999`, `1e10`, `-1e10` and values equal to `INT_MAX`/`INT_MIN` rejected for every integer field because each field's range lies strictly inside (`INT_MIN`, `INT_MAX`).
  - Structure (C-040): cJSON is used directly; the document must be complete with no trailing content (the cJSON option or check that achieves this is verified from the fetched header and tested with inputs such as `{}x`, `{} {}` and truncated text); duplicate keys in every object (top level, `pins`, each pin) and unknown fields are detected from the cJSON tree; fields not defined for a pin's function count as unknown (P-026 (2)); syntax errors rejected; the whole configuration is rejected on any error and the previous stored configuration is untouched.
  - Names (C-039): `[A-Za-z0-9_-]{1,32}`, case-sensitive; unique across all inputs and outputs; `availability`, `config`, `request`, `response` rejected, `Config` accepted; boundary lengths 0, 1, 32, 33 and non-ASCII, separator and wildcard characters tested.
  - Board rules through `components/board` (C-047, C-042, C-044), each with a specific error string: unknown label; non-configurable header position; console pins; **`D2`, `D5`, `D12`, `D15` rejected for every function with an error that names the pin and states that it is a reserved boot-strapping pin (replaces the former warning-only criterion)**; `D4` accepted for digital input, digital output and PWM and rejected for ADC (ADC2); output or PWM on an input-only pin; ADC on a non-ADC1 pin; pull-up or pull-down on a pin without internal pulls; shared pair achievability and 8-channel PWM limit (M2.1).
  - Required fields enforced per function (ADC: `median_length`, `average_length`; digital input: `debounce_scans`); `threshold` accepts 0…2,147,483,646 and `debounce_scans` 1…2,147,483,646 (C-048), with both boundaries and the first rejected value tested; defaults applied for `threshold` 0, `pull` none, digital-output `initial_value` 0, optional shared top-level PWM `frequency_hz` 1000 and `resolution_bits` 10 (independently), and PWM-pin `initial_value` 0 (C-045, C-046, C-049); digital output initial value 0 or 1; each PWM initial value is within `0…2^shared_resolution_bits−1`.
  - PWM shared settings range `frequency_hz` 1…40,000,000 and `resolution_bits` 1…20; the shared pair's LEDC achievability and 8-channel capacity are validated in M2.1. Legacy per-pin frequency/resolution fields are rejected as unknown.
  - Normalization: even N becomes N+1 (254→255); the normalized JSON is the compact serialization of the validated configuration (P-026 (1)) and contains the effective interval, the defaults and the normalized lengths, is deterministic (same input gives the same bytes) and idempotent (normalizing the normalized output gives the same bytes); its size is checked against the 8,192-byte cap before it is returned.
  - Limits (C-041): input larger than 8,192 bytes is rejected before parsing and before allocating; exactly 8,192 bytes is accepted; a full valid pin map (all 19 eligible pins with maximum-length names; if peripheral limits make some 19-pin combinations invalid, the valid combination with the largest normalized text) normalizes to at most 8,192 bytes, shown by a test.
  - The parser calls cJSON only after the bounded-size check; no allocation proportional to untrusted size happens before that check.
- **Verify at:** H
- **Interface (`components/app_config/include/app_config.hpp`, `app_config.cpp`, namespace `app_config`; C++20, real cJSON, reuses `board`, `block_filter` and `debounce`):** `ParseResult parse(std::string_view json)` returns `{ok, error, config, normalized}`; the whole configuration is rejected on the first error (`config` empty, `normalized` empty, `error` a specific message such as `D2 is a reserved boot-strapping pin`, `D34 is input-only and does not support digital_output`, `D4 is an ADC2 pin; ADC2 is not supported`). `std::optional<std::string> serialize(const Configuration&)` writes compact deterministic JSON (shared PWM pair once, pins in board-table order, fixed key order and all defaults/effective values; nullopt above 8,192 bytes). `Configuration empty_configuration()` (10 ms, default 1,000 Hz/10-bit shared PWM, no pins). `Configuration` holds scan interval, shared `PwmSettings`, and `PinConfig pins[25]` indexed like `board::kPins`. `constexpr round_scan_interval_ms(int64_t)` and `scan_interval_ticks(uint32_t)` (= ms / 10, a separate step). `is_valid_name_syntax()` / `is_reserved_name()` (also used in M3.3). Constants `kMaxJsonBytes` 8192, `kMaxScanIntervalMs` 2,147,483,640, PWM static ranges 1…40,000,000 Hz and 1…20 bits. The parser checks the optional shared settings once before validating the pin map, then validates pins and the eight-channel count.
- **Files created (for the user to commit):** `components/app_config/CMakeLists.txt`, `components/app_config/include/app_config.hpp`, `components/app_config/app_config.cpp`, `host_test/test_config.cpp`. **Modified:** `host_test/CMakeLists.txt` (adds `test_config`, linked with the real cJSON source), `TASKS.md`, `DECISIONS.md`, `README.md`.
- **Evidence (2026-11-29, evidence level H; started from the M1.4 state; nothing flashed, no hardware access):**
  - cJSON API verified from the installed header and source (V-021): `cJSON_ParseWithLengthOpts(value, buffer_length, return_parse_end, require_null_terminated)` needs a NUL **inside** `buffer_length`, so the parser passes a NUL-terminated copy with length + 1 (after the size check); embedded NUL bytes are rejected separately.
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 7"; `test_config` → "16 Tests 0 Failures 0 Ignored OK"; `test_smoke` 3, `test_board` 26, `test_block_filter` 11, `test_filter_params` 13, `test_publication` 10 and `test_debounce` 10 still pass. Built with `-Wall -Wextra -Werror -std=c++20` (including `app_config.cpp`).
  - Acceptance mapping: PLAN §5 example accepted with exact expected normalized bytes, identical on a second parse, idempotent (`parse(normalized)` gives the same bytes) and independent of the input key order (`test_plan_example_…`); empty pin map and built-in empty configuration, 10 ms (`test_empty_pin_map_…`); required top-level fields, types, `version` 1 / 1.9 / 1.0 / 1e0 accepted and 0, 0.9, 2, strings, booleans rejected (`test_top_level_…`); `scan_interval_ms` 7→10, 10→10, 11→20, 15→20, 20→20, 10.5→10, 1e2→100, 2,147,483,631 and 2,147,483,640 → 2,147,483,640, and 0, −1, 0.9, −0.5, 2,147,483,641…2,147,483,647, 2,147,483,648, `1e999`, `1e10`, `-1e10`, `INT_MIN`, strings, booleans, null, arrays, objects rejected, `ticks = ms / 10` (`test_scan_interval_…`); N 254→255, 255.5→255, 1e2→101, 0.9/0/−1/256/257/65537/`1e999`/`1e10`/`-1e10`/`INT_MAX`/`INT_MIN`/string/boolean/null rejected, M 65535.5→65535, 3.9→3, 0.9/0/−1/65536/65537/131073/saturating values rejected, H −0.5→0, 1e2→100, 2,147,483,646 accepted, 2,147,483,647 and larger/saturating values rejected (`test_filter_numbers_…`); trailing content (`x`, ` {}`, a second document), truncated and empty input, non-object roots, trailing comma, NUL byte, surrounding whitespace accepted; duplicate keys at top level, in `pins` and in a pin; unknown fields at top level and in pins, and fields of other functions (`pull` on ADC, `threshold` on a digital input, `debounce_scans` on an output, `median_length` on PWM, `initial_value` on an input) (`test_structure_…`, `test_function_field`); names of 1 and 32 characters accepted, 0 and 33, space, `/`, `+`, `#`, `.`, `:`, `$`, UTF-8 bytes, `\u00e9` and `\n` escapes rejected, reserved `availability`/`config`/`request`/`response` rejected while `Config`, `Availability`, `requests` are accepted, uniqueness across inputs, outputs and ADC/PWM with case sensitivity (`test_names`); board rules with pin-specific messages: unknown labels, `3V3`/`VIN`/`GND`/`EN`, `RX0`/`TX0` for all four functions, `D2`/`D5`/`D12`/`D15` for all four functions naming the pin and the reserved boot-strapping reason, `D4` accepted for digital input, digital output and PWM and rejected for ADC (ADC2), `D13` ADC2, `D18` no ADC1, `D34`/`D35` input-only for output and PWM, pull up/down rejected on `D34`/`VN`, pull none accepted, invalid pull text (`test_board_rules_…`); required fields per function, defaults written out (threshold 0, pull none, output 0, PWM 1000 Hz / 10 bits / 0), `debounce_scans` 1, 2, 1.9, 2,147,483,646 accepted and 0, 0.9, −1, 2,147,483,647 and larger, `1e999`, `1e10`, strings rejected (`test_required_fields_and_defaults`); digital-output initial value 0/1 and fractions (`test_digital_output_initial_value`); PWM 1 Hz…40,000,000 Hz, 1…20 bits, initial value limits 1023/1024, 1/2, 1,048,575/1,048,576 (`test_pwm_ranges_…`); first error rejects the whole configuration with nothing returned (`test_whole_configuration_…`).
  - Limits: exactly 8,192 bytes accepted, 8,193 rejected, 8,193 bytes of garbage reports the size error (not a syntax error, so the parser never ran), and a 1 MiB input is rejected with no single allocation of 1 KiB or more (`test_size_limit_…`). A full valid map of all 19 eligible pins (6 ADC with maximum filter values and 13 PWM pins with maximum PWM values, 32-character names) normalizes to **2,615 bytes** (input 2,615 bytes; limit 8,192), is idempotent, and a 20th pin (`D2` or `RX0`) is rejected (`test_full_valid_pin_map_…`). The normalized-size guard is kept but unreachable with the 19-pin limit (the largest valid map measured 2,615 bytes), so its error path has no test.
  - Test sensitivity (24 mutations of a `/tmp` copy of the implementation, repository untouched; each was detected, 3 at compile time by the `static_assert`s in the test file and 21 by runtime tests): no size check; size check off by one; trailing content accepted; no `cJSON_IsNumber()` check; no duplicate-key check; no unknown-field check; no version check; interval rounding down; interval maximum +10; interval minimum 0; no board check; no pull check; short reserved-name list; `.` allowed in names; no duplicate-name check; N not normalized; wrong default PWM frequency; PWM initial limit off by one; debounce unchecked; pins serialized in reverse order; threshold dropped from the output; configuration not cleared on error; unsafe echo of input text in errors; no NUL check. The unmutated copy passed all 16.
  - Target: `idf.py reconfigure` (new component directory) and `idf.py build` (activated shell) → exit 0, 0 lines containing `warning:`; `app_config.cpp.obj` compiled with `-std=gnu++26 -fno-exceptions -Werror` against the managed cJSON; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: not referenced by the application yet); `dependencies.lock` unchanged. Host and target compile the same file `components/app_config/app_config.cpp`.
  - Observation (measured, V-021): cJSON accepts a UTF-8 byte-order mark and control characters (e.g. 0x01) before or after the document as whitespace. Following "use cJSON directly" these are not rejected; tabs, newlines and carriage returns are valid JSON whitespace anyway.
  - Not done / not claimed: PWM timer/channel conflicts and the LEDC achievability rule (M2.1; M1.5 enforces only the static ranges, P-026 (5)); NVS persistence and "previous stored configuration untouched" (M1.6: here the function returns a new result and never writes anything); MQTT `config/set` and `config/result` formatting and JSON escaping of error text (M5; error text only echoes syntactically valid names); the `CONFIG_FREERTOS_HZ == 100` build check (M2.5); no hardware test.

### M1.6 Configuration persistence in NVS with safe default
- **Status:** Verified (2026-11-29; host logic and target build at level H; target checks at level T: check 1 passed, and the OQ-025 capacity runs passed twice on the board in the always-on build; the user accepted those runs as the OQ-025 evidence on 2026-11-29, see the M1.7 entry). The opt-in stress variant was built but **never run on the board**; repeating it solely to verify the switch was waived by the user.
- **Depends:** M1.5
- **Decisions:** C-026, C-028, C-041, C-043 (OQ-016 policy), V-005, V-018, V-022, V-023, P-032 (design), OQ-025 (accepted by the user 2026-11-29 on the two on-device runs)
- **Acceptance:**
  - The normalized JSON is stored as one blob (`nvs_set_blob`) under an application key in the existing 64 KiB `nvs` partition, at most 8,192 bytes; it is validated before writing; identical writes are skipped (no flash wear); success is reported only after `nvs_set_blob()` **and** `nvs_commit()` both succeed; write failures are reported without promising what an interrupted update leaves after reboot.
  - The stored configuration is re-validated at every startup; if it is missing or invalid, the safe empty I/O configuration is used, management stays available where possible, the failure is logged, and the stored data is **preserved** (not erased) for diagnosis. A newly stored configuration becomes active only after an explicit reboot (C-010).
  - Active and stored configurations are separate objects.
  - Storage is behind a narrow interface so host tests can fake it (host: an invalid set leaves the prior stored config intact; a `set_blob` failure and a `commit` failure are each reported explicitly and never as success; an identical write is skipped).
  - On target: store, reboot, read back (T).
  - On target, **OQ-025 verification** (V-018: the new value is written before the old one is erased, and fragmentation can make large blobs fail): repeatedly replace the blob under the **same key**, alternating between two **distinct 8,192-byte test blobs** (A, B), each replacement followed by `nvs_commit` and a read-back comparison; the number of replacements is chosen and recorded (at least 50 suggested). Record **which other NVS data was present** in the partition during the test (for example the Wi-Fi/PHY data and the MQTT settings, or an explicit statement that they were absent, with namespaces and entry counts) and the NVS statistics (`nvs_get_stats`) before and after. Any failure (error code, replacement number, statistics) is **reported to the user before any partition change is proposed**; the partition is not changed on the agent's own initiative (C-043, P-026 (8)).
- **Verify at:** H for logic; T for NVS behavior and capacity (power-loss behavior is M6.2)
- **Interface (`components/config_store/include/config_store.hpp`, `nvs_storage.hpp`; namespace `config_store`):** `class Storage` (the narrow, fakeable NVS boundary): `ReadResult read(std::string&, size_t max_bytes)` (`Ok` / `NotFound` / `TooLarge` / `Error` plus the underlying code; a stored blob above `max_bytes` is reported without being read), `int write(std::string_view)` (= `nvs_set_blob`, 0 on success) and `int commit()` (= `nvs_commit`). There is **no erase operation** in the interface, so neither the logic nor the NVS implementation can erase anything. `class ConfigStore(Storage&)`: `LoadResult load()` (startup: reads with `max_bytes = app_config::kMaxJsonBytes`, re-validates with `app_config::parse()`; missing, unreadable, oversized or invalid data gives `app_config::empty_configuration()` and a `reason` for the caller to log; sets `active()`), `SaveResult save(std::string_view json)` (validates with `parse()` first and touches no storage when invalid; compares the **normalized** text with the stored bytes and skips the write when identical (`Unchanged`); otherwise `write()` then `commit()`; `Saved` only after both succeed; `WriteFailed` / `CommitFailed` carry the code and a message that does not promise the stored state; never changes `active()`) and `const Configuration& active()`. `NvsStorage(ns = "app_cfg", key = "config")` (target only) implements `Storage` with `nvs_open` / `nvs_get_blob` (size query first) / `nvs_set_blob` / `nvs_commit`; `init_nvs_preserving()` is `nvs_flash_init()` **without** the erase-and-retry of the SDK examples. The application namespace/key are `app_cfg` / `config` (NVS names are at most 15 characters). Startup wiring in `main.cpp` and live I/O activation are M2.7 (not done here); the caller of `load()` logs `reason` with the `CFG` tag and continues to start the console.
- **Files created (for the user to commit):** `components/config_store/CMakeLists.txt`, `components/config_store/include/config_store.hpp`, `components/config_store/include/nvs_storage.hpp`, `components/config_store/config_store.cpp`, `components/config_store/nvs_storage.cpp`, `host_test/test_config_store.cpp`, and the separate target-check project `target_test/CMakeLists.txt`, `target_test/sdkconfig.defaults`, `target_test/dependencies.lock`, `target_test/main/CMakeLists.txt`, `target_test/main/idf_component.yml`, `target_test/main/main.cpp`. **Modified:** `host_test/CMakeLists.txt` (adds `test_config_store`), `.gitignore` (ignores `/target_test/build/` and `/target_test/managed_components/`), `TASKS.md`, `DECISIONS.md`, `README.md`. The main application (`main/`), the partition table and the other components are unchanged.
- **Host evidence (2026-11-29, evidence level H; started from the committed M1.5 state; nothing flashed, no hardware access):**
  - `host_test/run.sh` (activated shell, ESP-IDF v6.1.1) → exit 0; ctest "100% tests passed, 0 tests failed out of 8"; `test_config_store` → "11 Tests 0 Failures 0 Ignored OK"; the seven earlier executables still pass (3 + 26 + 11 + 13 + 10 + 10 + 16 tests). Built with `-Wall -Wextra -Werror -std=c++20`; `test_config_store` compiles the component's own `config_store.cpp` and `app_config.cpp` against the real cJSON and a fake `Storage` (which models "written but not durable until commit", counts every call and injects read, write and commit failures).
  - Acceptance mapping: save writes the normalized text (not the input) and calls `write` then `commit` (`test_save_writes_the_normalized_json_then_commits`); invalid updates (garbage, missing `pins`, reserved pin `D2`, 9,000 spaces, empty input) return `Invalid` with a message, make **zero** storage calls and leave the durable bytes unchanged (`test_invalid_update_preserves_stored_data_…`); identical updates, including differently written input that normalizes to the same bytes, return `Unchanged` with no write and no commit, and a real change writes again (`test_identical_update_is_skipped_…`); a write failure returns `WriteFailed` with the code, does not call `commit`, and says the stored state is not guaranteed (`test_write_failure_…`); a commit failure returns `CommitFailed` with the code and never reports success, and the retry is not skipped as unchanged (`test_commit_failure_…`); an unreadable, oversized or invalid stored blob does not block a save (`test_unreadable_or_oversized_…`); startup with nothing stored gives the empty 10 ms configuration, reason "no stored configuration", no write (`test_startup_with_nothing_stored_…`); startup fallback for garbage, empty blob, reserved pin `D12`, wrong version, read error and oversized blob gives the empty configuration with a specific reason and leaves the stored bytes unchanged with zero writes and commits (`test_startup_fallback_preserves_…`); a valid hand-written blob is revalidated, loaded with the effective interval (15 → 20 ms) and not rewritten (`test_startup_loads_a_valid_…`); a successful save leaves `active()` unchanged (compared as serialized text) and a second `ConfigStore` over the same fake (a simulated reboot) loads the saved configuration (`test_successful_save_leaves_the_active_configuration_…`); a failed save leaves both `active()` and the durable blob as they were (`test_failed_save_leaves_active_…`).
  - Test sensitivity (14 mutations of a `/tmp` copy of `config_store.cpp`, repository untouched; each made `test_config_store` fail): writes the raw input instead of the normalized text; never skips identical updates; skip compares the raw input; commit never called; commit error ignored; write error ignored; invalid input not rejected; startup skips validation; startup does not set `active()`; save activates immediately; startup overwrites an invalid stored blob; write error code lost; message promises an intact stored state; oversized-blob reason changed. The unmutated copy passed all 11.
- **Target-build evidence (2026-11-29, evidence level H; nothing flashed):**
  - Main firmware: `idf.py reconfigure` and `idf.py build` (activated shell) → exit 0, 0 lines containing `warning:`; `config_store.cpp.obj` and `nvs_storage.cpp.obj` compiled with `-std=gnu++26 -fno-exceptions -Wall -Werror`; `wroom_io_controller.bin` 0x2f540 bytes (unchanged: not referenced by the application yet).
  - Target-check project: `cd target_test && idf.py set-target esp32 && idf.py build` → exit 0, 0 warnings; `m16_nvs_checks.bin` 0x2e1b0 bytes; its generated `sdkconfig` has the same partition table (`nvs 0x9000 64K`, `phy_init 0x19000 4K`, `factory 0x20000 2M`), 4 MB flash and `CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192`. (`sizeof(app_config::Configuration)` is 1,604 bytes on the host; `parse()` returns it by value inside `ParseResult`, which is why the check project uses an 8 KiB main-task stack; stack use on the target is not measured.)
- **Target evidence (2026-11-29, evidence level T; flashing of `/dev/ttyUSB0` authorized by the user; ESP32-D0WDQ6 rev v1.0; normal flash only, no erase of the `nvs` partition; serial output captured with a pyserial script because `idf.py monitor` needs an interactive terminal):**
  - **Run 1 — FAILED, cause in the check application, not in the product code.** `cd target_test && idf.py -p /dev/ttyUSB0 flash` (8 KiB main-task stack). Boot with reset reason 1: the priming save and the test save both returned `Saved` (status 0, code 0, i.e. `nvs_set_blob` and `nvs_commit` succeeded on the real NVS) and the application restarted itself. After the software restart (reset reason 3) the board panicked: `Guru Meditation Error … LoadProhibited`, `EXCVADDR 0x0000000f`; the backtrace decoded with `xtensa-esp32-elf-addr2line` against `target_test/build/m16_nvs_checks.elf` is `tlsf_malloc` ← `malloc` ← `std::string::assign` ← `config_store::NvsStorage::read` ← `ConfigStore::load` ← `app_main` (`target_test/main/main.cpp:214`). The stack pointer in the crashing frame was 0x3ffb4020, below the bottom of the 8 KiB main-task stack (about 0x3ffb43b0), and the `app_main` frame of the check application alone spans about 5 KB (several by-value `ParseResult`/`Configuration` copies of 1,604 bytes each): a **main-task stack overflow that corrupted the heap**. The panic reset (reason 4) took the "first boot" path, saved again and restarted, so the board looped (330 "M16 START" lines in a 300 s capture, about 165 cycles of two small saves each). The NVS entries listed at every start were intact. No claim is made about the product code from this run beyond: the save path worked on the real NVS.
  - **Fix (check application only):** `target_test/sdkconfig.defaults` `CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`, and a `uxTaskGetStackHighWaterMark()` line added; rebuilt (0 warnings), reflashed (`Hash of data verified`).
  - **Run 2 — check 1 (save, reboot, read back): PASS.** Boot with reset reason 1: `CHECK1 prime save: status=0 code=0` and `CHECK1 save: status=0 code=0 configuration saved; it becomes active after a reboot`; restart; after the software restart (reset reason 3) `M16 CHECK1 PASS: after the software reboot the stored configuration was read back and equals the normalized text`, with the stored text `{"version":1,"scan_interval_ms":20,"pins":{"D18":{"function":"digital_input","name":"m16_in","debounce_scans":3,"pull":"up"},"D25":{"function":"pwm","name":"m16_pwm","frequency_hz":2000,"resolution_bits":12,"initial_value":100},"D34":{"function":"adc","name":"m16_adc","median_length":5,"average_length":10,"threshold":3}}}` (the input's 15 ms is stored as 20 and `median_length` 4 as 5, pins in board order). Namespace `m16_cfg`, key `config`, same `ConfigStore`/`NvsStorage` code path as the product.
  - **Run 2 — check 2 (OQ-025): PASS, twice.** Two distinct 8,192-byte blobs A and B (the program checked `memcmp(A, B) != 0`) alternated under one temporary key (`m16_test/blob`); each replacement was `nvs_set_blob`, `nvs_commit`, a length query (8,192) and a read-back compared byte for byte; **100 replacements per run, no failure**. *Run "as found":* `M16 OQ025 as-found PASS: 100 replacements`, minimum `available_entries` seen 1,534. *Run "with stand-in data":* 100 replacements, minimum `available_entries` 1,461.
  - **Other NVS data present** (listed with `nvs_entry_find` at the start, 12 entries): namespace `nvs.net80211`: `ap.sndchan` (u8); `phy`: `cal_data` (blob), `cal_mac` (blob), `cal_version` (u32) — i.e. real PHY calibration data; `UART`: `rate`, `databits`, `stopbits`, `parity`, `flow_ctrl`; `NVM_022`: `wac` — namespaces not written by this project's code, so they come from earlier firmware on the board (their origin was not investigated; they were preserved); no `app_cfg` data and no MQTT settings existed; `m16_cfg/config` (written by check 1) and a leftover `m16_test/blob` (see the incident below). The "with stand-in" run additionally wrote a 2,048-byte blob and six integers in `m16_other` (stand-in data, **not** real Wi-Fi/MQTT data), listed as 18 entries.
  - **NVS statistics (`nvs_get_stats`, partition total 2,016 entries):** as-found run: BEFORE used 356 / free 1,660 / available 1,534 / namespaces 10; AFTER the 100 replacements used 356 / free 1,660 / available 1,534; AFTER CLEANUP (temporary key erased) used 96 / free 1,920 / available 1,794. With-stand-in run: BEFORE used 169 / free 1,847 / available 1,721 / namespaces 11; AFTER used 429 / free 1,587 / available 1,461; AFTER CLEANUP used 169 / free 1,847 / available 1,721. At the end (stand-in data and temporary key removed): 11 entries listed, used 97 / free 1,919 / available 1,793 / namespaces 11 (the empty `m16_*` namespace names remain counted). The blob of 8,192 bytes accounts for about 260 entries (429 − 169).
  - **Incident, disclosed:** the board started the check on its own when esptool hard-reset it after the second flash; my capture script's reset pulse then interrupted that run during the "as found" replacements. That is why `m16_test/blob` and 356 used entries were already present at the start of the captured run, and the captured "as-found" run therefore began by replacing an existing 8,192-byte blob. After this unplanned reset NVS initialized without error, all entries were listed and the replacements ran. This was **not** a defined interrupted-write test and is **not** M6.2 evidence (power-loss behavior is still unknown).
  - **Stack measurement (check application, level T):** `M16 STACK main task: minimum free stack ever = 6672 bytes of 16384`, i.e. about 9.7 KB peak use in that application's `app_main` (which holds several large by-value results); a product task that calls `parse()` / `ConfigStore` needs its stack sized from its own measurement (M2.7, M5.2); this number is not the product's.
  - **Main firmware restored:** `idf.py -p /dev/ttyUSB0 flash` from the repository root (normal flash); the board boots `wroom_io_controller`, prints `APP: wroom_io_controller starting (ESP-IDF v6.1.1)`, the `esp> ` prompt, and answers `help`. `m16_cfg/config` (the test configuration) is left in the `nvs` partition and is not read by the main firmware.
  - **Result for OQ-025:** an 8,192-byte blob can be replaced repeatedly under one key (100 alternating replacements, each committed and read back) in the existing 64 KiB partition with the real other data present and with additional stand-in data; **no failure occurred, so no partition change is proposed.** Not covered: the real Wi-Fi credentials and MQTT settings of later milestones (they will add entries; the minimum available entries seen was 1,461 of 2,016), other blob sizes, and power loss.
- **Not done / not claimed:** startup wiring in `main.cpp` and live I/O activation (M2.7); the console staying available when the stored configuration is invalid is by construction (`load()` never fails or blocks and `main.cpp` is not changed here) but is not demonstrated before M2.7; power-loss and interrupted-write behavior (M6.2); the product's stack use for `parse()`/`ConfigStore` (only the check application's was measured).
- **Evidence:** host (H), target-build (H) and target (T) evidence above.

- **2026-11-29 change (opt-in OQ-025):** in `target_test/` the OQ-025 stress test is behind the Kconfig option `CONFIG_M16_OQ025_STRESS` (`target_test/main/Kconfig.projbuild`, default `n`; enable with `idf.py -DM16_OQ025_STRESS=ON set-target esp32`, which adds `target_test/sdkconfig.defaults.stress`). The default build runs only the JSON save → reboot → read-back check and prints `M16 OQ025 SKIPPED`. The repeated replacements and the stand-in NVS writes are compiled only with the option. Build results: default build exit 0, 0 warnings, 0x2da40 bytes; stress build exit 0, 0 warnings, 0x2e250 bytes; the stress-only strings are present only in the stress binary. The regular host suite (8 executables, all passing) and the production firmware (0x2f540 bytes, 0 warnings) are unchanged. **The opt-in variant has not been run on the ESP32 (waived by the user on 2026-11-29: repeating the stress test only to verify the switch).** The target evidence above was from the always-on build; the user accepted it as the OQ-025 capacity evidence for the tested partition contents.

### M1.7 M1 gate review
- **Status:** Verified (2026-11-29; evidence level H for every gate item, T for the NVS read/write evidence; the M1 gate is **closed**)
- **Depends:** M1.1–M1.6 (all Verified)
- **Decisions:** OQ-025 (accepted by the user 2026-11-29), C-043
- **Acceptance:** Every M1 gate item mapped to a named passing test (or marked unmet); host test command and output recorded; target NVS read/write evidence recorded or explicitly marked not done. — **Met** (below).
- **Verify at:** H (+T for NVS)
- **Host command and output (2026-11-29, activated ESP-IDF v6.1.1 shell, repository root):** `host_test/run.sh` → exit 0; ctest "100% tests passed, 0 tests failed out of 8"; `test_smoke` 3, `test_board` 26, `test_block_filter` 11, `test_filter_params` 13, `test_publication` 10, `test_debounce` 10, `test_config` 16, `test_config_store` 11 tests, all "0 Failures 0 Ignored" (100 tests). Every test named below was found by name as `:PASS` in the per-executable output of this run.
- **M1 gate (PLAN §9) mapped to evidence (all level H, host tests):**
  - Even N normalized (254→255): `test_filter_params::test_even_median_length_is_increased_by_one_after_the_range_check`; `test_config::test_filter_numbers_follow_the_valueint_rules` (through JSON: 254→255, 4→5).
  - N=256, 0 and negative rejected: `test_filter_params::test_median_length_rejects_zero_negative_and_out_of_range`, `…_rejects_values_that_would_wrap_into_the_valid_range`, `…_accepts_exactly_1_to_255_over_a_wide_sweep`.
  - M=65535 works without overflow: `test_block_filter::test_m_65535_at_raw_4095_does_not_overflow`, `…_with_mixed_values_matches_the_reference`; `test_filter_params::test_validated_extremes_construct_the_existing_filter`.
  - M=0 and 65536 rejected: `test_filter_params::test_average_length_rejects_zero_negative_and_out_of_range`, `…_rejects_values_that_would_wrap_into_the_valid_range`, `…_accepts_exactly_1_to_65535_over_a_wide_sweep`.
  - N=M=1 works: `test_block_filter::test_n_equals_m_equals_1_reports_every_sample`.
  - Independent channels: `test_block_filter::test_independent_instances_with_different_n_and_m`; `test_publication::test_channels_keep_independent_baselines`; `test_debounce::test_independent_instances`.
  - Exact block boundaries: `test_block_filter::test_result_exactly_on_sample_n_times_m_across_successive_cycles`, `…_initial_result_is_zero_and_partial_input_never_reports`, `…_blocks_are_non_overlapping_and_do_not_leak_into_each_other`.
  - Strict threshold equality does not publish: `test_publication::test_increases_decreases_and_equality_with_h`, `…_difference_is_widened_so_large_decreases_and_extremes_are_correct`.
  - Debounce rejects unstable sequences: `test_debounce::test_unstable_sequences_never_change_the_state`, `…_a_differing_raw_value_restarts_the_count`, `…_matches_the_reference_model_on_pseudo_random_scans`.
  - Invalid config leaves the prior stored config intact: `test_config_store::test_invalid_update_preserves_stored_data_and_never_touches_storage`, `…_failed_save_leaves_active_and_the_durable_blob_as_they_were`, `…_startup_fallback_preserves_missing_unreadable_and_invalid_stored_data`.
  - M1 scope items (schema validation, normalization, safe empty default, NVS configuration): `test_config::test_plan_example_is_accepted_and_normalized_deterministically`, `…_normalization_is_idempotent_for_varied_inputs`, `…_whole_configuration_is_rejected_on_any_error`, `…_full_valid_pin_map_fits_in_the_8192_byte_normalized_form` (2,615 bytes against the 8,192-byte limit); `test_config_store::test_startup_with_nothing_stored_uses_the_empty_configuration`, `…_successful_save_leaves_the_active_configuration_unchanged_until_reboot`.
  - **Unmet gate items: none.**
- **Target NVS evidence (level T, from M1.6; recorded, not repeated in M1.7):** check 1 (save → reboot → read back) **PASSED** on the ESP32 (2026-11-29, `/dev/ttyUSB0`, run 2 of the check project): the stored text read back equals the normalized text (15 ms stored as 20, median 4 as 5). The OQ-025 capacity runs **PASSED twice** in the same run (100 alternating replacements of two distinct 8,192-byte blobs under one key, each committed and read back byte for byte; as found, and with stand-in data), with other data present on the board (`phy` calibration data, `nvs.net80211`, `UART`, `NVM_022`) and the NVS statistics recorded in M1.6 and V-023. A first run failed because of a stack overflow in the check application; it was fixed in the check application and recorded in M1.6.
- **OQ-025 decision (user, 2026-11-29):** the user accepts the two successful on-device runs as the OQ-025 capacity evidence **for the tested partition contents** (the entries listed in M1.6/V-023 plus the stand-in data), and waives repeating the stress test solely to verify the opt-in switch. Stress testing stays **off by default**. The opt-in variant (`idf.py -DM16_OQ025_STRESS=ON`) was **built** (0 warnings) but **never run on the board**; the runs accepted above were made with the earlier always-on build of the check application. Not covered by any run: later Wi-Fi/MQTT entries, other blob sizes, power loss (M6.2).
- **Not done / not claimed:** no hardware run in M1.7 itself (the user did not authorize flashing in this session); the state of the board (it was last flashed with the check project) was not checked; startup wiring and live I/O activation (M2.7); power-loss behavior (M6.2).
- **Evidence:** the host run and mapping above (H) and the M1.6 target evidence (T).

---

## M2 — Hardware I/O

Gate (PLAN §9): three or more configured ADC channels operate independently; digital debounce follows scan count; PWM and digital outputs match commands and initial settings; unsupported pins/timer conflicts rejected; flush does not disturb filters; no unbounded allocation in scan loop.

### M2.1 Resource validation and shared timer decision
- **Status:** Verified (2026-12-04; host-tested and both target projects built; no hardware PWM test)
- **Depends:** M0.5, M1.5
- **Decisions:** C-041, C-045, C-049, P-026, V-020
- **Acceptance:**
  - The optional top-level `pwm` settings default independently to 1,000 Hz and 10 bits, are always written once in normalized JSON, and per-pin legacy frequency/resolution fields are rejected. Each pin retains its independent initial duty, checked against the shared resolution. — **Host tests:** schema/default/normalization/duty/legacy-field tests.
  - Validate the shared frequency/resolution pair once using the existing 80 MHz APB LEDC achievability rule, with `check_pwm_pair()` directly rejecting frequencies above 40 MHz (including 40,000,001 Hz at 1 bit). — **Host tests:** pair boundaries, invalid shared pairs and the direct upper-bound regression test.
  - LEDC low-speed mode only, one shared low-speed timer, at most 8 channels/PWM pins; no multi-timer planner or timer-conflict checks. M2.3 configures the shared timer once and assigns channels in board-table order. — **Host tests:** eight accepted, ninth rejected in board-table order; **target build:** SDK channel/clock/resolution assertions.
  - At most 6 ADC1 pins; the overall pin count is bounded by the 19 eligible GPIOs (C-041); existing ADC1-only and input-only rules are reused.
- **Verify at:** H (hardware behavior in M2.3)
  - **Reviewed (evidence level R):** installed SDK headers/docs and driver source support the 80 MHz APB achievability rule, 8 channels, 4 hardware timers per speed mode and 20-bit maximum resolution (V-024). The former multi-timer planner and four-distinct-pair limit are removed by C-049.
  - **Host-tested / target-built (evidence level H, 2026-11-30):** In an activated ESP-IDF v6.1.1 shell, `host_test/run.sh` → exit 0; ctest **9/9 executables passed** (106 Unity tests total; no failures). `test_config` includes shared defaults (missing pair and each member independently), normalized shared settings written exactly once, independent PWM duties, invalid shared ranges and legacy per-pin field rejection. `test_pwm_resources` covers the achievable/unachievable pair boundaries, wide sweep against the counter-clock window, direct rejection of 40,000,001 Hz at 1 bit, and 8 accepted / ninth rejected in board-table order. `test_config_store` expected normalized JSON was updated for the always-present PWM settings.
  - Main firmware: activated-shell `idf.py reconfigure && idf.py build` → exit 0, **0 compiler warning lines**, app image 0x2f540 bytes (193,856 bytes); target SDK checks compiled.
  - Target fixture: activated-shell `cd target_test && idf.py set-target esp32 && idf.py build` → exit 0, **0 compiler warning lines**, image 0x2e100 bytes (188,672 bytes). `target_test/main/main.cpp` contains the shared top-level PWM fixture and two independent duties. Generated `target_test/sdkconfig` confirms `CONFIG_M16_OQ025_STRESS` is not set; the stress routine was not run.
  - **Hardware-verified (evidence level T):** not done. Nothing was flashed; no LEDC hardware behavior or target fixture runtime was exercised. The shared timer setup/channel allocation implementation remains M2.3.
  - **Follow-up evidence (2026-12-04):** The shared schema, direct 40 MHz guard, channel validation, SDK assertions and updated target fixture were already present in the tracked tree at the start of this follow-up. Reviewed them and added host cases for an empty `pwm` object, independent 12-bit maximum/default duties, invalid shared settings without PWM pins, and preservation/safe fallback for an old stored per-pin PWM configuration. In an activated v6.1.1 shell, `host_test/run.sh -DHOST_TEST_DEMO_FAIL=OFF` → exit 0, 9/9 executables passed; `idf.py build` → exit 0, no compiler warnings, main image 0x2f540 bytes; `cd target_test && idf.py -DM16_OQ025_STRESS=OFF build` → exit 0, no compiler warnings, fixture image 0x2e100 bytes. The generated fixture `sdkconfig` says `# CONFIG_M16_OQ025_STRESS is not set`. Evidence level **H**; no flashing, fixture execution, stress test, or PWM hardware verification. M2.2 and M2.3 remain pending.


### M2.2 Digital input and output drivers
- **Status:** Implemented (2026-12-04; hardware verification pending)
- **Depends:** M2.1
- **Decisions:** C-042, C-044
- **Acceptance:**
  - `esp_driver_gpio` configuration for inputs (pull none/up/down) and outputs with initial level; all `esp_err_t` checked.
  - Initial outputs applied before any network start.
  - On target: input reads a known level; output drives its initial value (T).
  - On target: `D4` (GPIO4) works as a digital input and as a digital output on this dev board, with clean boots across resets: the dev-board wiring check required by C-042 (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** GPIO API, source and v6.1.1 docs reviewed (V-025). `Digital` initializes validated board-indexed inputs/outputs, preloads each output latch and propagates errors; debounce remains separate. Initialization is single-owner and may leave partial hardware setup on error; callers must stop rather than continue or retry. Startup/network ordering is pending M2.7. **H:** activated shell `host_test/run.sh -DHOST_TEST_DEMO_FAIL=OFF` passed 10/10 executables, including driver-boundary fake checks of pulls, initial levels, pin rejection, reads/writes and injected setup errors. `idf.py reconfigure build` passed, compiling `digital.cpp`; app image 0x2f540 bytes (driver not yet linked by application). **T:** not run; known-level input, both output levels and D4/reset checks pending. Nothing flashed. M2.3-F1 supplies the target-built bench fixture and procedure.

### M2.3 PWM outputs (LEDC)
- **Status:** Implemented (2026-12-04; hardware verification pending)
- **Depends:** M2.1
- **Decisions:** C-045, C-042, C-049
- **Acceptance:**
  - Configure the shared low-speed LEDC timer once from the validated top-level `pwm` settings, then assign one channel to each PWM pin in board-table order (maximum eight); apply each pin's independent initial duty within `0…(2^resolution_bits−1)`. Calls serialized (duty APIs are not thread-safe per the header).
  - On target: measured/observed output matches commanded duty at the default and at least one non-default frequency/resolution (T); measurement method recorded.
  - On target: `D4` (GPIO4) as a PWM output on this dev board, with clean boots across resets (dev-board wiring check, C-042) (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** v6.1.1 LEDC headers, source and documentation reviewed (V-024, V-026); one exclusive low-speed timer 0, board-order channels, statically allocated mutex around duty set/update, no fade service. Initialization is one-shot before concurrent use and may leave partial hardware setup on error. **H:** activated shell `host_test/run.sh -DHOST_TEST_DEMO_FAIL=OFF` passed 11/11 executables; fake-boundary PWM tests cover timer, APB clock, channel order, initial and updated duties, eight/nine pins, invalid pair/pin/duty and SDK errors. `idf.py build` passed and compiled `pwm.cpp`; app image 0x2f540 bytes (driver not yet linked by application). **T:** not run; default/non-default measurements and D4/reset checks pending. Nothing flashed. M2.3-F1 supplies the target-built bench fixture and procedure.

### M2.3-F1 GPIO/PWM bench fixture
- **Status:** Implemented (2026-12-04; target operation pending)
- **Depends:** M2.2, M2.3
- **Decisions:** C-042, C-044, C-045, C-049, P-033
- **Acceptance:** Standalone fixture selects one documented case at startup, validates configuration using existing code, initializes both drivers once, reports ready and input readings, performs documented PWM updates and reports initialization errors. Separate D4 modes; production startup and NVS fixture unchanged. Full host suite and target fixture build pass. README documents selection, build, monitor and expected observations. No flash without separate authorization; M2.2/M2.3 hardware checks remain pending.
- **Verify at:** H for fixture build and host suite; T for GPIO/PWM behavior in M2.2/M2.3.
- **Evidence (2026-12-04):** **R:** v6.1.1 UART header, source and documentation reviewed (V-027); fixture case selection is volatile and there is no NVS access. **H:** activated shell `host_test/run.sh -DHOST_TEST_DEMO_FAIL=OFF` passed 17/17 CTest entries, including all nine bench configurations checked with the real parser and fixture flows against fake SDK boundaries (D4 input, both PWM updates/rejections, and GPIO/LEDC initialization errors). `cd io_bench && idf.py set-target esp32 && idf.py build` passed, compiling the fixture, parser and both drivers; after the final fixture change `cd io_bench && idf.py build` passed, image 0x31f80 bytes. **T:** no flash or hardware run; menu and UART behavior on target, GPIO/PWM measurements and reset behavior remain unverified. README documents exact commands and observations. Production startup and NVS fixture unchanged; OQ-025 stress remains off.

### M2.4 ADC1 oneshot sampling
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M2.1
- **Decisions:** P-002, OQ-015
- **Acceptance:**
  - Per-ADC attenuation selected in configuration, defaulting to `12db`, documented including measurable input ranges and the limit that full 3.3 V is not assumed (OQ-015).
  - Schema accepts only `0db`, `2.5db`, `6db`, `12db` for ADC pins and normalizes the effective value; host tests cover defaults, round trips and invalid fields.
  - ADC1 unit and configured channels initialized via `esp_adc` oneshot API; ADC2 never used; raw 12-bit values returned.
  - A failed read is reported as a failure, never as 0; repeated error logging is rate-limited by the future acquisition caller.
  - On target: at least three channels read plausible values at known inputs (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** v6.1.1 ADC headers, oneshot documentation and source reviewed; ESP32 datasheet ranges documented (V-028). The driver logs no read errors; rate-limiting repeated error reports belongs to M2.5, which is not yet implemented. **H:** activated shell `host_test/run.sh` passed 20/20 CTest entries (after correcting an initial test compilation error); `idf.py build`, `idf.py -C io_bench build`, and `idf.py -C target_test -DM16_OQ025_STRESS=OFF build` passed. Tests cover schema defaults/round trips/rejections, four SDK mappings, independent channels and error propagation against fakes, plus bench case and initialization error flows. **T:** no flash or hardware checks; README case `j` is prepared for three known input levels. Production startup and NVS fixture source unchanged; OQ-025 stress remains off.

### M2.5 Periodic acquisition task
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M1.1, M1.3, M1.4, M2.2, M2.4
- **Decisions:** C-005, C-038 (OQ-004 resolved)
- **Acceptance:**
  - One **unpinned** (no core affinity) FreeRTOS task using `xTaskDelayUntil()` for ADC1 and digital inputs, with a common interval T for all of them; T comes from the effective (already rounded up) `scan_interval_ms` of the active configuration (C-038); the ms→ticks conversion is `ms / 10` (the tested M1.5 step; P-026 (4)), with a build-time check that `CONFIG_FREERTOS_HZ == 100` and a check of the tick type and the `xTaskDelayUntil` interval limit from the installed headers. Filters count samples and blocks directly and take no time input. `CONFIG_FREERTOS_HZ` stays 100; the build must fail if the 10 ms granularity assumption stops holding (e.g. a `static_assert` on `CONFIG_FREERTOS_HZ`), and setting it explicitly in `sdkconfig.defaults` is considered when implementing.
  - Overruns are counted, and missed scan slots are skipped: after a delay the next wake-up is re-anchored to the next future slot, so no burst of back-to-back samples ever follows. The `xTaskDelayUntil` return-value semantics and the tick-conversion overflow behavior are verified from the installed v6.1.1 FreeRTOS headers before use. The slot-skip/overrun arithmetic is host-tested where it is pure logic (including tick-counter wraparound).
  - Per scan: one raw sample per enabled ADC channel; digital inputs debounced by scan count; filter buffers allocated at init only; no network, flash or verbose logging in the loop.
  - Latest results available via snapshot/coalescing (no unbounded queue).
  - On target: three or more ADC channels with different N/M operate independently; debounce follows scan count (T).
  - On target: a deliberately injected delay longer than one scan period (test method recorded) produces counted overrun(s) and no burst of back-to-back scans (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** FreeRTOS v6.1.1 delay, tick type, unpinned task and locking semantics reviewed (V-030). One task owns the filters/debouncers; bounded snapshots use a short spinlock. Read errors are counted without logging in the scan path; reporting is wired at startup in M2.7. **H:** `host_test/run.sh` passed 21/21; `idf.py reconfigure build` passed and compiled acquisition. Host tests exercise independent filter/debounce state, partial blocks, invalid setup and elapsed slot arithmetic including wrap. **T:** not run; independent channels, debounce, delay injection and timing remain pending.

### M2.6 Output command and input flush interfaces (internal)
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M2.2, M2.3, M2.5
- **Decisions:** C-006, C-008
- **Acceptance:**
  - Single internal entry point to apply an output value (digital 0/1, PWM range checked); serialized with a short lock or queue; idempotent; never blocks on network/flash.
  - Internal flush returns latest ADC/debounced digital values without resetting filters and excludes outputs (called directly, not through a text parser).
  - On target: repeated identical commands harmless; flush during acquisition leaves filter results unchanged (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** manager validates configured output type and range before a static mutex serializes driver writes; no network or flash operations occur under it. Flush copies the input-only acquisition snapshot without touching filter state. **H:** `host_test/run.sh` passed 22/22, including repeated writes, range/type rejection, error propagation, output exclusion and partial-filter checks; `idf.py build` passed. **T:** repeated physical writes and flush while acquiring remain pending.

### M2.7 Application bootstrap: stored config to active I/O
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M1.6, M2.5, M2.6
- **Acceptance:**
  - Startup order: NVS, console, load/validate stored config (empty safe fallback), apply initial outputs, start acquisition; I/O runs with no network code present yet.
  - Invalid or missing stored config produces a logged warning/error and an empty active configuration without erasing storage.
  - On target: reboot with a stored valid config activates it; with corrupted stored data, device boots with empty config (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** startup initializes NVS without erase, starts the console, loads or falls back to empty, initializes the drivers and only then starts acquisition; errors stop startup while the console remains available. Input read errors are aggregated and reported outside acquisition at most once per 10 seconds. Main stack defaults to 16 KiB in view of V-023; acquisition uses 4 KiB, both pending measurement. **H:** `host_test/run.sh` passed 27/27; fake-boundary startup tests exercise valid, invalid, NVS failure and driver failure ordering, and the actual acquisition task is tested with a failed ADC read. `idf.py build` passed; application binary 0x3fb90 bytes. One parallel build invocation exited 1 without output during activation; a standalone rerun passed. **T:** no flash; stored valid/invalid startup, console coexistence and stack margin remain pending.

### M2.8 Timing and memory measurement
- **Status:** Implemented (2026-12-04; instrumentation/procedure prepared, hardware measurements pending)
- **Depends:** M2.5
- **Acceptance:**
  - Timing is measured on the target **before** any change to the scan task's core affinity is considered; the task stays unpinned unless the recorded measurements justify otherwise (C-038). Measured jitter is reported against the 10 ms tick granularity.
  - Scan period jitter, overrun count, free heap before/after configuration, task stack high-water marks, and firmware size are measured on the target with the method stated; only measured numbers are recorded; limitations noted (no hard real-time claim).
- **Verify at:** T
- **Evidence (2026-12-04):** **R:** measurement APIs and byte units reviewed (V-031); fixture-only scan timing and one-shot overrun injection are disabled in production. **H:** `host_test/run.sh` passed 33/33 including fixture diagnostics, validation and storage confirmation, and `idf.py build && idf.py -C io_bench build` passed; production image `0x3fcb0` bytes, fixture image `0x3a710` bytes (build sizes, not target observations). README gives the measurement and safety procedure. **T:** no flash or measurements: jitter, overrun behavior, heap stability, main/acquisition stack margins and runtime firmware observations remain pending. The 16 KiB main and 4 KiB acquisition stacks remain provisional.

### M2.9 M2 gate review
- **Status:** Pending (reviewed 2026-12-04; target evidence pending)
- **Depends:** M2.1–M2.8
- **Acceptance:** Every M2 gate item shown with target evidence; unsupported pins, invalid shared PWM settings and excess PWM channels rejected (C-049 replaces multi-timer conflict checks); no unbounded allocation in the scan loop justified by code review plus a heap-stability observation.
- **Verify at:** T
- **Evidence (2026-12-04):** **R/H only; gate not passed.** `host_test/run.sh` passed 33/33 and both production and instrumented fixture built. No hardware evidence is available for this review. `README.md` gives the combined sequence and required records.

| Gate criterion | Existing evidence | Specific pending target check |
|---|---|---|
| At least three independent ADC channels | H: filter/core tests and fixture case `k` with N/M 1/1, 3/2, 5/3 | `j` known levels, then `k` independently vary D32/D33/D34 and record samples/results |
| Digital debounce follows scan count | H: debounce and acquisition runtime tests | `k`: known D18 levels and transitions with K=2; correlate readings with scans |
| PWM and digital outputs match initial values and commands; D4 reset behavior | H: driver and manager boundary tests; PWM resource validation | Cases `c`–`i`, `k` repeated output writes and production valid-startup D19, with instruments/reset |
| Unsupported pins, invalid shared PWM pairs and channel excess rejected (C-049) | H: board/config/PWM resource tests; target-built SDK checks | Fixture key `t`: record all validation PASS lines on the target |
| Flush excludes outputs and does not disturb partial filters | H: core partial-block and manager snapshot tests | `k`: repeated `f`, compare independent samples/results and input mask |
| No unbounded acquisition-loop allocation | R: preallocated filter/debounce state and bounded snapshot; no allocation, flash, network or routine log in loop | `k`: heap before/after and sustained observations; record test duration |
| Overruns, jitter, heap, stack and image size | H: wrap/skip and failed-read tests; compiled image size | `k`: baseline and injected delay metrics, heap and acquisition stack; production startup log for main stack; record actual values and limitations |
| Stored valid/invalid startup and recovery console | H: configuration-store tests and mocked startup ordering | With separately approved blob replacement and flashing: `v`, production boot, `w`, production boot, `q` preservation check |

---

## M3 — Commissioning and networking

Gate (PLAN §9, commissioning superseded by C-051): an unconfigured device can be commissioned through the serial console; credentials survive reboot; AP loss/recovery does not stop local I/O; console works offline; no secrets in logs.

### M3.1 Network lifecycle coordinator
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M2.7
- **Decisions:** C-022, C-023, P-017
- **Acceptance:**
  - Thin event-driven coordinator on `esp_event`/`esp_netif`/`esp_wifi`: STA mode, DHCP, IP acquired/lost events, bounded retry with backoff, disconnect reason logged.
  - Local I/O and console unaffected by connection state.
  - On target: AP loss and recovery observed with I/O running (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** STA netif uses the SDK DHCP defaults; reconnect is independent of acquisition and does not change outputs. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh`, 35/35 CTest entries passed, including backoff/reset and startup with network initialization failure. These tests do not exercise actual Wi-Fi events. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed; firmware size `0xd5720` bytes. **Hardware-verified:** not run; AP loss/recovery, DHCP and continued console/I/O remain pending. No flashing authorized.
- **Wi-Fi-only target evidence (2026-12-05):** After serial commissioning, ping succeeded at `192.168.77.39`; the neighbor table identified station `ec:94:cb:44:7c:34`, matching the ESP32 flash tool's MAC. Using only `sudo -n /global_folder/test_wifi/wifi_down.sh` and `sudo -n /global_folder/test_wifi/wifi_up.sh` for host network changes, both returned 0; after 20 seconds down, the ESP32 logged disconnect, later association and IP acquisition. Reacquisition was 35.76 s from invoking the up script, 29.18 s from its completion. Ping succeeded again and UFW remained inactive (traffic was not blocked). This does not demonstrate uninterrupted sampling or output retention. MQTT transport and broker-outage tests remain pending.

### M3.2 Native provisioning (SoftAP)
- **Status:** Implemented (2026-12-04; target checks pending)
- **Supersession:** C-051 replaces this historical SoftAP implementation with M3.2-F2; its original target commissioning criteria no longer describe the active firmware.
- **Depends:** M3.1, M0.3
- **Decisions:** C-021, OQ-002, OQ-003, V-003, V-004
- **Acceptance:**
  - `espressif/network_provisioning` API names, headers and required Kconfig verified against the fetched component before use.
  - Unprovisioned device starts SoftAP provisioning with the agreed security scheme and per-device secret; provisioned device skips provisioning; credentials persist across reboot and never appear in logs.
  - Existing Espressif client (as decided in OQ-003) successfully provisions an erased device (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** component 1.4.0 manager and SoftAP source/header, IDF v6.1.1 provisioning docs, Security 2 and Kconfig; security parameters stay valid for the service lifetime, provisioning owns connection attempts, and SDK debug logs can expose secrets. Omitted credentials and verifier leave console/I/O active. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` passed 39/39; credential bounds, invalid input, storage failures, console redaction and installer generation/transfer with fake serial covered. Group constant matched the pinned client's 3072-bit group in a Python check. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed, binary `0xf3910` bytes. **Hardware-verified:** not run; verifier installation, commissioning, persistence, failed-auth recovery and log inspection pending. Client dependencies `protobuf` etc. are missing; installation requires approval.
- **Review follow-up (2026-12-04):** The installer now aborts if Python cannot provide hidden input instead of falling back to echo. `. ~/.espressif/tools/activate_idf_v6.1.1.sh && PYTHONDONTWRITEBYTECODE=1 host_test/run.sh` passed 40/40 including this case; `idf.py build` passed with binary `0xf3cd0`. No hardware evidence.
- **Target evidence (2026-12-05):** With user authorization, `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed and `idf.py -p /dev/ttyUSB0 flash` flashed and verified the bootloader, partition table and application without an NVS erase. After boot, the target reported local I/O initialized with the empty configuration, `provisioning verifier setup required`, and `status` reported Wi-Fi not connected. This indicates no stored station SSID and a missing or invalid verifier; no provisioning or AP connection was performed. Commissioning, persistence, failed-auth recovery and log inspection remain pending.
- **Target follow-up (2026-12-05):** Two runs of `tools/install_provisioning_verifier.py` with hidden input reported that installation was not confirmed. Using the pinned SRP generator and the same `prov_set` console command after waiting for the boot and console prompt, the target acknowledged the verifier and started Security 2 provisioning after reboot; it again started provisioning after another reset. The unique password was retained in the operator's existing protected password store. Client authentication, Wi-Fi credential provisioning, and log review remain pending. The installer failure needs investigation (M3.2-F1); its cause has not been established.

### M3.2-F1 Investigate target verifier installer
- **Status:** Pending (superseded by C-051; obsolete installer is no longer used)
- **Depends:** M3.2
- **Acceptance:** Determine why the documented installer twice failed to confirm verifier installation on the target, correct any installer defect, and demonstrate secure hidden input and successful installation on target without logging secrets.
- **Verify at:** H, T
- **Evidence:** Target observations in M3.2 above; cause and fix not yet verified.

### M3.2-F2 Serial Wi-Fi commissioning
- **Status:** Implemented (2026-12-05; remaining target checks pending)
- **Depends:** M3.1, M3.3, M3.4
- **Decisions:** C-051, P-038
- **Acceptance:** Replace SoftAP commissioning with local serial Wi-Fi credential entry using SDK-managed persistent Wi-Fi settings; retain console and local I/O when credentials are absent or Wi-Fi fails. Validate input, avoid echo/history/logging of secrets, report storage failures and reboot after successful writes. Preserve unrelated stored data and keep Wi-Fi reset local. Update commissioning instructions and test valid, invalid, boundary and failed writes, redaction, and startup behavior on host; build firmware and document target checks separately.
- **Verify at:** H, T
- **Evidence (2026-12-05):** **Reviewed:** installed v6.1.1 Wi-Fi headers and matching driver guide for flash storage, station arrays, authmode/channel and connection-state restrictions. SDK write failure does not establish atomic preservation. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh`, 43/43 passed; tests cover SSID/password boundaries, empty and hex passwords, quoted/empty console arguments, redaction, SDK read/write failure, unconfigured and configured startup, retry restart after failed write, and reboot decisions via fakes. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed, binary `0xd2b80`. **Hardware-verified:** authorized `idf.py -p /dev/ttyUSB0 flash` verified final firmware without NVS erase; `wifi_reset` rebooted to the unconfigured warning with local I/O and console available. Non-echo serial `wifi_set` acknowledged reboot, joined the AP and acquired IP; a further `reboot` reconnected and acquired IP. Reapplying the credentials while connected also rebooted and reconnected. Password was absent from the captured device output. Open-network/length boundaries, failure injection, preservation of existing application/MQTT data and the manual terminal workflow remain pending target checks; no full NVS erase was performed.

### M3.3 Local console commands and MQTT settings storage
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M2.7
- **Decisions:** P-020, C-039, C-041, V-018
- **Acceptance:**
  - `esp_console` commands `help`, `status`, `reboot`, `mqtt_get`, `mqtt_set` (broker URI, optional credentials, base path, station name) with argument parsing via the SDK's argtable/console facilities; `flush_all` may be registered later in M5.3.
  - MQTT settings stored in a separate application NVS namespace; credentials never printed (`mqtt_get` redacts); full arguments never logged; changes apply after reboot.
  - Validation of the station name and base path per C-039 (each segment `[A-Za-z0-9_-]{1,32}`; base path non-empty, at most 128 bytes, single slashes, no leading or trailing slash); malformed arguments rejected with `ERROR <reason>`.
  - Command text is limited to 1,024 bytes excluding the terminator (C-041): the console line buffer is raised from the 256-byte SDK default (V-018; `max_cmdline_length` of at least 1,025 if the terminator counts, to be verified); an over-length line is rejected, not truncated or split; checked on target with a 1,024-byte and a 1,025-byte line (T).
  - On target: set, reboot, read back (redacted) (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** UART input is not echoed or saved in history; overlength/error input is discarded through a line boundary. MQTT settings use `mqtt_cfg/settings`, separate from `app_cfg/config` and SDK Wi-Fi data; the displayed URI and credentials are redacted. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh`, 37/37 CTest entries passed. The console test uses the SDK argument splitter with fake UART/NVS/console boundaries and checks 1,024 versus 1,025 bytes, overflow, redaction, and failed settings; settings tests cover validation and write/commit failures. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed, binary `0xd1280` bytes. **Hardware-verified:** not run; real UART boundary, set/reboot/readback and command usability remain pending. M4 must consume the startup-loaded settings; no MQTT transport exists yet.
- **Follow-up evidence (2026-12-04):** URI authority/port validation was tightened after the initial build. Re-ran `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` (37/37 passed) and `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` (passed; binary `0xd1590` bytes). Hardware checks remain pending.
- **Target follow-up (2026-12-05):** With user authorization, a scripted non-echo serial session on `/dev/ttyUSB0` ran `mqtt_set --uri mqtt://192.168.77.1:1883 --base-path home --station node` and received `OK reboot required`. `mqtt_get` before and after the authorized `reboot` reported redacted URI/credentials and `base-path=home station=node`; `status` after reboot reported IP acquired and MQTT settings loaded at startup. The redacted URI cannot be independently read back through the console. The running image still reports `transport pending`; no firmware was flashed or broker connection by the device demonstrated. Manual terminal, 1,024/1,025-byte and credential-bearing settings checks remain pending.

### M3.4 Wi-Fi reset and reprovisioning
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M3.2, M3.3
- **Acceptance:**
  - Console `wifi_reset` clears SDK-managed Wi-Fi credentials (verified API) and reboots into provisioning; it does not touch MQTT or I/O configuration.
  - On target: reset then reprovision works (T).
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** pinned manager's `network_prov_mgr_reset_wifi_provisioning()` calls `esp_wifi_restore()`, whose v6.1.1 header documents restoring persistent Wi-Fi settings; no application namespace is passed. Reset is serialized with the retry worker, refused during active provisioning, and errors do not reboot. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` passed 39/39; console tests exercise argument rejection, reset failure without reboot and success with reboot via fakes. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed, binary `0xf3cd0` bytes. **Hardware-verified:** not run; preservation and reprovisioning after an authorized reset remain pending.

### M3.5 Logging conventions and secret hygiene
- **Status:** Implemented (2026-12-04; target checks pending)
- **Depends:** M3.1
- **Acceptance:**
  - Tags per PLAN §7 in use; INFO/WARN/ERROR semantics followed; startup/version, Wi-Fi association/disconnection reason, IP events, command name/result logged; no routine data logging; repeated errors rate-limited.
  - Review (code grep plus captured log from a full commissioning run) shows no passwords, tokens, credential-bearing URIs, or PoP/credential material.
  - **Deferred from M0.7 (user decision 2026-11-29):** asynchronous logging and the console coexist: while asynchronous log lines appear (e.g. Wi-Fi/IP events), the `esp> ` prompt stays usable and typed input is not corrupted (PLAN §7), observed on the target in a real terminal.
- **Verify at:** T (captured log)
- **Evidence (2026-12-04):** **Reviewed:** `rg -n 'ESP_LOG[IEWVD]|printf\(|arg_print|history|password|token|uri' main/*.cpp` inspected new logging/console paths; only whitelisted command names and outcomes are logged, and input, credentials and URI are not echoed or logged. The default SDK REPL history/echo is not used. Repeated disconnect, IP-loss, connect and command errors are rate-limited to one per 30 seconds. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh`, 37/37 CTest entries passed, including captured fake command logs/output and rate-limit tick wrap. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` passed, binary `0xd1450` bytes. **Hardware-verified:** not run; real terminal during asynchronous logs and captured full commissioning log await hardware and M3.2.
- **Follow-up evidence (2026-12-04):** after the M3.3 URI validation adjustment, the full host suite again passed 37/37 and `idf.py build` passed with binary `0xd1590` bytes; target checks remain pending.

### M3.6 Commissioning and recovery documentation
- **Status:** Implemented (2026-12-04; target procedure pending)
- **Depends:** M3.2–M3.4
- **Acceptance:** `README.md` documents erase → flash → provision → console MQTT setup → reboot, plus recovery (Wi-Fi reset, NVS erase); each documented step was executed as written on target.
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** README documents verifier installation, Security 2 commissioning, MQTT setup, reboot, authorized Wi-Fi reset, NVS erase warning and recovery; the M3 sequence distinguishes the optional divider smoke test from M2.9. Production does not expose acquisition snapshots while Wi-Fi runs, so continuous input sampling during AP loss is not yet observable; the M3 gate remains open. **Host-tested:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` passed 40/40, including the added divider case. **Target-built:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build` and `(cd io_bench && idf.py build)` passed. **Hardware-verified:** none; all commissioning, recovery and smoke-test instructions await separately authorized target execution.

### M3.7 M3 gate review
- **Status:** Pending (partially reviewed 2026-12-05; target evidence pending)
- **Depends:** M3.1–M3.6, M3.2-F2
- **Decisions:** C-051, P-038
- **Acceptance:** all M3 gate items shown with target evidence, including AP-loss test and offline console use.
- **Verify at:** T
- **Evidence (2026-12-04):** **Reviewed:** gate items mapped below; this is not a gate pass. No board, provisioning, reset, commissioning log or instrument observation was performed. **Host-tested / target-built:** M3.2 and M3.4 each passed the full 39-entry host suite and production build; M3.6 passed 40/40 and built both production and `io_bench`. **Hardware-verified:** none for this batch.
- **Target evidence (2026-12-05, `cf1d430`):** The initial serial-port open was followed by a boot; boot reported no stored I/O configuration and an empty active map, so no configured output was available for retention measurement. A Python/pyserial session using `/dev/ttyUSB0` observed `status` with IP acquired, sent `sta` without a line ending, then ran `sudo -n /global_folder/test_wifi/wifi_down.sh` (exit 0). After a station-disconnected log arrived, sending `tus` and a newline produced `Wi-Fi: disconnected`; a separate offline `status` produced the same result. A `finally` block ran `sudo -n /global_folder/test_wifi/wifi_up.sh` (exit 0); the ESP32 logged IP acquired 17.59 s after invocation and `status` again reported IP acquired. `ping -c 2 -W 2 192.168.77.39` succeeded twice, and `ip neigh` matched MAC `ec:94:cb:44:7c:34`; NetworkManager reported the AP connected and `ufw status` remained inactive. The test used the existing serial console via a scripted serial session, not a human-operated terminal. No fixture was flashed, no credentials or application configuration were changed, and no output or input sampling was measured. MQTT outage tests remain pending M4.1.

| M3 gate item | Current evidence | Pending check |
|---|---|---|
| Unconfigured device commissioned by serial console (C-051, M3.2-F2) | H: validation and console fakes; T: reset to unconfigured, serial `wifi_set`, reboot, association and IP | Manual terminal workflow, open network and credential boundaries remain pending; no full erase was performed |
| Credentials survive reboot | H: storage and console fakes; T: serial Wi-Fi setup followed by another reboot, association and IP | Set and separately verify redacted MQTT settings across reboot with authorization |
| AP loss/recovery does not stop local I/O | H: acquisition independent of network; T: disconnect, IP reacquisition and ping | Empty I/O map: no output retention or input sampling was observed. Apply the approved observation method in M3.7-F1 and probe a safely configured output with known wiring |
| Console works offline and during asynchronous logs | H: console command/overflow tests; T: scripted partial `status` across disconnect log, separate offline status and online status after recovery | Human-operated terminal behavior and 1,024/1,025-byte lines remain pending |
| No secrets in logs | R: command whitelist, non-echo console, INFO-only build; H: redaction tests; T: Wi-Fi password absent from captured serial setup/reboot output | Complete authorized commissioning, reset/recovery and MQTT-settings log audit without retaining secrets |
| Wi-Fi reset and recovery preserve other settings | R: `esp_wifi_restore()` restores SDK Wi-Fi settings; H: console failure/success flow; T: reset and serial `wifi_set` restored connectivity | Check preservation of existing MQTT and I/O settings, plus reset failure without reboot |
| M2 gate | R/H/build only, see M2.9 | Complete separate GPIO/PWM/D4/ADC/flush/timing/heap/stack/startup checks; optional divider smoke is not a substitute |

The current serial commissioning path does not use the former SoftAP client or verifier installer. The M3.2-F2 production build was `0xd2b80` bytes; target resource and M2 gate measurements remain separately pending.

### M3.7-F1 Observe acquisition during Wi-Fi loss
- **Status:** Pending (proposed 2026-12-04)
- **Depends:** M2.5, M3.1
- **Acceptance:** Provide or identify an approved, bounded target observation method for completed input samples across AP loss and recovery, without adding routine acquisition-path logging or changing production I/O behavior; record the target result under M3.7.
- **Evidence:** Existing `io_bench` metrics run without networking; production does not expose snapshots. Output voltage alone cannot demonstrate continued sampling.
- **Proposed observation (2026-12-05; not implemented or authorized):** Build a separate, opt-in diagnostic image based on the current production networking path, reusing the existing `CONFIG_M2_BENCH_DIAGNOSTICS` ADC successful-sample and completed-filter-result counters. Expose bounded snapshots only on explicit serial request, outside the acquisition loop, with no routine sample logging or network/flash operations in the loop. Use an approved, safely wired ADC1 input with `median_length=1` and `average_length=1`; take snapshots before loss, at least twice while offline, and after recovery, checking that successful samples and completed results increase and tracking read errors. With the current empty I/O map, an approved temporary RAM-only diagnostic configuration would be needed; it must not overwrite stored configuration or drive an unknown output. Diagnostic firmware flash and any wiring or configuration changes require user approval. Count increases demonstrate progress over the measured intervals, not a hard real-time guarantee. Production firmware remains unchanged by default.

---

## M4 — MQTT I/O

Gate (PLAN §9): broker confirms QoS/retain; no output state topics; duplicate output updates harmless; reconnect flush sends latest inputs only; no stale retained cleanup; network outage preserves outputs and sampling; queue memory remains bounded.

### M4.1 MQTT transport: connection, availability, LWT
- **Status:** Implemented (2026-12-05; hardware verification pending)
- **Depends:** M3.1, M3.3, M0.3
- **Decisions:** C-013, P-015, P-018
- **Acceptance:**
  - `mqtt_client.h` API verified from the fetched component. Client starts only after IP acquired, uses stored settings, keepalive 30 s, automatic reconnect, clean session, bounded outbox/queues.
  - Retained QoS 1 last will `0` on `<P>availability`; `1` published (retained, QoS 1) after subscriptions are established; `0` on graceful shutdown when possible.
  - Callbacks copy/dispatch bounded data and never block on flash or acquisition.
  - With an actual broker (available tooling to be identified, not assumed): availability and LWT observed (T).
- **Verify at:** T
- **Evidence (2026-12-05):** **R:** pinned ESP-MQTT 1.1.0 header, documentation and source reviewed; SDK outbox behavior and provisional limits recorded in P-039/V-035. Worker waits for IP, establishes subscriptions before online, and attempts offline on graceful reboot. **H:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build && host_test/run.sh` passed; image `0x104990`, 49% of the 2 MiB app partition free; host suite 45/45 CTest entries. Initial host run failed to compile a fake `IoManager::flush` redefinition; fixed by faking `Acquisition::snapshot`. A later parallel activation returned 1 before running host tests; standalone rerun passed. **T:** not run; availability, LWT, graceful shutdown, broker connectivity and resource use remain pending. No flashing or credential/network changes.
- **Broker prerequisite (2026-12-05):** `timeout 4s mosquitto_sub -h 192.168.77.1 -p 1883 -q 1 -t 'home/iodev/node/availability' -d` received anonymous CONNACK 0 and QoS 1 SUBACK; it exited 124 at the observation timeout without receiving a value. This is a host-to-broker check, not device MQTT evidence. The board remains on the earlier firmware; MQTT settings were saved separately as recorded in M3.3.

### M4.2 Input publication
- **Status:** Implemented (2026-12-05; hardware verification pending)
- **Depends:** M4.1, M2.5, M1.3
- **Acceptance:**
  - ADC and digital inputs published as plain decimal strings on `<P><name>`, QoS 1, retained, on completed result passing strict threshold / debounced change.
  - Baseline advanced only on accepted publication; no enqueue of ordinary input history while disconnected; latest state kept in RAM; bookkeeping serialized and aware of connection generation.
  - Broker observation confirms topics, payload format, QoS and retain flag (T).
- **Verify at:** T
- **Evidence (2026-12-05):** **R:** worker polls bounded latest completed snapshots, keeping MQTT outside acquisition; one unacknowledged message per input and accepted-enqueue baseline tracking. Intermediate changes can be coalesced. **H:** same build and 45/45 host suite as M4.1; publication logic tests cover strict threshold, enqueue failure, in-flight ordering and reconnect; transport fake covers input flush and change while in flight. **T:** no broker observation or acquisition outage evidence; retained QoS and actual timing remain pending.
- **First-reading follow-up (2026-12-05, C-052):** **R:** snapshots mark digital inputs valid at startup and ADCs valid only after completed successful-sample blocks; read failures do not clear validity or replace completed values. **H:** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && idf.py build && host_test/run.sh` passed; firmware image `0x1049b0`, host suite 45/45 entries. After adding a zero-result filter-boundary case, `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` again passed 45/45. Core/runtime tests check partial blocks, invalid/failed samples, first valid zero and preservation after read failure; MQTT fake checks an unready ADC is not published while digital input is, then publishes the first zero despite a nonzero threshold. **T:** no flash or broker smoke test; first-reading behavior remains hardware-unverified.

### M4.3 Output subscriptions and dispatch
- **Status:** Implemented (2026-12-05; hardware verification pending)
- **Depends:** M4.1, M2.6
- **Decisions:** P-005, OQ-014
- **Acceptance:**
  - Explicit subscriptions (QoS 1) to each configured output topic; payload parsed as a strict decimal integer; invalid or out-of-range payloads rejected (logged, no clamp, no state change); no output state topic, no acknowledgement published.
  - Retained commands accepted on subscription; behavior (may override initial value) documented in `README.md`.
  - Duplicate updates harmless; outputs preserved across disconnection (T).
- **Verify at:** T
- **Evidence (2026-12-05):** **R:** configured outputs subscribed individually at QoS 1; bounded fragmented payload copied to worker, decimal validated and existing output path enforces range. Retained commands may override startup values; no state/ack publication. **H:** same build and 45/45 host suite as M4.1; parser and fake transport test valid fragmented input and invalid range. **T:** output actuation, retained commands and outage retention not tested.

### M4.4 Automatic flush after (re)connection
- **Status:** Implemented (2026-12-05; hardware verification pending)
- **Depends:** M4.2
- **Acceptance:**
  - After connection/reconnection the internal flush publishes the latest ADC and debounced digital values (not outputs), bypassing thresholds and updating the baseline for accepted publications, without losing concurrent updates.
  - Online (`availability = 1`) is published after subscriptions are established.
  - Reconnect flush sends latest values only; no stale replay observed (T).
- **Verify at:** T
- **Evidence (2026-12-05):** **R:** worker stops disconnected clients to clear old outbox before restarting; snapshots bypass thresholds on reconnect, with post-ack reconciliation for changes during flush even below threshold. **H:** same build and 45/45 host suite as M4.1; fake session exercises reconnect and fresh value, and logic tests cover a below-threshold concurrent change. **T:** no broker outage, retransmission, stale replay or fresh flush observed; M4.5 and M4.6 remain pending.
- **First-reading follow-up (2026-12-05, C-052):** **R/H:** invalid channels do not consume their pending flush; first valid zero is sent and the fake reconnect flushes a valid latest value while a never-ready second ADC remains unpublished. Build and 45/45 host results are recorded under M4.2 above. **T:** reconnect and ADC readiness await the broker smoke test.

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
- **Status:** Implemented
- **Depends:** M4.1
- **Decisions:** C-041
- **Acceptance:**
  - Fragmented MQTT messages (using the event's offset/total length fields, verified in the header) are reassembled into a bounded buffer; oversize or inconsistent fragment sequences are rejected without allocation proportional to the claimed size; maximum documented.
  - The caps are 8,192 bytes for JSON and 1,024 bytes for command text (C-041): a message whose `total_data_len` exceeds the cap is rejected before any buffer is allocated, and the buffer never grows beyond the cap.
  - Host tests for the reassembly logic; target test with a payload larger than one MQTT event chunk (T).
- **Verify at:** H + T
- **Evidence (2026-12-05, host-tested / target-built):** `. ~/.espressif/tools/activate_idf_v6.1.1.sh && host_test/run.sh` passed 47/47 CTest entries, including bounded fragment tests; `idf.py build` passed using the same activated SDK. Fragmented delivery on target remains pending.

### M5.2 Management worker and serialization
- **Status:** Implemented
- **Depends:** M5.1
- **Decisions:** P-016
- **Acceptance:**
  - A management worker task processes one operation at a time; a second request while busy gets a defined busy response; no blocking of the MQTT callback; no flash writes under I/O locks.
- **Verify at:** T
- **Evidence (2026-12-05, host-tested / target-built):** `host_test/run.sh` passed 47/47 entries and `idf.py build` passed after activating ESP-IDF v6.1.1; the transport fake exercises busy routing. Actual concurrency, saturation, heap and stack behavior remain pending on target.

### M5.3 Shared command processor
- **Status:** Implemented
- **Depends:** M3.3, M5.2
- **Decisions:** P-020, C-041
- **Acceptance:**
  - One set of handlers for `help`, `status`, `reboot`, `flush_all` reachable from the local console and from the MQTT `request` topic; `mqtt_get`, `mqtt_set`, `wifi_reset` are local-only and rejected over MQTT; responses return through the originating transport (not direct UART writes for MQTT requests); `OK` / `ERROR <reason>` format.
  - Malformed or unauthorized commands rejected; `status` shows no secrets.
  - Internal automatic flush does not go through the text parser.
  - MQTT `request` text is limited to 1,024 bytes excluding the terminator (C-041); longer requests are rejected before any reassembly allocation. ESP-MQTT's default buffer is 1,024 bytes (V-013), so requests near the limit can arrive fragmented (M5.1).
  - **QoS 2 for textual commands (C-014):** the device subscribes to `<P>request` at QoS 2 and publishes every response on `<P>response` at QoS 2, non-retained. Verified against a real broker by observation (subscription QoS granted, published QoS and retain flag of the response); the ESP-MQTT subscribe/publish API and event fields used are verified from the fetched headers first. If the broker downgrades QoS, that is reported rather than hidden.
- **Verify at:** T
- **Evidence (2026-12-05, host-tested / target-built):** `host_test/run.sh` passed 47/47 entries and `idf.py build` passed after activating ESP-IDF v6.1.1; shared commands, local-only rejection and flush tracking exercised on host.
- **Evidence (2026-12-05, hardware-verified, partial):** after authorized `idf.py -p /dev/ttyUSB0 flash`, a QoS 2 `mosquitto_pub` request containing `reboot` produced QoS 2 `response` payload `OK`. A new subscription to `response`, `config`, and `config/result` received no retained message within 3 s. The device's own subscription grants, other commands, and deliberate retained-request rejection remain pending.

### M5.4 `config/get` and `config/set`
- **Status:** Implemented
- **Depends:** M5.2, M1.6
- **Decisions:** C-025, C-027, C-040, C-041, C-043, C-046, P-015
- **Acceptance:**
  - Subscriptions at QoS 2; replies at QoS 2, not retained. `config/get` (empty payload) publishes stored normalized JSON on `config`; failures reported on `config/result`.
  - `config/set` validates (M1.5), persists (M1.6), and publishes `config/result` such as `{"success":true,"reboot_required":true}` or `{"success":false,"error":"..."}`; persistence failure reported explicitly; no automatic reboot; active configuration unchanged until reboot.
  - A `config/set` payload larger than 8,192 bytes is rejected with an error on `config/result` before parsing or allocating a buffer; `config/get` returns the stored normalized JSON (at most 8,192 bytes) including the effective `scan_interval_ms`.
  - Empty device can be configured remotely; invalid JSON leaves the prior stored config intact (T).
- **Verify at:** T
- **Evidence (2026-12-05, host-tested / target-built):** `host_test/run.sh` passed 47/47 entries and `idf.py build` passed after activating ESP-IDF v6.1.1; fake transport/storage exercises fragmented valid set, invalid-set preservation, get and next-boot load. The 16 KiB outbox bound was checked against the pinned enqueue/outbox source and maximum normal packet sizes; actual full-size delivery and NVS replacement remain pending on target.
- **Evidence (2026-12-05, hardware-verified, partial):** with anonymous broker `192.168.77.1:1883` and prefix `home/iodev/node/`, `mosquitto_pub -q 2` sent empty `config/get` and received `{"success":false,"error":"no stored configuration"}` on `config/result`. A set of `{"version":1,"scan_interval_ms":20,"pins":{}}` returned `{"success":true,"reboot_required":true}`; get returned `{"version":1,"scan_interval_ms":20,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{}}`. Sending `not json` returned a syntax error, and get returned the identical JSON both before and after the MQTT reboot. Replies were observed at QoS 2. Activation of the 20 ms setting and full-size/fragmented payloads remain unverified on target.

### M5.5 Reboot lifecycle
- **Status:** Implemented
- **Depends:** M5.3
- **Decisions:** C-010
- **Acceptance:**
  - `reboot` over MQTT sends its response and allows a bounded (documented) time for the QoS 2 exchange before restart; no indefinite wait; availability `0` published on graceful shutdown when possible.
  - After reboot the stored configuration is active (T).
- **Verify at:** T
- **Evidence (2026-12-05, host-tested / target-built):** `host_test/run.sh` passed 47/47 entries and `idf.py build` passed after activating ESP-IDF v6.1.1; fake transport exercises matching QoS 2 acknowledgement and 5 s timeout before reboot.
- **Evidence (2026-12-05, hardware-verified, partial):** `mosquitto_pub -h 192.168.77.1 -p 1883 -q 2 -t home/iodev/node/request -m reboot` produced `response OK`, followed by availability `0` and `1`; a subsequent get returned the same stored JSON. A new QoS 1 subscription to `availability` received retained `1`. The empty-pin test did not observe the active scan interval; post-reboot activation and timeout path remain pending on target.

### M5.6 Retained management request rejection
- **Status:** Implemented
- **Depends:** M5.3, M5.4
- **Decisions:** OQ-014
- **Acceptance:**
  - Retained requests delivered on subscription are detected (flag verified in the fetched ESP-MQTT event structure) and rejected without execution; device never publishes retained management messages.
  - Demonstrated against a broker with a deliberately retained request (T).
- **Verify at:** T
- **Evidence (2026-12-05, host-tested / target-built):** `host_test/run.sh` passed 47/47 entries and `idf.py build` passed after activating ESP-IDF v6.1.1; fake retained request is rejected without changing storage. Actual broker retained delivery and QoS/retain flags remain pending; MQTT 3.1.1 live-forwarded retained requests may have the retain flag cleared.

### M5.8 Build metadata `version` command
- **Status:** Implemented
- **Depends:** M5.3
- **Decisions:** C-053
- **Acceptance:**
  - `version` is available on the serial console and MQTT `request`/`response` path through the shared command processor.
  - CMake configuration captures `echo $(git describe --tags --always --dirty) $(date +%c)` from the source checkout and embeds the resulting one-line string in the firmware.
  - The command returns the embedded string unchanged and performs no runtime Git, clock, timezone or formatting work.
  - Help output lists `version`; malformed arguments are rejected using existing command rules.
- **Verify at:** H
- **Evidence (2026-12-09, host-tested / target-built):** `test_local_console` passed after adding shared and serial `version` coverage; the complete host suite passed 47/47 CTest entries. `idf.py reconfigure && idf.py build` and a subsequent `idf.py build` passed with ESP-IDF v6.1.1. Hardware execution was not performed.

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
- **Status:** Pending (partially prepared; paused for user-directed M6.7 draft)
- **Depends:** M5.7
- **Acceptance:** a written test plan (in-repo) listing each test, setup, steps, pass/fail criteria and where results are recorded; steps are executable by a person with the board and a broker.
- **Verify at:** R
- **Evidence (2026-12-05, reviewed, partial):** The user authorized preparing the main-workflow procedure before M5.7 (D-005). The real-I/O fixture procedure in README covers setup, checks, AP restoration and cleanup. At that point the real-I/O pass was blocked pending wiring confirmation. The user subsequently authorized the different divider fixture below; the remaining M6.1 plan coverage is pending.
- **Evidence (2026-12-05, host-tested / hardware-observed, partial):** A one-off host harness using `app_config::parse` accepted and normalized the documented D18/D19 JSON; README shell blocks passed `bash -n`. A read-only QoS 2 `config/get` at `192.168.77.1:1883` returned the previously recorded empty pin map with 20 ms scan, and a fresh QoS 1 availability subscription returned retained `1`. The broker listener also accepted a loopback availability subscription. No pin map, output command, outage, flash, or traffic-denial test was performed in this run. The running image's exact hash and the physical wiring remain unconfirmed; the stored map alone does not establish the active map.
- **Evidence (2026-12-05, hardware-observed, partial):** User confirmed `D19 -> 470 ohm -> D34 -> 100 ohm -> D23`, with D34 at the junction, and authorized the test. The saved original was `{"version":1,"scan_interval_ms":20,"pwm":{"frequency_hz":1000,"resolution_bits":10},"pins":{}}`. Using broker `192.168.77.1:1883` (loopback observer on the same broker), QoS 2 `config/set` stored D19 and D23 as digital outputs initially 0 and D34 as ADC with median/average lengths 1/1; `config/get` confirmed the normalized map, including 12 dB attenuation and threshold 0. An explicit MQTT `reboot` returned QoS 2 `OK`, followed by availability 0 then 1. No separate measurement before reboot established that the new map was inactive.
  - On the first pass, fresh retained QoS 1 D34 reads after D19 commands 0, 1, 0, 1, 0 were all `[0, 0, 0]`; the relative-pattern check failed. The original map was restored, rebooted and read back. The cause was not established.
  - On a repeat with the same map, fresh retained D34 readings for D19 commands 0, 1, 0, 1, 0 were respectively `[0, 0, 0]`, `[687, 681, 681]`, `[0, 0, 0]`, `[683, 688, 688]`, `[0, 0, 0]`, with D23 configured initially low and not commanded. The repeated relative pattern passed and provides physical I/O evidence of activation. A further command of 1 yielded `[0, 683, 683]`; an explicit `flush_all` returned `OK` and subsequent retained reads were `[668, 668, 668]`. The initial zero in that set and the first-pass failure remain unexplained; the command-to-publication delay was not measured.
  - With D19 last commanded high, `/global_folder/test_wifi/wifi_down.sh` and `wifi_up.sh` both exited 0; the loopback observer saw availability 0 then 1. The pre-outage median was 683; the first ADC publication after online was 661, and later fresh retained reads were `[688, 695, 695]`. These are consistent with the pre-outage high range, but no probe was available to verify D19 during the outage. This does not prove continuous sampling, output retention throughout the outage, or a stale-overwrite test with an independently changed offline input.
  - Cleanup restored the saved empty map via `config/set`, verified it with `config/get`, explicitly rebooted, and read back the same map after availability returned to 1. The AP listener at `192.168.77.1:1883` was reachable and reported retained availability 1. No flash, credential change, broker-only outage or retained-topic cleanup was performed; the ADC retained topic remains for the broker owner. The running image's exact flash hash was not independently verified. M4.5, M4.6, M5.7, continuous-sampling checks and untested M6 gates remain open.
- **Evidence (2026-12-05, hardware-verified, partial digital loopback):** With the same user-confirmed D19–470 ohm–D34–100 ohm–D23 wiring, D34 unconfigured, and no retained messages on the four test topics, two separate configurations were saved and read back over MQTT. Each used a 20 ms scan, one digital output initially 0 and the other pin as a digital input with `pull: none` and `debounce_scans: 2`; each was activated by an explicit MQTT reboot. For D19 output (`chain_d19out_1205`) to D23 input (`chain_d23in_1205`), startup published 0 and non-retained QoS 1 output commands `1, 0, 1, 0` each produced the corresponding live and fresh retained QoS 1 input values `1, 0, 1, 0`. The reverse configuration, D23 output (`chain_d23out_1205`) to D19 input (`chain_d19in_1205`), produced the same startup 0 and matching live and retained `1, 0, 1, 0` sequence. Commands used `mosquitto_pub` and observations used `mosquitto_sub` against `192.168.77.1:1883`; fresh subscriptions checked the retain flag. The saved empty map was restored, rebooted and read back. No independent voltage, debounce timing, outage or D4 check was performed; the input topics remain retained at 0 for the broker owner, and full task gates remain open.

### M6.2 Power-cycle and interrupted-write tests
- **Status:** Pending
- **Depends:** M6.1
- **Decisions:** C-043, OQ-016, V-005, V-018
- **Acceptance:** the storage policy is confirmed (C-043) but the power-loss behavior is **not known in advance and is determined here**: interrupted replacements (power removed at varying points during the `nvs_set_blob` / `nvs_commit` of an 8,192-byte replacement, plus repeated plain power cycles) are tested; for every run the outcome is recorded: the old valid configuration, the new valid configuration, or the safe empty fallback with management access and the stored data preserved; no outcome is promised in advance; write failures are reported; the V-005/OQ-016 power-loss question is answered from the recorded evidence.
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
- **Acceptance:** maximum filter sizes (N=255, M=65535), N=M=1, malformed/oversize MQTT payloads, malformed commands and JSON behave as specified, including the 8,192/8,193-byte JSON and 1,024/1,025-byte command boundaries (C-041), `scan_interval_ms` rounding (7, 10, 15, and 10.5 reading as 10; C-038) and numeric truncation (3.9, 1e2) and saturation (`1e999`) handling (C-040) through the real MQTT path; scan overruns measured under load (T).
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
- **Status:** Pending (early draft prepared; target and release coverage pending)
- **Depends:** M6.6
- **Acceptance:** `README.md`/docs cover commissioning, JSON schema with examples, MQTT topic contract, command syntax, electrical limits (3.3 V logic, ADC range, strapping pins, startup states), recovery procedures, known limitations (including the 10 ms scan-interval granularity and the round-up rule, C-038; the name and size limits, C-039, C-041; the reserved boot-strap pins and the `D4` policy, C-042) and the retained-output behavior; each example validated against the implementation.
- **Verify at:** T
- **Evidence (2026-12-05, reviewed / host-tested, partial):** The user requested the draft before M6.6 (D-006). `docs/operator-guide.md` documents the current serial commands, MQTT contract, schema, worked sequence, electrical limits and recovery; README links it and describes the confirmed divider, the earlier mixed results and the separately authorized timestamped ADC follow-up. Reviewed examples against the console, settings, configuration, board and MQTT implementation. A session-only C++ harness compiled `components/app_config/app_config.cpp` against the real cJSON and accepted the guide's complete JSON and README divider map; a session-only Python checker ran `bash -n` on 12 guide/divider shell blocks (5 guide and 7 README). `ctest --test-dir host_test/build --output-on-failure -R '^(test_local_console|test_mqtt_settings|test_wifi_credentials|test_config|test_mqtt_logic|test_mqtt_transport)$'` passed 6/6 existing entries; `git diff --check` passed. No firmware, SDK, target state, network or credentials were changed. **Hardware-verified:** prior evidence is linked, but neither the complete guide workflow nor the new timestamped follow-up was run; the latter awaits separate authorization. M6.6, M6.7 target acceptance and the M6.8 final gate remain open.

### M6.8 Final gate review
- **Status:** Pending
- **Depends:** M6.1–M6.7
- **Acceptance:** all gates M0–M6 re-checked on the real target with recorded evidence; remaining deviations and limitations listed; every task is `Verified` or has a stated reason.
- **Verify at:** T
- **Evidence:** —

## Companion tool — `tools/configtool`

### CT.1 Offline model, editor, and MQTT management
- **Status:** Implemented (2026-12-06; host-checked, hardware and broker integration pending)
- **Depends:** Firmware schema and management contract reviewed from merged PR #1 and firmware baseline `7655d9f`.
- **Acceptance:** Python 3.11+ model with deterministic serializer, firmware-aligned board/schema validation, Qt Widgets editor, Paho MQTT 2.x management operations, fake transport tests, and setup documentation under `tools/configtool/`.
- **Evidence (2026-12-05, evidence level H):** Added `tools/configtool/controller_config/{board.py,config.py,mqtt_client.py,window.py}`, package metadata, README, and headless tests. `python3 -m compileall -q controller_config tests` and `python3 -m py_compile controller_config/*.py tests/*.py` passed. A local pytest-compatible harness ran all 8 test functions successfully, covering normalization, attenuation, malformed/oversized/duplicate/unknown JSON, board restrictions, names, PWM boundaries and channel limit, deterministic round-trips, exact topics/QoS/non-retention, shared result replies, delayed replies, and Unknown timeout/disconnect handling. `git diff --check` passed.
- **Not run:** `python3 -m pytest -q` because pytest is not installed; PySide6 is present only with QtCore in this environment, so QtWidgets launch was not executable. No broker simulator or physical ESP32 acceptance was run.
- **Follow-up evidence (2026-12-06, evidence level H):** `_function_changed` converts string data returned by `QComboBox.currentData()` back to `Function` before accessing `.value`. `python3 -m compileall -q controller_config tests`, `python3 -m py_compile controller_config/*.py tests/*.py`, `git diff --check`, and a direct enum-normalization assertion all passed. This covers PySide/Qt builds that unwrap `str`-backed enums.
- **Follow-up evidence (2026-12-06, evidence level H):** Paho MQTT 2.x subscription reason codes are normalized through their `.value` attribute instead of `int(reason_code)`. Subscription acknowledgments are also matched by MQTT message ID rather than pending-set order, preventing multiple subscriptions from being associated with the same topic. Python compilation and `git diff --check` passed; pytest and broker integration remain unavailable here.
- **Follow-up evidence (2026-12-06, evidence level H):** MQTT operations now retarget the active protocol from the current base path and station fields immediately before each read, save, or reboot. The regression sequence read from `node1`, change to `node2`, then save was executed with a fake transport and published the save to `node2`; Python compilation and `git diff --check` passed.
- **Follow-up evidence (2026-12-06, evidence level H):** Broker host and station are now editable QComboBox history fields backed by QSettings. Histories are newest-first, unique, and capped at 10; hosts are recorded only after a successful MQTT connection, while stations are recorded for validated read/send/reboot actions. The history helper regression checks passed.
- **Follow-up evidence (2026-12-06, evidence level H):** Base path now uses the same editable QComboBox/QSettings history behavior as Station: newest valid value first, unique, capped at 10, preselected on startup, and recorded only for validated read/send/reboot actions. Python compilation and `git diff --check` passed.
- **Follow-up evidence (2026-12-06, evidence level H):** Read stored config now has a 5-second Qt timer. The MQTT management group is disabled while waiting; on timeout the protocol operation is cleared, the group is re-enabled, and the status reports the timeout. The protocol can start a new operation after timeout; compilation and direct tests passed.
- **Follow-up evidence (2026-12-06, evidence level H):** The same 5-second timer and disabled MQTT management group now cover send confirmation and reboot response waits. Timeout messages identify the operation, clear the pending protocol operation, and re-enable the controls without retrying; compilation and direct MQTT tests passed.
