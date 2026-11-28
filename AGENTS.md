# AGENTS.md — instructions for coding agents

Permanent, project-specific rules. They apply to every task. If a rule here conflicts with a direct instruction from the user in the current session, follow the user and record the deviation in `DECISIONS.md`.

## 1. Source of truth and document roles

| File | Role |
|---|---|
| `PLAN.md` | **Authoritative specification.** Read-only for agents: never edit it. |
| `DECISIONS.md` | Confirmed decisions, provisional defaults, open questions, deviations. |
| `TASKS.md` | Implementation backlog with task IDs, dependencies, acceptance criteria and status. |
| `README.md` | Environment, build/test/deploy instructions (verified vs. pending). |
| `AGENTS.md` | This file. |

Precedence: user instruction in session > `PLAN.md` **Required** items > `DECISIONS.md` > `PLAN.md` **Default** items > everything else. If two documents contradict each other, stop, report the contradiction and ask; do not pick silently.

## 2. Before starting any task

1. Read `PLAN.md` (the whole file on first contact with the repository; afterwards at least every section the task touches), `TASKS.md` and `DECISIONS.md`. Do not skip this even if you remember them.
2. Work on **one task ID** from `TASKS.md` at a time, in milestone order (M0 → M6). Do not start a task whose dependencies are not `Implemented`/`Verified` as the task states.
3. Check the task's "Decisions" line. If it references an open question or an unconfirmed provisional default, ask the user before implementing the affected part, or implement only what the plan explicitly allows to proceed provisionally, and say so.
4. Set the task to `In progress` in `TASKS.md` before editing code.
5. State the acceptance criteria you are going to satisfy and how each will be checked.

## 3. Environment baseline

- Host: Linux. Target: ESP32 (classic ESP32-WROOM-32, 30-pin dev board), chip identity pending physical verification.
- **ESP-IDF v6.1.1 is the pinned baseline** (`DECISIONS.md` D-001). Do **not** install, upgrade, downgrade or switch ESP-IDF, toolchains, or any other software without explicit user approval. Do not install packages to make a build pass; report what is missing.
- ESP-IDF v6 moved several former core components out of the SDK into the IDF Component Manager (ESP-MQTT → `espressif/mqtt`, cJSON → `espressif/cjson`, Wi-Fi provisioning → `espressif/network_provisioning`; see `DECISIONS.md` D-002). Never assume a v4/v5 header, component name, Kconfig symbol or API exists. Never add a dependency that is not recorded in `DECISIONS.md`.
- Dependency versions must be pinned and `dependencies.lock` kept in the working tree (not git-ignored) for the user to commit. `managed_components/` is never committed.
- Native ESP-IDF + C++ only. **No Arduino** (core, libraries or `arduino-esp32` component). No third-party frameworks unless recorded as a decision.
- Do not flash, erase, or otherwise change a connected device unless the task or user asks for it. `erase-flash` destroys Wi-Fi credentials and stored configuration: always ask first. Never drive pins on a board whose wiring is unknown.

## 4. Verify SDK APIs; do not rely on memory

For every ESP-IDF or managed-component API you use:

1. Open the **installed header** (`$IDF_PATH/components/...`, or `managed_components/<name>/` after the dependency is resolved) and confirm the symbol, signature, enum values, threading notes and Kconfig names.
2. Cross-check against the official documentation for **v6.1.1** (installed `docs/` tree in the SDK, `docs.espressif.com` for the matching version). Do not use v5.x or `latest`/master documentation as authority.
3. Prefer the specific `esp_driver_*`, `esp_adc`, `esp_wifi`, `esp_netif`, `esp_event`, `nvs_flash`, `console` components with explicit `REQUIRES`/`PRIV_REQUIRES` over umbrella components or legacy headers.
4. Use SDK examples as references, not as authority, and do not copy example code that carries unrelated behavior.
5. When something cannot be verified (e.g. a managed component not yet fetched), say so in the task notes and in your report; do not guess.

Record non-obvious verified facts (limits, behavior, gotchas) in `DECISIONS.md` or in a short comment where the code depends on them.

## 5. Engineering principles (from PLAN.md §1, §8, §10)

- **Local I/O is independent of the network.** Sampling and outputs keep running during Wi-Fi/MQTT loss. Outputs keep their current value on network loss.
- **Keep acquisition clean.** No network, flash or verbose logging in the periodic acquisition path; no dynamic allocation there (allocate at initialization); bounded memory and queues everywhere; no unbounded catch-up bursts.
- **Validate before narrowing or allocating.** Check ranges on the wide type first, reject (never clamp) invalid input, prevent overflow and division by zero, use widened arithmetic for sums, comparisons and interval calculations.
- **Reject whole invalid configurations**; never modify the previous valid stored configuration on failure.
- **Native first, thin glue.** Use ESP-IDF drivers, FreeRTOS, `esp_console`, native provisioning and ESP-MQTT. Add only thin coordination code; do not recreate protocols.
- **No unnecessary abstraction.** No HAL, no generic framework, no interface with a single implementation unless it is a clear test boundary (PLAN §10.4). Component boundaries do not imply separate tasks.
- **Explicit concurrency.** Define ownership and synchronization for every shared object (queues or short locks). Never hold an I/O lock across network or flash operations. MQTT callbacks copy/dispatch bounded messages and never block. Do not pin tasks to cores without measured evidence.
- **Check every SDK return value.** Use RAII for C++ resources where appropriate. Failed ADC samples are never treated as valid zero readings.
- **Secrets.** Never log or print passwords, tokens, credential-bearing URIs, or full sensitive arguments. Never place credentials, keys, `sdkconfig` with secrets, or machine-specific paths in tracked files. Wi-Fi credentials stay SDK-managed.
- **Logging.** Standard ESP-IDF logger; event-oriented, not data-oriented (PLAN §7). Tags: `APP, BOARD, WIFI, NET, MQTT, CFG, CMD, IO, ADC, GPIO, PWM`. Rate-limit repeated errors.
- Match the style of surrounding code: naming, comment density, idiom. Prefer small reviewable changes.

## 6. Scope control

- Implement only what the selected task and `PLAN.md` require. Do not add features, options, commands, topics, config fields, or "nice to have" behavior.
- The out-of-scope list in `PLAN.md` §11 is binding (no Arduino, custom provisioning, web portal, REST, Bluetooth application interface, static IP, runtime pin reconfiguration, JSON patches, output feedback, remote logging, offline history, hard real-time claims, etc.).
- If you believe something outside the task is needed, stop and ask or add a proposed task/open question to `TASKS.md`/`DECISIONS.md`. Do not do it opportunistically.
- Any new decision, deviation, or choice among alternatives is recorded in `DECISIONS.md` with date, rationale and status (`Confirmed` only if the user confirmed it; otherwise `Provisional`).
- Do not refactor unrelated code or reformat files you are not changing.

## 7. Testing and verification

- Keep the build and all existing tests runnable after every change.
- Pure logic (filters, debounce, threshold, validation, normalization, board mapping, config logic) is tested on the **host** without hardware dependencies. Mock only at clear boundaries (e.g. storage), not via a general HAL.
- Hardware behavior (GPIO, ADC, LEDC, Wi-Fi, MQTT, NVS persistence, timing, memory) is verified **on the target**.
- Each task's acceptance criteria are the minimum tests. Add tests for edge cases named in `PLAN.md` (e.g. N=254→255, N=256/0/negative rejected, M=65535 without overflow, M=0/65536 rejected, strict threshold equality, exact block boundaries).
- Use three distinct evidence levels in all reports and in `TASKS.md`:
  1. **Reviewed** – read/reasoned only, nothing executed.
  2. **Host-tested / target-built** – tests passed on host and/or firmware compiled.
  3. **Hardware-verified** – executed on the real ESP32 board, with the observed output or measurement.
- A host test never counts as hardware validation. A successful build never counts as a passing test.

## 8. Honest reporting

- Report exactly what was run, with the command and the result. If a test failed, was skipped, flaky, or could not be run, say so plainly with the output.
- Never invent test results, measurements, timings, heap/stack figures or hardware observations. If you did not measure it, do not state a number.
- Never mark a task `Implemented` or `Verified` for work that was not performed. Never describe unverified behavior as working.
- Report ambiguities, contradictions and surprises in `PLAN.md` or the SDK as soon as you find them.

## 9. Updating the project records (required after every task)

Before declaring a task finished:

1. Update `TASKS.md`: status (`Pending` → `In progress` → `Implemented` → `Verified`), a dated evidence note (commands run, results, evidence level), and any follow-up tasks discovered.
   - `Implemented`: code exists and builds/host tests pass; hardware-dependent acceptance criteria not yet exercised on target.
   - `Verified`: **every** acceptance criterion was demonstrated at the evidence level the task requires, and the evidence is recorded.
2. Update `DECISIONS.md`: new decisions, changed status of provisional defaults, answered open questions, verified SDK facts.
3. Update `README.md` when build, test, flash or usage steps change; mark steps `Verified` only after you ran them.
4. Keep protocol/schema examples, test instructions and the decision log consistent with the code.

## 10. Git and hygiene

- **Agents never commit**; only the user performs Git commits. Where a task requires a file to be "tracked-ready", it must exist in the working tree, not be matched by `.gitignore`, and be listed in the task report so the user can commit it. Never force-push, rewrite history, stage on the user's behalf, or touch `PLAN.md`.
- Do not create empty placeholder directories or stub components. Create a component when a task needs it.
- Build output, `sdkconfig`, `managed_components/`, editor/machine-specific files and secrets must stay git-ignored (see `.gitignore`). `sdkconfig.defaults`, `dependencies.lock`, partition tables and component manifests (`idf_component.yml`) must remain un-ignored so the user can commit them.

## 11. Definition of done (per task)

- [ ] Dependencies and decision prerequisites checked
- [ ] Every acceptance criterion has a recorded check at the required evidence level
- [ ] SDK APIs verified against installed v6.1.1 headers and docs
- [ ] Build and existing tests still pass (or failures reported)
- [ ] No scope expansion, no Arduino, no unnecessary abstraction
- [ ] No secrets or machine-specific paths introduced
- [ ] `TASKS.md`, `DECISIONS.md`, `README.md` updated honestly
- [ ] Report to the user lists what was done, what was run, what was *not* verified, and open questions
