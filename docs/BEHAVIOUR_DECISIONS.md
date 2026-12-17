# Behaviour decisions

Why the fork behaves as it does, where someone could reasonably ask. Read this before changing one of these again.

## The rule

Decided by the owner, 2026-12-17:

1. Game and script behaviour matches sfall. Where sfall does not change the original game, that means the original game.
2. The fork adds quality of life features on top.
3. Deliberately not ported: raw memory access, shaders, functions sfall itself dropped.

A change to existing behaviour needs a line in [`CHANGELOG.md`](CHANGELOG.md) and proof: sfall source, or the original engine (`fallout2-re`).

## `local_var` and `map_var` that cannot be read

| Case | Original game | Upstream CE | Fork | Proof |
|---|---|---|---|---|
| `local_var` in a map script | -1 | -1 | -1 | `scr_get_local_var` |
| `local_var`, script has no `local_vars` | -1 | -1 | -1 | `op_local_var` starts at -1, nothing overwrites it |
| `local_var`, index past the map's whole array | 0 | -1 | 0 | `map_get_local_var` |
| `map_var` out of range | 0 | -1 | 0 | `map_get_global_var` |
| `local_var` in a global script | not checked | -1 | 0 | **none** |
| `local_var`, negative index | reads a neighbouring slot, or 0 | -1 | 0 | **no proof for 0** |

An index past a script's own count but inside the map's array is a different case: every engine reads and **overwrites another script's variable**. The fork does not change that. The fix belongs in the mod: raise `local_vars` in `scripts.lst`.

### History

| When | What |
|---|---|
| 2022, `c521dcaf` (upstream) | A refactor made an out-of-array read give -1. Before it gave 0, as the original. Reads as a side effect: the commit is about storing pointers |
| 2026-12-17, `3384d67e` | Fork changed out-of-array reads to 0. The ledger row S1-04 said "out-of-range reads 0" without saying which cases |
| 2026-12-17, `d125e973` | Fork also changed the map script and missing script cases to 0. No proof recorded. This was wrong for map scripts |
| 2026-12-17, after that | Map script and no `local_vars` back to -1. Test: `tests/local_var_range_test.cc` |

Upstream CE's -1 for map scripts and for scripts with no `local_vars` is not a CE fix. It is what the original game does.

### Scripts affected by "no `local_vars` reads -1"

Static scan of the `.int` files, 2026-12-17: vanilla `master.dat` and `critter.dat`, plus Mutants Rising 0.0.3 on top. Read from decompiled source, **not played**. Map placement not checked. No map script in either set reads `local_var`.

Writes are dropped in these scripts on every engine, so the read value never changes.

| Script | With -1 (now, original, sfall, upstream CE) | With 0 (fork before the fix) |
|---|---|---|
| `milstfnd`, Modoc lost and found | 25 XP reward never given | 25 XP on every repeat |
| `ecwarpty`, random encounter war party | never attacks on sight | adds a timer every tick and attacks on sight |
| `etgoo`, Military Base goo | message never shown | shown every time |
| `ncnikki`, `nicasmac` | every flag bit reads as set | every flag bit reads as clear |
| `fsbrodor`, Mutants Rising only | closes and locks the door as soon as it is open | never closes it by itself |
| `bcbrahmn` | no effect, the code is unreachable | no effect |

Several of these are bugs in the game data. The engine keeps them, per rule 1. Fixing one means giving the script a `local_vars` count, in the mod or as a fork quality of life feature.

### Would 0 be the intended value?

Partly. Most of these scripts assume a fresh variable starts at 0, so 0 is right on the first read. With no storage, every later read is "first" again, so 0 repeats one-time events. Neither value gives what the author meant.

The community patches fix this in the data, not the engine (`scripts.lst`, checked 2026-12-17):

| Script | Unofficial Patch | Restoration Project |
|---|---|---|
| `ecwarpty` | `local_vars=2` | `local_vars=2` |
| `etgoo`, `nicasmac` | `local_vars=1` | `local_vars=1` |
| `ncnikki` | `local_vars=1` | `local_vars=10` |
| `milstfnd` | still 0, source no longer calls `local_var` | same |
| `bcbrahmn` | still 0, unreachable | same |

So the engine stays as the original. **Owner confirmed, 2026-12-17: no `local_vars` reads -1.** `fsbrodor` (Mutants Rising) needs the same data fix in that mod.

## Checking a mod

`scan_fork_behaviour.py` in the modder skill (`jookoi-fallout2-modder-ce-fork`) lists what a game or mod folder uses that is missing, changed or broken. Read only.
