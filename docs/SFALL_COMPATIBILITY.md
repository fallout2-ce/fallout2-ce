# Sfall Compatibility: upstream CE vs this fork

Which sfall features work, for modders.

Two engines are compared:

- **Upstream CE**: [`fallout2-ce/fallout2-ce`](https://github.com/fallout2-ce/fallout2-ce) at `2577e1cc`, the commit this fork branched from. These columns do **not** describe this repository.
- **This fork**: what you build from this repository. `same` means identical to the upstream column.

"Implemented" means registered in the engine. Test coverage is narrower, see [SFALL_PARITY_TEST_RESULTS.md](SFALL_PARITY_TEST_RESULTS.md). Parity work still open is in [SFALL_SYNC.md](SFALL_SYNC.md).

The sections before the opcode table (HRP `.edg`, elevators, settings, language fallback) apply to both engines. This fork also adds `[Misc] DisableArroyoEvents` and `DisableSpecialAreas`.

## HRP EDG Scroll-Blocker Support

CE supports the `.edg` file format from the HRP (High Resolution Patch), which defines per-map scroll boundaries and square-level render clipping.

**How it works in CE:**

- On map load, `maps/<mapname>.edg` is read if present. Missing file = silent fallback to the scroll-blocker object system.
- The `.edg` file defines per-elevation rectangle boundary zones. Multiple chained zones per elevation are supported.
- When loaded, these zones are used for both scroll blocking and visible area clipping (black bars), replacing both vanilla scroll blocking and CE hi-res stencil system.
- v2 EDG files also contain a `SquareRect` that defines "Angled edges", or square-grid stencil. This is also supported.


## Custom elevators

CE reads the file selected by `[Misc] ElevatorsFile` in `ddraw.ini`. Elevator sections are zero-based: `0`–`23` are the original definitions and `24`–`49` are custom definitions.

`Image` selects another definition's own artwork, button count, and keyboard shortcuts. It does not follow that definition's `Image` reference. Destinations (`IDn`, `Elevationn`, and `Tilen`) always belong to the requested elevator. An omitted `Image` defaults to the definition's own index for original elevators and to `0` for custom elevators.

To use a custom definition's `MainFrm`, `ButtonsFrm`, and `ButtonCount`, set `Image` to its own section number. A new presentation defaults to two buttons; specifying `ButtonCount` permits two to four. When `Image` selects another presentation, that presentation's count takes precedence over the requested elevator's `ButtonCount`.

## Settings (ddraw.ini → fallout2.cfg / game.cfg)

Settings previously read from `ddraw.ini` have been moved into standard CE config files.

Most settings that control game behavior (premade characters, extra message files, combat tweaks, worldmap, etc.) have been moved into [`<DAT>/config/game.cfg`](../files/ce.dat/config/game.cfg), which is a content-mod config file intended to be overridden by mods. See that file for the full list with descriptions.

The following settings were moved into [`fallout2.cfg`](../files/fallout2.cfg) instead:

| ddraw.ini section | ddraw.ini key | fallout2.cfg section | fallout2.cfg key |
| --- | --- | --- | --- |
| `Misc` | `SkipOpeningMovies` | `ui` | `skip_opening_movies` |
| `Misc` | `DisplayKarmaChanges` | `ui` | `display_karma_changes` |
| `Misc` | `DisplayBonusDamage` | `ui` | `display_bonus_damage` |
| `Misc` | `NumbersInDialogue` | `ui` | `numbers_in_dialogue` |
| `Misc` | `PartyMemberExtraInfo` | `ui` | `party_member_extra_info` |
| `Misc` | `AutoQuickSave` | `ui` | `auto_quick_save` |
| `Interface` | `ExpandWorldMap` | `ui` | `expand_world_map` |
| `Main` | `EnableHighResolutionStencil` | `ui` | `enable_high_resolution_stencil` |
| `Misc` | `ConsoleOutputPath` | `debug` | `console_output_path` |
| `Misc` | `GaplessMusic` | `sound` | `gapless_music` |
| `Misc` | `ScreenshotsFormat` | `system` | `screenshots_format` |
| `Misc` | `UseWalkDistance` | `qol` | `use_walk_distance` |
| `Misc` | `AutoOpenDoors` | `qol` | `auto_open_doors` |
| `Speed` | `Enable` | `speed` | `enabled` |
| `Speed` | `SpeedMultiInitial` | `speed` | `initial_percent` |
| `Speed` | `SpeedMulti0`–`SpeedMulti3` | `speed` | `preset_0`–`preset_3` |
| `Input` | `SpeedKey0`–`SpeedKey3` | `speed` | `key_0`–`key_3` |
| `Input` | `SpeedModKey` | `speed` | `modifier_key` |
| `Input` | `SpeedToggleKey` | `speed` | `toggle_key` |

Speed controls use four presets rather than sfall's ten, with percentages limited to 1–1000. The selected speed and toggle reset to the configured initial speed on new game/load/reset. Bindings retain sfall's DirectInput scancodes. Gameplay, combat, and world-map travel use scaled time; map scrolling, keyboard repeat, media playback, and `get_uptime` use real time. As in sfall, most modal screens temporarily use normal speed, while world-map mode permits acceleration. CE raises its frame limit for acceleration, while slow motion keeps input and rendering at their normal frame rate. World-map travel uses a separate gameplay timer; `travel_delay=0` selects a default 16 ms cadence, so travel also slows independently of rendering.

The following settings were moved into [`<DAT>/config/game.cfg`](../files/ce.dat/config/game.cfg):

| ddraw.ini section | ddraw.ini key | game.cfg section | game.cfg key |
| --- | --- | --- | --- |
| `Misc` | `StartingMap` | `start` | `map` |
| `Misc` | `StartYear` | `start` | `year` |
| `Misc` | `StartMonth` | `start` | `month` |
| `Misc` | `StartDay` | `start` | `day` |
| `Misc` | `StartTime` | `start` | `time` |
| `Misc` | `StartXPos` | `start` | `worldmap_x` |
| `Misc` | `StartYPos` | `start` | `worldmap_y` |
| `Misc` | `ViewXPos` | `start` | `worldmap_view_x` |
| `Misc` | `ViewYPos` | `start` | `worldmap_view_y` |
| `Misc` | `StartGDialogFix` | `dialog` | `start_gdialog_fix` |
| `Misc` | `XPTable` | `stats` | `xp_table` |
| `Misc` | `DisableSpecialMapIDs` | `maps` | `disable_special_map_ids` |
| `Misc` | `CanSellUsedGeiger` | `items` | `can_sell_used_geiger` |
| `Misc` | `Movie1` - `Movie32` | `movies` | `movie1` - `movie32` |
| `Misc` | `Fallout1Behavior` movie behavior | `movies` | `endgame_play_after_slideshow`, `endgame_movie_male`, `endgame_movie_female` |
| `Sound` | `MainMenuMusic` | `sound` | `main_menu_music` |
| `Sound` | `WorldMapMusic` | `sound` | `worldmap_music` |
| `Sound` | `WorldMapCarMusic` | `sound` | `worldmap_car_music` |
| `Sound` | `EndGameMovieMusic0` | `sound` | `endgame_movie_music0` |
| `Sound` | `EndGameMovieMusic1` | `sound` | `endgame_movie_music1` |
| `Sound` | `MapLoadingSound` | `sound` | `map_loading_sound` |
| `Interface` | `WorldMapTerrainInfo` | `worldmap` | `terrain_info` |
| `Misc` | `WorldMapFPSPatch` + `WorldMapDelay2` | `worldmap` | `travel_delay` |

Unlike sfall, `travel_delay` throttles only world-map travel simulation. Input,
rendering, and world-map scripts continue at the normal frame rate.

CE does not provide a single `Fallout1Behavior` compatibility switch. The movie
portion can be configured directly: set `endgame_play_after_slideshow=0`,
`endgame_movie_male=10`, and `endgame_movie_female=11` for the sfall Fallout 1
movie sequence. Time-limit and item-weight behavior are separate features.

## Message language fallback

Like sfall, CE uses `text/english/` when a message file or an individual message ID is missing from the selected language. Existing localized entries, including empty text, take precedence. Fallback entries include both English text and audio names.

## Opcodes / Metarules

See [`https://sfall-team.github.io/sfall/`](https://sfall-team.github.io/sfall/) for documentation on specific functions.

| Group | Opcodes In Group | Upstream CE | Upstream notes | This fork |
| --- | --- | --- | --- | --- |
| Direct memory access| read_byte,short,int,string<br>write_byte,short,int,string<br>call_offset_vX | 🚫 | Not possible.  Open an issue if you need functionality not covered by other opcodes. | same |
| Stats | get/set_pc_base_stat<br>get/set_pc_extra_stat<br>get/set_critter_base_stat<br>get/set_critter_extra_stat | ✅ | CE uses engine stat helpers here instead of sfall's direct proto-field behavior, so derived-stat update behavior can differ. | same |
| Stats / Alter min/max | get/set_stat_min/max<br>set_pc_stat_min/max<br>set_npc_stat_min/max | ✅ | - | same |
| Skills | set_skill_max<br>get/set_critter_skill_points<br>get/set_available_skill_points<br>set_critter_skill_mod<br>set_base_skill_mod<br>mod_skill_points_per_level | ✅ | `set_base_skill_mod` is an old sfall alias for `set_skill_max` and will not be implemented. | same |
| Graphics | graphics_funcs_available<br>force_graphics_refresh<br>get_screen_width<br>get_screen_height<br>set_palette | implemented: only get_screen_width, get_screen_height | - | adds `force_graphics_refresh` (no-op), `set_palette`. `graphics_funcs_available` returns `0` |
| Shaders | load_shader<br>free_shader<br>activate_shader<br>deactivate_shader<br>set/get_shader_* | 🚫 | likely will not implement direct compatibility| same |
| Perks and traits | get/set_perk_owed<br>set_perk_freq<br>set_perk_image<br>set_perk_*<br>set_pyromaniac_mod<br>apply_heaveho_fix<br>set_swiftlearner_mod<br>has/set_fake_perk<br>has/set_fake_trait<br>set_selectable_perk<br>set_perkbox_title<br>show/hide_real_perks<br>perk_add_mode<br>clear_selectable_perks<br>add/remove_trait<br>seq_perk_freq | implemented: get/set_perk_owed, set_perk_freq, set_perk_image, set_perk_*, set_fake_perk, has_fake_perk (name), set_selectable_perk, perk_add_mode (2) | `ddraw.ini` `PerksFile` supports sfall `Perks.ini` tweaks and existing perk overrides. New perks with IDs 119..255 are not yet supported. `has_fake_perk` supports player perks by name; integer extra-perk IDs return 0. `perk_add_mode` supports only mode 2 (add as a fake perk). `set_fake_trait` is accepted but does nothing. | adds `has/set_fake_trait`, `set_perkbox_title`, `show/hide_real_perks`, `clear_selectable_perks`, `add/remove_trait`, `set_pyromaniac_mod`, `apply_heaveho_fix`, `set_swiftlearner_mod`, `get_perk_available`. `perk_add_mode` still mode 2 only. No perk IDs 119..255 |
| Virtual file system | fs_create<br>fs_copy<br>fs_find<br>fs_read/write_*<br>fs_delete<br>fs_size<br>fs_pos<br>fs_seek<br>fs_resize | implemented: fs_copy, fs_find, fs_delete | Only supports `fs_copy` aliases for asset lookup. `sound\sfx\` redirects are excluded because SFX metadata is cached before scripts run. Virtual file contents, reads/writes, resize, and savegame persistence are not implemented. | ✅ `fs_*` implemented. `fs_copy` / `fs_find` remain asset lookup aliases |
| Combat / Knockback | set_weapon_knockback<br>set_target_knockback<br>set_attacker_knockback<br>remove_weapon_knockback<br>remove_target_knockback<br>remove_attacker_knockback | not implemented | - | same |
| Maps and encounters | in_world_map<br>force_encounter{_with_flags}<br>set_map_time_multi<br>get/set_map_enter_position<br>exec_map_update_scripts<br>get/set_terrain_name<br>set_town_title<br>remove_wm_town_names<br>encounter_detection<br>get/set_can_rest_on_map<br>set_rest_heal_time<br>set_rest_mode<br>set_worldmap_heal_time | ✅, except: get/set_map_enter_position, exec_map_update_scripts, set_worldmap_heal_time | - | ✅ all, including `get/set_map_enter_position`, `exec_map_update_scripts`, `set_worldmap_heal_time` |
| Maps and encounters / Worldmap | get_world_map_x/y_pos<br>set_world_map_pos | ✅ | - | same |
| Audio | play_sfall_sound<br>stop_sfall_sound | ✅ | `play_sfall_sound` currently supports `.acm`, `.wav`, `.ogg` formats, and can load from `.dat` archives. `.mp3` is not yet supported. | same |
| Audio / Deprecated EAX | eax_available<br>set_eax_environment | stub: `eax_available` | Both are deprecated in sfall (EAX is long gone). `eax_available` is stubbed and always returns 0; `set_eax_environment` will not be implemented. | same |
| Combat / Weapons and ammo | get/set_weapon_ammo_pid<br>get/set_weapon_ammo_count | ✅ | - | same |
| Sfall / Version | sfall_ver_major<br>sfall_ver_minor<br>sfall_ver_build | ✅ | CE currently reports `4.3.4` | same |
| Utility / Math | log, exponent, round, sqrt, abs, sin, cos, tan, arctan, ceil, ^, floor2, div | ✅ | - | same |
| Keyboard and mouse | key_pressed<br>tap_key<br>get_mouse_x/y<br>get_mouse_buttons | ✅ | - | same |
| Lists | list_begin<br>list_next<br>list_end<br>list_as_array<br>party_member_list | ✅ | - | same |
| Explosions | set_attack_explosion_pattern<br>set_attack_explosion_art<br>set_attack_explosion_radius<br>set_attack_is_explosion_fire<br>set_explosion_radius<br>set_dynamite_damage<br>set_plastic_damage<br>get_explosion_damage<br>set_explosion_max_targets<br>item_make_explosive | ✅ except item_make_explosive | - | same |
| Animations | reg_anim_combat_check<br>reg_anim_destroy<br>reg_anim_animate_and_hide<br>reg_anim_light<br>reg_anim_change_fid<br>reg_anim_take_out<br>reg_anim_turn_towards<br>reg_anim_callback<br>reg_anim_animate_and_move | ✅ | - | same |
| Art and appearance | art_exists<br>art_frame_data<br>refresh_pc_art<br>art_cache_clear | ✅ | - | same |
| Tiles and paths | get_tile_fid<br>tile_under_cursor<br>tile_light<br>tile_get_objs<br>tile_refresh_display<br>obj_blocking_tile<br>tile_by_position<br>get_tile_ground_fid<br>get_tile_roof_fid<br>obj_blocking_line<br>path_find_to<br>objects_in_radius | ✅ | - | same |
| Utility | sprintf<br>typeof<br>atoi<br>atof | ✅ | - | same |
| Utility / Strings | string_split<br>substr<br>strlen<br>charcode<br>get_string_pointer<br>string_find<br>string_find_from<br>string_format<br>string_format_array<br>string_replace<br>string_to_case<br>string_compare | ✅ | `get_string_pointer` is deprecated and intentionally omitted. | same |
| Interface / Tags | show_iface_tag<br>hide_iface_tag<br>is_iface_tag_active<br>set_iface_tag_text<br>add_iface_tag | ✅ | Legacy `BoxBarCount`, `BoxBarColors` ddraw.ini settings not supported.<br> `show_iface_tag` and `hide_iface_tag` do not not work for tag values `1` (Poisoned) and `2` (Radiated). <br> `set_iface_tag_text` and `add_iface_tag` works only for custom tags `>= 5`. <br> `is_iface_tag_active` is supporting all the tag values. | ✅ also tags `1` and `2` |
| Global variables | set_sfall_global<br>get_sfall_global_int<br>get_sfall_global_float | ✅ | - | same |
| Hooks / Hook functions | init_hook<br>get_sfall_arg<br>get_sfall_args<br>get_sfall_arg_at<br>set_sfall_return<br>set_sfall_arg<br>register_hook<br>register_hook_proc<br>register_hook_proc_spec | ✅ | See below for implemented hooks. `init_hook` is deprecated and will not be implemented. register_hook_proc and register_hook_proc_spec both add hooks to the *end* of the hook list, instead of beginning and end, respectively. | ✅ `init_hook` returns `0`. Normal hooks run LIFO, `register_hook_proc_spec` FIFO, as sfall |
| Arrays / Array functions | create_array<br>temp_array<br>fix_array<br>get/set_array<br>resize_array<br>free_array<br>scan_array<br>len_array<br>save/load_array<br>array_key<br>arrayexpr | ✅ | - | same |
| Perks and traits / NPC perks | set_fake_perk_npc<br>set_fake_trait_npc<br>set_selectable_perk_npc<br>has_fake_perk_npc<br>has_fake_trait_npc | not implemented | - | same |
| Global scripts / Global script functions | set_global_script_repeat<br>set_global_script_type<br>available_global_script_types | ✅ except available_global_script_types | - | ✅ all, `set_global_script_repeat(-1)` toggles |
| Combat | attack_is_aimed<br>block_combat<br>force_aimed_shots<br>disable_aimed_shots<br>get_attack_type<br>get/set_bodypart_hit_modifier<br>combat_data<br>get/set/reset_critical_table<br>get_last_target<br>get_last_attacker<br>set_critter_burst_disable<br>get/set_critter_current_ap<br>set_spray_settings<br>get/set_combat_free_move<br>set_fo1_hit_chance | ✅ except block_combat, get_last_target, get_last_attacker, set_spray_settings | - | adds `block_combat`, `get_last_target`, `get_last_attacker`. Missing `set_spray_settings` |
| Car | set_car_current_town<br>car_gas_amount<br>set_car_intface_art | ✅ | - | same |
| Interface / Windows and images | interface_art_draw<br>interface_print<br>draw_image{_scaled}<br>get_window_under_mouse<br>create_win<br>get_window_attribute<br>message_box<br>set_window_flag<br>win_fill_color<br>interface_overlay<br>dialog_message<br>get_text_width<br>hide_window<br>show_window<br>create_message_window | ✅ except interface_print, interface_overlay | - | same |
| Interface / Outline | outlined_object<br>get_outline<br>set_outline | ✅ | - | same |
| Interface / Main interface | intface_is_hidden<br>intface_redraw<br>intface_hide<br>intface_show<br>set_quest_failure_value | implemented: only intface_redraw | `intface_redraw` only supports the zero-argument form; the optional-argument path is explicitly unimplemented. | ✅ all. `intface_redraw` accepts an argument |
| Interface / Inventory | display_stats<br>inventory_redraw<br>critter_inven_obj2<br>get_current_inven_size<br>item_weight | ✅ except get_current_inven_size | - | ✅ all |
| Interface / Cursor | get/set_cursor_mode | ✅ | - | same |
| Locks | lock_is_jammed<br>unjam_lock<br>set_unjam_locks_time | not implemented | - | ✅ all |
| INI settings | get_ini_setting<br>get_ini_string<br>get_ini_section<br>get_ini_sections<br>get_ini_config<br>get_ini_config_db<br>set_ini_setting | ✅ | `modified_ini` is intentionally omitted as deprecated. | same |
| Objects and scripts | set_self<br>set_dude_obj<br>real_dude_obj<br>remove_script<br>get/set_script<br>obj_is_carrying_obj<br>loot_obj<br>dialog_obj<br>obj_under_cursor<br>get/set_object_data<br>get/set_flags<br>set_unique_id<br>set_scr_name<br>obj_is_openable<br>get/set_proto_data<br>get_object_ai_data | ✅ except set_dude_obj | `get/set_object_data` maps supported object and `C_ATTACK_*` offsets instead of exposing arbitrary raw memory offsets. | ✅ `set_dude_obj` partial: inventory, sneak and combat state do not follow |
| Other / Game management | set_movie_path<br>stop/resume_game<br>mark_movie_played<br>game_loaded<br>get_game_mode<br>get_uptime<br>signal_close_game | ✅ | - | same |
| Gameplay tweaks | set_pickpocket_max<br>set_hit_chance_max<br>set_xp_mod<br>set_critter_hit_chance_mod<br>set_base_hit_chance_mod<br>set_hp_per_level_mod<br>set_reaction_thresholds<br>gdialog_get_barter_mod<br>get/set_unspent_ap_bonus<br>get/set_unspent_ap_perk_bonus<br>set_base_pickpocket_mod<br>set_critter_pickpocket_mod<br>get/set_inven_ap_cost<br>set_drugs_data<br>get_kill_counter<br>mod_kill_counter<br>set_pipboy_available | implemented: set_reaction_thresholds, gdialog_get_barter_mod, get/set_unspent_ap{_perk}_bonus, get/set_inven_ap_cost, set_critter_pickpocket_mod, set_base_pickpocket_mod, set_pickpocket_max, set_pipboy_available | - | adds `set_hit_chance_max`, `set_xp_mod`, `set_critter_hit_chance_mod`, `set_base_hit_chance_mod`, `set_hp_per_level_mod`, `get/mod_kill_counter`. Missing `set_drugs_data` |
| NPCs | inc_npc_level<br>get_npc_level<br>npc_engine_level_up | ✅ | - | same |
| Hero Appearance | set_dm/df_model<br>hero_select_win<br>set_hero_race<br>set_hero_style | not implemented | - | same |
| Events | add_g_timer_event<br>remove_timer_event<br>create_spatial<br>spatial_radius | ✅ | `add_g_timer_event`/`remove_timer_event` also work for regular scripts by using CE's normal script timer queue; sfall documents these as global-script functions. | same |
| Other | get_year<br>active_hand<br>toggle_active_hand<br>get/set_viewport_x/y<br>get_light_level<br>message_str_game<br>sneak_success<br>unwield_slot<br>add_extra_msg_file<br>get_metarule_table<br>metarule_exist<br> | ✅ except get/set_viewport_x/y, get_metarule_table  | `input_funcs_available`, `nb_create_char` are deprecated in sfall and intentionally absent in CE. `add_extra_msg_file` does not support the explicit `fileNumber` form in CE. | adds `get/set_viewport_x/y`. Missing `get_metarule_table` |

### CE-only metarules

CE defines several metarules that are not supported in Sfall.  Include [ce.h](../files/ce.h) for the #defines.

| Name | Definition |
| --- | --- |
| `rest_option_msgs(base_msg_id)` | Change the base message id used for Pip-Boy rest option labels. CE reads the rest labels from `base_msg_id` through `base_msg_id + 13`; the default Fallout 2 range is 302-315. |
| `set_party_member_cc_msg_ids(pid, start_msg_id, end_msg_id)` | Override party-member combat-control update messages for a pid. Picks randomly from the inclusive contiguous range. Default fallback ranges are 670-674 for humans and 677-678 for the hardcoded dog pid list. |
| `set_rest_option(rest_option, value)` | Change the wake hour for Pip-Boy rest options 8-11: morning, noon, evening, and midnight. `value` is an hour from 0-23. Defaults are 8, 12, 18, and 0. |

## Hooks

| Hook | ID | Upstream CE | Upstream notes | This fork |
| --- | --- | --- | --- | --- |
| ToHit | `HOOK_TOHIT` | ✅ | - | same |
| AfterHitRoll | `HOOK_AFTERHITROLL` | ✅ | Overriding `defender` leaves a lot of attack variables in previous state (e.g. distance, ->oops, roundsHitMainTarget) | same |
| CalcAPCost | `HOOK_CALCAPCOST` | ✅ | - | same |
| DeathAnim1 | `HOOK_DEATHANIM1` | 🚫 | Use DEATHANIM2 instead | ✅ |
| DeathAnim2 | `HOOK_DEATHANIM2` | ✅ | - | same |
| CombatDamage | `HOOK_COMBATDAMAGE` | ✅ | - | same |
| OnDeath | `HOOK_ONDEATH` | ✅ | - | same |
| FindTarget | `HOOK_FINDTARGET` | 🚫 | (maybe) | ✅ |
| UseObjOn | `HOOK_USEOBJON` | ✅ | - | same |
| UseObj | `HOOK_USEOBJ` | ✅ | CE notes an sfall-matching inconsistency around return code `2` behavior between interface contexts. | same |
| RemoveInvenObj | `HOOK_REMOVEINVENOBJ` | ✅ | - | same |
| BarterPrice | `HOOK_BARTERPRICE` | ✅ | - | same |
| ItemDamage | `HOOK_ITEMDAMAGE` | ✅ | - | same |
| MoveCost | `HOOK_MOVECOST` | ✅ | - | same |
| AmmoCost | `HOOK_AMMOCOST` | ✅ | Requires `check_weapon_ammo_cost=1` if you want pre-attack ammo validation to respect per-shot/per-round overrides. | same |
| KeyPress | `HOOK_KEYPRESS` | ✅ | Third hook arg is currently `0`; CE doesn't use VK codes. | ✅ third arg carries a VK code where mappable |
| MouseClick | `HOOK_MOUSECLICK` | ✅ | - | same |
| UseSkill | `HOOK_USESKILL` | ✅ | - | same |
| Steal | `HOOK_STEAL` | ✅ | - | same |
| WithinPerception | `HOOK_WITHINPERCEPTION` | ✅ | - | same |
| InventoryMove | `HOOK_INVENTORYMOVE` | ✅ | - | same |
| InvenWield | `HOOK_INVENWIELD` | ✅ | - | same |
| AdjustFID | `HOOK_ADJUSTFID` | ✅ | Second hook arg currently matches the first because CE has no internal FID modifiers like Hero Appearance. | same |
| CombatTurn | `HOOK_COMBATTURN` | ✅ | - | same |
| StdProcedure | `HOOK_STDPROCEDURE` | ✅ | - | same |
| StdProcedureEnd | `HOOK_STDPROCEDURE_END` | ✅ | - | same |
| CarTravel | `HOOK_CARTRAVEL` | 🚫 | - | ✅ |
| SetGlobalVar | `HOOK_SETGLOBALVAR` | ✅ | Storing an object pointer with `set_global_var` bypasses the hook. | same |
| RestTimer | `HOOK_RESTTIMER` | ✅ | CE is slightly more strict: only `ret0 == 1` interrupts. Ticks wrap every 6.8y; do not rely on them for absolute game time. | same |
| GameModeChange | `HOOK_GAMEMODECHANGE` | ✅ | - | same |
| UseAnimObj | `HOOK_USEANIMOBJ` | ✅ | - | same |
| ExplosiveTimer | `HOOK_EXPLOSIVETIMER` | ✅ | - | same |
| DescriptionObj | `HOOK_DESCRIPTIONOBJ` | ✅ | Deprecated integer string pointers are not supported; return strings directly. | same |
| UseSkillOn | `HOOK_USESKILLON` | ✅ | - | same |
| OnExplosion | `HOOK_ONEXPLOSION` | 🚫 | (maybe) | ✅ |
| SubCombatDamage | `HOOK_SUBCOMBATDAMAGE` | 🚫 | (maybe) | ✅ |
| SetLighting | `HOOK_SETLIGHTING` | 🚫 | Et tu; (maybe) | partial: no map-light call site |
| Sneak | `HOOK_SNEAK` | 🚫 | - | ✅ |
| TargetObject | `HOOK_TARGETOBJECT` | 🚫 | (maybe) | ✅ |
| Encounter | `HOOK_ENCOUNTER` | ✅ | - | same |
| AdjustPoison | `HOOK_ADJUSTPOISON` | 🚫 | (maybe) | partial: not called for poison damage, `ret1` ignored |
| AdjustRads | `HOOK_ADJUSTRADS` | ✅ | - | same |
| RollCheck | `HOOK_ROLLCHECK` | 🚫 | - | ✅ skill roll events 3 to 7 not proven by tests |
| BestWeapon | `HOOK_BESTWEAPON` | 🚫 | - | ✅ |
| CanUseWeapon | `HOOK_CANUSEWEAPON` | ✅ | - | same |
| BuildSfxWeapon | `HOOK_BUILDSFXWEAPON` | 🚫 | - | ✅ |

