# sfall audit, 2026-12-17

The fork does **not** have everything sfall has. This compares source code on both sides, not the docs.

## How "everything is done" got claimed

1. A session was given the list of open items with "we're also going to implement all of these". It was a docs session and marked them `planned`.
2. The implementing agent then reported "That closes out every single **unwired** item from today's review" (`f8a55de7`). Unwired meant code that existed but was never called. It did not mean missing features.
3. Later sessions were told the engine had "full parity" and took it as given.

Two things made it worse:

- The list of missing hooks had 4 entries and left out the four `HEX*BLOCKING` hooks.
- "Implemented" meant the name was registered. Nobody compared bodies with sfall.

## What was checked

| Check | Method | Coverage |
|---|---|---|
| Opcodes, metarules, hooks by name | scripted diff of the registration tables | all |
| Behaviour of functions the fork added | read both bodies | the ones listed below |
| Behaviour of functions upstream CE already had | not checked | none |
| sfall engine fixes and `ddraw.ini` settings | quick sweep only (see notes below) | assessed, not implemented |
| Virtual file system (`sfall_filesystem.cc`), fake perks and traits (`sfall_perks.cc`) | compared with `FileSystem.cpp` and `Perks.cpp` + unit tests | compared and fixed |

## Added by the fork but behaving differently

| What | Difference | State |
|---|---|---|
| `apply_heaveho_fix` | Empty function | fixed |
| `set_map_enter_position`, `get_map_enter_position` | Used the map header, sfall uses the pending entry location | fixed |
| `HOOK_DEATHANIM1` | The returned weapon did not affect the picked animation | fixed |
| `set_hit_chance_max` | Capped at 100 (sfall 999), kept the base modifier | fixed |
| `set_base_hit_chance_mod` | Cleared the per-critter modifiers | fixed |
| `set_critter_hit_chance_mod` | Capped at 100 | fixed |
| `set_quest_failure_value` | Held one quest only | fixed |
| `set_xp_mod` | Truncated, sfall rounds | fixed |
| `add_trait` | Allowed while controlling another critter | fixed |
| `set_unjam_locks_time` | Accepted values above 127 | fixed |
| `HOOK_SETLIGHTING` | Negative values not clamped, no map light call | fixed |
| `HOOK_ADJUSTPOISON` | No poison damage call, second return ignored | fixed |
| `adjust_poison` on another critter | Did nothing, sfall changes the level (upstream CE too) | fixed |
| `get_last_attacker`, `get_last_target` | sfall records every attack, the fork reads AI state | fixed |
| `block_combat` | Fork blocks all combat, sfall blocks only the player starting it | fixed |
| `fs_*` virtual file system | Little-endian short/int/float, `fs_resize(id, -1)` deleted file instead of marking persistent, writes auto-grew, EOF/invalid returned -1, out-of-range seek clamped, resize kept pos | fixed |
| `HOOK_REMOVEINVENOBJ` | Missing `ItemDestroyHidden`, `InvenDropAllCaps`, `InvenDropAllItem`, `UseObjInterface` reasons and `objectRemoveItem` reason | fixed |
| Temporary array cleanup | Only ran in `scriptsHandleRequests()`, not at end of global script frames | fixed |
| `perk_add_mode` | Only supported mode 2 | fixed |

## Implemented in this pass

| Area | What |
|---|---|
| Hooks | `HOOK_HEXMOVEBLOCKING`, `HOOK_HEXAIBLOCKING`, `HOOK_HEXSHOOTBLOCKING`, `HOOK_HEXSIGHTBLOCKING` + `hs_hex*.int` loading |
| Combat | `set_weapon_knockback`, `set_target_knockback`, `set_attacker_knockback`, `remove_weapon_knockback`, `remove_target_knockback`, `remove_attacker_knockback`, `set_spray_settings` |
| Perks and skills | `set_perk_level_mod`, NPC fake perks/traits (`set_fake_perk_npc`, `set_fake_trait_npc`, `set_selectable_perk_npc`, `has_fake_perk_npc`, `has_fake_trait_npc`), `perk_add_mode` bitmask (1/2/4), `Perks.ini` IDs 119 to 255 |
| Interface | `interface_print`, `interface_overlay` (overlay compositing in `window_manager.cc`) |
| Items and drugs | `item_make_explosive`, `set_drugs_data` |
| Models and load order | `set_dm_model`, `set_df_model`, `get_metarule_table`, `ddraw.ini` `[ExtraPatches]` `PatchFile0..99` (`sfall-mods.ini` is a mod-script INI read via `get_ini_setting`, not an engine load-order file) |

## Remaining partial / unchecked

| Area | What |
|---|---|
| Hero appearance | `set_hero_race` and `set_hero_style` store `HAp_Race`/`HAp_Styl` globals and `hero_select_win` is registered, but `AppHeroWin.frm` modal UI and dynamic `appearance/*.dat` hot-swapping (`EnableHeroAppearanceMod`) are not implemented |
| `set_dude_obj` | Saves/restores PC name, traits, tag skills, level/XP/unspent skill points, sneak queue, and refreshes interface items/bar; full `PartyControl` per-NPC weapon mode caching and addiction-gvar swapping are not ported |
| Upstream CE sfall functions | Bodies not yet compared line-by-line against sfall |
| `ddraw.ini` & engine bug fixes | `DivisionOperatorFix` already built in (`interpreter.cc`); ported `ObjCanSeeObj_ShootThru_Fix`, `SuperStimExploitFix`, `DontTurnOffSneakIfYouRun`, `FastShotFix` (used by MegaMod / Mutants Rising). Validator and live TODO generator: `tools/check_ddraw_ini.py` -> [`DDRAW_INI_TODO.md`](DDRAW_INI_TODO.md) |

**Left out on purpose:** raw memory access, shaders, `input_funcs_available`, `nb_create_char`, `modified_ini`, `set_eax_environment`, `get_string_pointer`, `set_base_skill_mod` (alias of `set_skill_max`).

`roll_dice` and `skill_contest` were listed as gaps before. The original game does not implement them either.
