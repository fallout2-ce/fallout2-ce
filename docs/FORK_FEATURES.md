# Fork Features Registry

Master registry of features added in `jookoi-fallout2-ce-forked` beyond upstream `fallout2-ce/fallout2-ce`.

For sfall parity fixes, see [SFALL_SYNC.md](SFALL_SYNC.md). For the `--test-agent` wire format, see [PROTOCOL.md](PROTOCOL.md).

## Portability Tags

- **`dev-only`**: inert unless explicitly enabled by CLI test flags. Never affects normal gameplay or save behavior.
- **`sfall-parity`**: tracked in [SFALL_SYNC.md](SFALL_SYNC.md). Matches sfall behavior so standard sfall mods run unmodified.
- **`fork-exclusive`**: new engine capabilities beyond both upstream CE and sfall. Mods that adopt these become fork-dependent.

## Entry Schema

Every new feature added to this fork must add or update an entry here with:
1. Name, category, and portability tag
2. Use case and rationale
3. Interface / spec (flags, config keys, commands, or SSL signatures)
4. How it was added (touched files and isolation boundary)
5. Verification (test script, spec, or probe)

---

## Implemented Features (`test-agent` branch)

### 1. Test Agent Core & JSON-Lines IPC
- **Category:** CLI / IPC (`test-agent`)
- **Portability:** `dev-only`
- **Use case:** Lets external drivers (`jookoi-fallout2-testrunner`, AI agents, Playwright) observe and drive a live Fallout 2 mod without modifying the mod.
- **Interface:** `--test-agent=<port>`. Connects to `127.0.0.1:<port>` and speaks the protocol in [PROTOCOL.md](PROTOCOL.md).
- **How it was added:** Core implementation in `src/test_agent.h` and `src/test_agent.cc`. Hooked into startup/shutdown in `src/main.cc`, ticker loop in `src/input.cc`, and linked with `ws2_32` and `dbghelp` in `CMakeLists.txt`. All hooks guard on `testAgentIsActive()`.
- **Verification:** Verified in `jookoi-fallout2-testrunner` (`tools/f2.ts`, story routes `01-elko-cassidy-corben.json` and `02-elko-doctor-feng.json`).

### 2. Background, Non-Focusing, Detached-Input Mode
- **Category:** Window & Input (`test-agent`)
- **Portability:** `dev-only`
- **Use case:** Runs unattended test sessions behind other windows (or completely hidden) without stealing OS focus, warping the real cursor, or colliding with a second running game instance.
- **Interface:** Active automatically with `--test-agent=<port>`. Add `--test-window=hidden` to keep the window off-desktop and muted. Send `{"cmd":"loaded"}` once loaded to drop `WS_EX_NOACTIVATE`.
- **How it was added:**
  - Focus/input isolation: `src/input.cc`, `src/input.h`, `src/dinput.cc` (replaces real mouse reads with `testAgentGetMouse`, drops real SDL input events, keeps synthetic `enqueueInputEvent` keys, skips `SDL_WarpMouseInWindow`).
  - Non-activating window creation: `src/svga.cc` (`testAgentShowWindow`, `testAgentHidesWindow`).
  - Multi-instance unlock: `src/win32.cc` (skips `GNW95MUTEX`) and `src/window_manager.cc` (skips window-title mutex).
  - Auto-skip movies: `src/test_agent.cc` sends `KEY_ESCAPE` when `gameMovieIsPlaying()` becomes true and forces `skip_opening_movies=2`.
  - Popup suppression: `src/dbox.cc` forwards modal message box text to `testAgentHandlePopup` instead of blocking on UI.
- **Verification:** Verified on Windows with concurrent desktop work and multiple game instances (`FINDINGS.md` F003).

### 3. Map & World-Map Observation (`observe`, `point`, `toward`, `center`)
- **Category:** State Inspection (`test-agent`)
- **Portability:** `dev-only`
- **Use case:** Gives an AI driver compact text telemetry of player status, nearby objects, walking step counts, screen click coordinates, combat hostility/side, and world-map locations without relying on token-heavy screenshots.
- **Interface:** `observe`, `point`, `toward`, `center` commands in [PROTOCOL.md](PROTOCOL.md).
- **How it was added:** `src/test_agent.cc`, plus read helpers in `src/game_mouse.{cc,h}`, `src/game_dialog.{cc,h}`, and `src/worldmap.{cc,h}`. Read-only with respect to game rules (actions still go through synthetic cursor and keys).
- **Verification:** Verified on Mutants Rising (`DAYtown.map`, Elko routes, world map travel).

### 4. Structured Engine Telemetry & Crash Dumps
- **Category:** Observability (`test-agent`)
- **Portability:** `dev-only`
- **Use case:** Proves what the engine actually did (script procedures, global variable writes, door toggles, combat turns/attacks/flees, script errors) rather than guessing from UI text, and captures `test-agent-crash.dmp` on unhandled faults.
- **Interface:** Async `monitor`, `dialog`, `float`, `popup`, `issue`, `event`, and `crash` messages in [PROTOCOL.md](PROTOCOL.md).
- **How it was added:** Instrumentation callbacks in `src/display_monitor.cc`, `src/text_object.cc`, `src/dbox.cc`, `src/debug.cc`, `src/scripts.cc`, `src/proto_instance.cc`, `src/game.cc`, `src/combat.{cc,h}`, `src/combat_ai.cc`, and SEH minidump handler in `src/test_agent.cc`.
- **Verification:** Verified in `jookoi-fallout2-testrunner` spec assertions (`expect.event`) and `FINDINGS.md` issue capture.

### 5. Live SSL Eval & Isolated Test Setup (`eval`, `teleport`, `speed`, `slot`, `screenshot`)
- **Category:** Test Harness Control (`test-agent`)
- **Portability:** `dev-only`
- **Use case:** Compiles and executes arbitrary SSL snippets inside a running game (`@eval` return channel), jumps to a map/tile for isolated handler checks, scales game speed up to 1000% (auto-paused to 100% during clicks), manages quick-save checkpoint slots, and captures PNG failure screenshots.
- **Interface:** `eval`, `teleport`, `speed`, `slot`, `screenshot` commands in [PROTOCOL.md](PROTOCOL.md).
- **How it was added:** `opDebugMessage` intercept in `src/interpreter_extra.cc` (`testAgentHandleDebugMessage`), quick-slot setter in `src/loadsave.{cc,h}`, PNG writer via `lodepng` in `src/test_agent.cc`.
- **Verification:** Verified by `tools/f2.ts`, `tools/spec.ts`, and `tools/probe-*.ts` in `jookoi-fallout2-testrunner`.

---

## Planned Features (Phase 2+)

Tracked for implementation after Phase 1 (Tier 1 sfall parity):

- **Deep State API (`read_state` / `write_state`):** direct JSON read/write for `GVAR`, `MVAR`, `LVAR`, critter stats/skills/perks/traits/inventory, party roster, Pip-Boy quests, and active timers.
- **Custom Character Builder:** direct test-mode setup of SPECIAL, traits, and tag skills without UI clicking.
- **Dialog & Transition Fast-Path:** test-mode toggle to skip dialog fades, talking-head animations, and screen transitions.
- **Script Branch Trace (`opIf`):** stream `(script, pc_offset, direction)` aligned with `scanner.js` offsets for guided crawl coverage.
- **UTF-8 Telemetry:** preserve non-ASCII bytes in `monitor`, `dialog`, and `float` feeds.
- **Structured `script-error` Events:** emit `opcode`, `script`, `proc`, `pc`, and `message` for exact automated issue classification.
- **Optional Determinism Mode:** seeded RNG (`randomSeedPrerandom` + array shuffle) and optional virtual clock for replayable parity checks.

---

## Phase 2: Direct State Inspection, Character Setup & RNG Seeding

- **Name & category:** `test-agent` protocol v2 commands (`hello`, `get_gvar`/`set_gvar`, `get_mvar`/`set_mvar`, `get_stat`/`set_stat`, `get_skill`, `get_perk`, `get_traits`/`set_traits`, `seed_rng`)
- **Portability tag:** `dev-only` (completely inert unless `--test-agent=<port>` is passed)
- **Use case & rationale:** Eliminates fragile SSL `@eval` compilation for routine state queries, enables direct extreme-build character setup, and provides deterministic PRNG seeding for parity tests.
- **Spec / interface:** JSON-lines commands documented in `docs/PROTOCOL.md` (Phase 2 Commands).
- **How it was added:** Self-contained in `src/test_agent.cc` (`testAgentHandleCommand`), calling existing CE state APIs (`game.h`, `map.h`, `stat.h`, `skill.h`, `perk.h`, `trait.h`, `random.h`).
- **Verification:** Clean build of `fallout2-ce.exe` (`out/build/windows-x64/Debug/fallout2-ce.exe`).
