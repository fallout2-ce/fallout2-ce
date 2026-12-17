#!/usr/bin/env python3
"""Validate a mod's ddraw.ini against this Fallout 2 CE fork, or generate
an up-to-date TODO list of unported sfall ddraw.ini keys from src/.

Usage:
  python tools/check_ddraw_ini.py path/to/ddraw.ini [--strict]
  python tools/check_ddraw_ini.py --todo [--sfall-ini ../sfall/artifacts/ddraw.ini] [--output docs/DDRAW_INI_TODO.md]
"""

import argparse
import pathlib
import re
import sys

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC_DIR = REPO_ROOT / "src"

# Keys that CE intentionally moved to fallout2.cfg or game.cfg under a new name.
MOVED_KEYS = {
    "skipopeningmovies": "fallout2.cfg [ui] skip_opening_movies",
    "displaykarmachanges": "fallout2.cfg [ui] display_karma_changes",
    "displaybonusdamage": "fallout2.cfg [ui] display_bonus_damage",
    "numbersindialogue": "fallout2.cfg [ui] numbers_in_dialogue",
    "partymemberextrainfo": "fallout2.cfg [ui] party_member_extra_info",
    "autoquicksave": "fallout2.cfg [ui] auto_quick_save",
    "expandworldmap": "fallout2.cfg [ui] expand_world_map",
    "enablehighresolutionstencil": "fallout2.cfg [ui] enable_high_resolution_stencil",
    "consoleoutputpath": "fallout2.cfg [debug] console_output_path",
    "gaplessmusic": "fallout2.cfg [sound] gapless_music",
    "screenshotsformat": "fallout2.cfg [system] screenshots_format",
    "usewalkdistance": "fallout2.cfg [qol] use_walk_distance",
    "autoopendoors": "fallout2.cfg [qol] auto_open_doors",
    "speedmultiinitial": "fallout2.cfg [speed] initial_percent",
    "speedmodkey": "fallout2.cfg [speed] modifier_key",
    "speedtogglekey": "fallout2.cfg [speed] toggle_key",
    "startyear": "game.cfg [start] year",
    "startmonth": "game.cfg [start] month",
    "startday": "game.cfg [start] day",
    "starttime": "game.cfg [start] time",
    "worldmapfpspatch": "game.cfg [worldmap] travel_delay",
    "worldmapdelay2": "game.cfg [worldmap] travel_delay",
}

# Keys that are built into CE unconditionally or not applicable to SDL2 CE.
BUILTIN_OR_NA_KEYS = {
    "divisionoperatorfix": "built into CE (signed int / and % in interpreter.cc)",
    "corpselineoffirefix": "built into CE (object.cc _obj_shoot_blocking_at)",
    "usefilesystemoverride": "built into CE VFS",
    "dataloadorderpatch": "built into CE DB loader",
    "singlecore": "Win32-only (not applicable to CE)",
    "processoridle": "Win32-only (not applicable to CE)",
    "overrideartcachesize": "fallout2.cfg [system] art_cache_size",
}

PLATFORM_ONLY_SECTIONS = {"graphics", "input", "debugging", "main"}

DYNAMIC_PATTERNS = [
    (re.compile(r"^movie\d+$", re.I), "game.cfg [movies] movieN (auto-migrated)"),
    (re.compile(r"^patchfile\d+$", re.I), "supported in sfall_ext.cc [ExtraPatches]"),
    (re.compile(r"^speedmulti[0-3]$", re.I), "fallout2.cfg [speed] preset_0..3"),
    (re.compile(r"^speedkey[0-3]$", re.I), "fallout2.cfg [speed] key_0..3"),
]


def load_src_corpus(src_dir: pathlib.Path) -> str:
    return "\n".join(
        p.read_text(encoding="utf-8", errors="ignore")
        for p in sorted(src_dir.glob("*.*"))
        if p.suffix in (".cc", ".h")
    )


def parse_ini(path: pathlib.Path) -> list[tuple[str, str, str]]:
    entries: list[tuple[str, str, str]] = []
    section = ""
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith(";") or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line[1:-1].strip()
            continue
        if "=" in line:
            key, val = line.split("=", 1)
            key = key.strip()
            val = val.split(";", 1)[0].strip()
            if key and " " not in key:
                entries.append((section, key, val))
    return entries


def classify_key(section: str, key: str, src_corpus: str) -> tuple[str, str]:
    kl = key.lower()
    sl = section.lower()
    if sl in PLATFORM_ONLY_SECTIONS:
        return ("platform_na", f"section [{section}] is Win32/DirectX/DirectInput specific")
    if kl in MOVED_KEYS:
        return ("moved", MOVED_KEYS[kl])
    if kl in BUILTIN_OR_NA_KEYS:
        return ("builtin", BUILTIN_OR_NA_KEYS[kl])
    for pat, note in DYNAMIC_PATTERNS:
        if pat.match(kl):
            return ("supported", note)
    if re.search(r"\b" + re.escape(key) + r"\b", src_corpus):
        return ("supported", "referenced in src/")
    return ("unsupported", "not implemented in CE")


def generate_todo(sfall_ini: pathlib.Path, src_corpus: str) -> str:
    entries = parse_ini(sfall_ini)
    unported_by_section: dict[str, list[tuple[str, str]]] = {}
    counts = {"supported": 0, "moved": 0, "builtin": 0, "platform_na": 0, "unsupported": 0}

    for section, key, default_val in entries:
        status, _ = classify_key(section, key, src_corpus)
        counts[status] += 1
        if status == "unsupported":
            unported_by_section.setdefault(section, []).append((key, default_val))

    lines = [
        "# Unported `ddraw.ini` keys (auto-generated)",
        "",
        "Generated by `python tools/check_ddraw_ini.py --todo` against `src/` and `../sfall/artifacts/ddraw.ini`.",
        "",
        f"- Directly supported in `src/`: **{counts['supported']}**",
        f"- Moved to `fallout2.cfg` / `game.cfg`: **{counts['moved']}**",
        f"- Built into CE / N/A: **{counts['builtin']}**",
        f"- Platform-only (`[Graphics]`, `[Input]`, `[Debugging]`, `[Main]`): **{counts['platform_na']}**",
        f"- Remaining unported gameplay/interface/sound keys: **{counts['unsupported']}**",
        "",
    ]

    for section, items in unported_by_section.items():
        lines.append(f"## `[{section}]` ({len(items)})")
        lines.append("")
        lines.append("| Key | sfall default |")
        lines.append("|---|---|")
        for key, default_val in items:
            lines.append(f"| `{key}` | `{default_val}` |")
        lines.append("")

    return "\n".join(lines)


def validate_ini(mod_ini: pathlib.Path, sfall_ini: pathlib.Path | None, src_corpus: str, strict: bool) -> int:
    sfall_defaults: dict[tuple[str, str], str] = {}
    if sfall_ini and sfall_ini.exists():
        for sec, key, val in parse_ini(sfall_ini):
            sfall_defaults[(sec.lower(), key.lower())] = val

    entries = parse_ini(mod_ini)
    supported_count = 0
    moved_used: list[tuple[str, str, str, str]] = []
    unsupported_active: list[tuple[str, str, str, str | None]] = []

    for section, key, val in entries:
        status, note = classify_key(section, key, src_corpus)
        if status in ("supported", "builtin", "platform_na"):
            supported_count += 1
            continue
        def_val = sfall_defaults.get((section.lower(), key.lower()))
        is_active = val not in ("", "0") or (def_val is not None and val != def_val)
        if not is_active:
            continue
        if status == "moved":
            moved_used.append((section, key, val, note))
        else:
            unsupported_active.append((section, key, val, def_val))

    print(f"Validated: {mod_ini}")
    print(f"  Supported / built-in / platform-N/A entries: {supported_count}")
    if moved_used:
        print(f"  Moved to fallout2.cfg / game.cfg ({len(moved_used)}):")
        for sec, key, val, note in moved_used:
            print(f"    [{sec}] {key}={val}  ->  {note}")
    if unsupported_active:
        print(f"  UNSUPPORTED active keys ({len(unsupported_active)}):")
        for sec, key, val, def_val in unsupported_active:
            suffix = f" (sfall default={def_val})" if def_val is not None else ""
            print(f"    [{sec}] {key}={val}{suffix}")
    else:
        print("  UNSUPPORTED active keys: 0")

    return 1 if (strict and unsupported_active) else 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate mod ddraw.ini or generate unported key TODO list.")
    parser.add_argument("mod_ini", nargs="?", type=pathlib.Path, help="Path to a mod's ddraw.ini to validate")
    parser.add_argument("--todo", action="store_true", help="Generate markdown TODO list of unported ddraw.ini keys")
    parser.add_argument(
        "--sfall-ini",
        type=pathlib.Path,
        default=REPO_ROOT.parent / "sfall" / "artifacts" / "ddraw.ini",
        help="Path to sfall's reference ddraw.ini",
    )
    parser.add_argument("--output", type=pathlib.Path, help="Write --todo markdown output to this file")
    parser.add_argument("--strict", action="store_true", help="Exit 1 if unsupported active keys are found")
    args = parser.parse_args()

    src_corpus = load_src_corpus(SRC_DIR)

    if args.todo:
        if not args.sfall_ini.exists():
            print(f"Error: reference sfall ddraw.ini not found at {args.sfall_ini}", file=sys.stderr)
            return 2
        md = generate_todo(args.sfall_ini, src_corpus)
        if args.output:
            args.output.write_text(md, encoding="utf-8")
            print(f"Wrote {args.output}")
        else:
            print(md)
        return 0

    if not args.mod_ini:
        parser.print_help()
        return 2

    if not args.mod_ini.exists():
        print(f"Error: file not found: {args.mod_ini}", file=sys.stderr)
        return 2

    return validate_ini(args.mod_ini, args.sfall_ini, src_corpus, args.strict)


if __name__ == "__main__":
    raise SystemExit(main())
