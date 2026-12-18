# Engine Findings Ledger

Plain-English record of real engine bugs, crashes, and edge cases caught by our automated test suite (`jookoi-fallout2-testrunner`, `npm run test:ce`).

This document answers three questions at a glance:
1. **What actually broke** for a player or modder?
2. **Is it still broken in upstream `fallout2-ce/fallout2-ce`**, or was it only on our fork?
3. **Is it already fixed and covered by a regression test?**

## Quick Overview

| ID | Plain-English Problem | Upstream `fallout2-ce` | This Fork (`test-agent`) | Action |
|---|---|---|---|---|
| **EF-001** | Calling `set_dynamite_damage`, `set_plastic_damage`, or `set_explosion_max_targets` crashes the game immediately (`0xE06D7363`). | **Still broken** | **Fixed & verified** (`5b362ff7`) | Ready for upstream PR |
| **EF-003** | Turning on the Poisoned (`1`) or Radiated (`2`) HUD tag from a script did nothing on a healthy player and reported inactive. | **Still missing** | **Fixed & verified** (`5b362ff7`) | Upstream PR candidate |
| **EF-002** | Entering a town flooded `test_agent` logs with ~9,600 identical perception lines. | **Not applicable** (`test_agent` is fork-only) | **Fixed & verified** (`b5c77a7a`, down to ~60-120 lines) | Historical reference |
| **EF-005** | Equipping a weapon on the player inside `HOOK_ONDEATH` freezes combat permanently. | **Still broken** | **Open** (avoided in tests via `HOOK_COMBATTURN`) | Investigate / upstream bug |
| **EF-004** | `set_xp_mod` rounds half-values to even (`15 * 1.5 = 22`, `13 * 1.5 = 20`). | **Not applicable** (fork parity feature) | **Documented** | Check sfall rounding if upstreamed |

---

## EF-001: Explosives tuning opcodes crash the game immediately

- **Origin (`fallout2-ce/fallout2-ce`):** Still broken (unfixed upstream)
- **This fork (`test-agent`):** Fixed & verified in `5b362ff7`
- **Upstream PR candidate:** Yes (pure CE fix, zero `test_agent` code)

**What happened:** Whenever a mod script called `set_dynamite_damage`, `set_plastic_damage`, or `set_explosion_max_targets`, the game crashed immediately with an unhandled C++ exception (`0xE06D7363`, `test-agent-crash.dmp`).

**Why it happened:** In `src/sfall_opcodes.cc` (`op_explosions_metarule`), `metarule2_explosions` is a value-returning opcode, so the SSL compiler always emits a stack `POP` after calling it. Every other case pushed `0` onto the script stack, but those three cases forgot to, underflowing the script VM stack and crashing the process.

**How it was fixed & tested:** Added `programStackPushInteger(program, 0)` to all three cases (and `default:`). Covered by `specs/fork-features/gl_f2ce.ssl` (`run_combat_range_setup`), which calls all three and verifies `get_explosion_damage(51)` returns `[30, 50]` with zero crashes.

---

## EF-002: Town perception polling flooded `test_agent` logs

- **Origin (`fallout2-ce/fallout2-ce`):** Not applicable (`test_agent` exists only on this fork)
- **This fork (`test-agent`):** Fixed & verified in `b5c77a7a` (historical reference)

**What happened:** Simply walking into Klamath Downtown produced ~9,600 identical `hook: 23` (`HOOK_WITHINPERCEPTION`) lines in `session.jsonl`, making logs and the live viewer unreadable.

**Why it happened:** Fallout 2 itself polls `objectWithinPerception` (`src/combat_ai.cc:3875-3892`) on every NPC's AI tick. Real mod scripts need the hook to run on every poll (for dynamic sneak/disguise overrides), so the engine hook itself must not be throttled. The bug was that `test_agent` forwarded every unchanged poll over TCP even when no mod script was listening (`scripts: 0`).

**How it was fixed & tested:** Added edge-triggered dedupe in `shouldEmitHookToTestAgent()` (`src/sfall_script_hooks.cc`) keyed by `(watcher, target, perception type)` and reset on map or elevation change. Telemetry now fires on first sight, whenever someone enters or leaves perception range, or whenever a mod script is actively hooked (`scriptCount > 0`). Klamath Downtown dropped from ~9,600 lines to ~60-120 lines.

---

## EF-003: Poisoned and Radiated HUD tags ignored script calls (`S2-06`)

- **Origin (`fallout2-ce/fallout2-ce`):** Still missing (upstream CE only supports custom tags `>= 5` in `show_iface_tag`/`hide_iface_tag`)
- **This fork (`test-agent`):** Fixed & verified in `5b362ff7`
- **Upstream PR candidate:** Yes (pure CE/sfall-parity fix, zero `test_agent` code)

**What happened:** Calling `show_iface_tag(1)` (Poisoned) or `show_iface_tag(2)` (Radiated) on a healthy player did nothing on screen, and `is_iface_tag_active(1)` / `(2)` kept returning `0`.

**Why it happened:** `op_show_iface_tag` and `op_hide_iface_tag` called `dudeEnableState` / `dudeDisableState` (`src/critter.cc:1185-1243`), which ignored `DUDE_STATE_POISONED` and `DUDE_STATE_RADIATED` via `default: return;`, while `op_is_iface_tag_active` only checked actual poison/radiation stats (`dudeHasState`).

**How it was fixed & tested:** Added `gManualPoisonedTag` and `gManualRadiatedTag` in `src/interface.cc` (reset on game/interface reset), wired them into `indicatorBarRefresh`, `interfaceTagShow`, `interfaceTagHide`, and `interfaceTagIsActive`, and routed tags `1` and `2` in `src/sfall_opcodes.cc` to those helpers. Covered by 4 assertions in `specs/fork-features/gl_f2features.ssl`.

---

## EF-004: `set_xp_mod` uses round-half-to-even (`std::lrintf`)

- **Origin (`fallout2-ce/fallout2-ce`):** Not applicable (`set_xp_mod` is a fork sfall-parity addition)
- **This fork (`test-agent`):** Documented (`src/stat.cc:979`)

**What it means:** With `set_xp_mod(150)`, granting `15` XP awards `22` (`22.5` rounded to the nearest even integer), while granting `13` XP awards `20` (`19.5` rounded to `20`). Documented here so tests and modders know the exact rounding rule.

---

## EF-005: Equipping a weapon inside `HOOK_ONDEATH` freezes combat

- **Origin (`fallout2-ce/fallout2-ce`):** Still broken (unfixed upstream)
- **This fork (`test-agent`):** Open limitation (worked around in tests)

**What happens:** If a mod script calls `wield_obj_critter(dude_obj, weapon)` inside a `HOOK_ONDEATH (6)` callback while the player's attack/death animation is still finishing, the combat animation queue deadlocks and the game stays stuck on `screen: "combat"` forever without ever returning to the player's turn.

**Workaround:** Defer player weapon swaps to `HOOK_COMBATTURN (27)` at the start of the player's next turn.
