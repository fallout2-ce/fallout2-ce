# Testing sFall scripting features

## Basic info

This folder contains scripts which can be used for sFall opcodes.

## Building

Get latest `compile.exe` from [modders pack](https://sourceforge.net/projects/sfall/files/Modders%20pack/) or from [repository](https://github.com/sfall-team/sslc) and run it this way:

```sh
compile.exe -q -p -l -O2 -d -s -n -I<sfall_headers_id> <script_name.ssl>
```

(sfall headers can be found in modderspack)


### Build script using sFall Script Editor

- Get "Fallout sFall Script Editor v4.1.7.RC1", for example from https://nuclear-grot.ucoz.net/forum/12-20-1

- Run script editor, add "sfall_headers" into "Location folder of headers files" in the options

- Open any script here and compile it

- This shoud create compiled script <file.int>


### Build script using VSCode extension

- Install [VSCode Extension](https://marketplace.visualstudio.com/items?itemName=BGforge.bgforge-mls)

## Run test script

1. Move compiled `.int` file into game folder as `scripts/gl_<script_name>.int`

2. Run game, check that game displays message about tests

## Owned fake perks

`gl_test_fake_perks.ssl` tests named player perk creation, queries, updates,
removal, case sensitivity, and rank bounds. Compile it with the modderspack
headers, install the `.int` as `scripts/gl_test_fake_perks.int` in
`/Applications/Fallout2Codex`, and run:

```sh
# Refresh the installed executable before running the test.
make
cd /Applications/Fallout2Codex
cp ~/game/fallout2-ce/out/build/local-debug-arm64/Fallout\ II\ Community\ Edition.app/Contents/MacOS/Fallout\ II\ Community\ Edition ./Fallout\ II\ Community\ Edition.app/Contents/MacOS/Fallout\ II\ Community\ Edition
./Fallout\ II\ Community\ Edition.app/Contents/MacOS/Fallout\ II\ Community\ Edition '[debug]mode=log' '[debug]show_script_messages=1' --dev-load-game=1
```

The test reports `DONE fake perks 8/8` in `debug.log` and exits without saving.
Remove its installed `.int` afterward.

The asset-independent C++ test exercises the production storage and serializer:

```sh
clang++ -std=c++17 -Isrc tests/sfall_perks_test.cc src/sfall_perks.cc -o /tmp/sfall_perks_test
/tmp/sfall_perks_test
```

It covers sfall record offsets and byte order, preservation of unsupported
collections and owners, following-section alignment, malformed input, string
limits, empty CE save sections, and reset behavior.

`python3 tests/character_card_test.py` checks maximum-length descriptions and
names against the production card/list rendering functions with sanitizer-enabled
font stubs. It covers the final word-wrap breakpoint and drawing bounds.

For a manual Restoration Project check, earn Slot Jinxer from the EPA toaster.
Open the character screen's Perks folder and select the entry: verify its name,
description, and skilldex image 154. Save and reload to verify it persists;
load a save from before the reward to verify it does not leak between saves.
Selectable fake perks and fake traits are outside this milestone.


