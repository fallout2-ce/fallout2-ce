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
| sfall engine fixes and `ddraw.ini` settings | not checked | none |
| Virtual file system, fake perks and traits | tests only, bodies not compared | none |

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

## Missing

| Area | What |
|---|---|
| Hooks | `HEXMOVEBLOCKING`, `HEXAIBLOCKING`, `HEXSHOOTBLOCKING`, `HEXSIGHTBLOCKING` |
| Combat | knockback (6 functions), `set_spray_settings` |
| Perks and skills | `set_perk_level_mod`, NPC fake perks and traits (5 functions), `perk_add_mode` other than 2, `Perks.ini` IDs 119 to 255 |
| Hero appearance | `set_dm_model`, `set_df_model`, `hero_select_win`, `set_hero_race`, `set_hero_style` |
| Interface | `interface_print`, `interface_overlay` |
| Items and drugs | `item_make_explosive`, `set_drugs_data` |
| Other | `get_metarule_table`, `sfall-mods.ini` load order |
| Partial | `set_dude_obj`, `HOOK_REMOVEINVENOBJ` reasons, temporary array timing |

**Left out on purpose:** raw memory access, shaders, `input_funcs_available`, `nb_create_char`, `modified_ini`, `set_eax_environment`, `get_string_pointer`, `set_base_skill_mod` (alias of `set_skill_max`).

`roll_dice` and `skill_contest` were listed as gaps before. The original game does not implement them either.
