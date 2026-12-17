# Fallout 2 CE open issues: triage

> **Temporary work reference.** A triage snapshot of upstream Fallout 2 CE's open issues, kept while this fork's sfall migration and parity fixes are checked against them. Not a description of this fork and not maintained. Delete it once the in-scope issues are handled. Which fork changes touch which issue: [ISSUE_CHANGE_CROSSWALK.md](ISSUE_CHANGE_CROSSWALK.md).

**Reviewed:** 2026-12-17  
**Source:** [fallout2-ce/fallout2-ce open issues](https://github.com/fallout2-ce/fallout2-ce/issues)  
**Scope:** 45 open issues returned by GitHub at review time. This is a snapshot; issue state and work may change. The summaries describe reports and requests, not independent reproductions.

## General read

This tracker is more directly relevant to our CE builds than the sfall tracker: it contains reports against Fallout 2 CE itself, and several have concrete reproduction steps, saves, sanitizer traces, or code-level clues. Start with reproducible crashes and gameplay blockers. Treat reports limited to a particular mod as compatibility issues until they can be reproduced with vanilla data or shown to expose a general engine flaw.

The list also contains several support trackers (RPU, Et Tu, Olympus 2207, Ecco, Mutants Rising, FO2Tweaks), plus a deobfuscation checklist and enum migration tracker. These are not individual bugs. Their checkboxes describe partial support and remaining work; confirm the latest comments and current build before treating unchecked entries as missing functionality.

### Suggested first pass

| Priority | Issues | Why |
| --- | --- | --- |
| Reproduce/fix potential engine bugs | [#830](https://github.com/fallout2-ce/fallout2-ce/issues/830), [#732](https://github.com/fallout2-ce/fallout2-ce/issues/732), [#726](https://github.com/fallout2-ce/fallout2-ce/issues/726), [#515](https://github.com/fallout2-ce/fallout2-ce/issues/515), [#451](https://github.com/fallout2-ce/fallout2-ce/issues/451), [#165](https://github.com/fallout2-ce/fallout2-ce/issues/165), [#278](https://github.com/fallout2-ce/fallout2-ce/issues/278) | Concrete state, UI, filesystem, or startup defects. Several can likely be tested without implementing new features. |
| Crash triage | [#592](https://github.com/fallout2-ce/fallout2-ce/issues/592), [#158](https://github.com/fallout2-ce/fallout2-ce/issues/158), [#126](https://github.com/fallout2-ce/fallout2-ce/issues/126), [#84](https://github.com/fallout2-ce/fallout2-ce/issues/84), [#83](https://github.com/fallout2-ce/fallout2-ce/issues/83), [#246](https://github.com/fallout2-ce/fallout2-ce/issues/246), [#269](https://github.com/fallout2-ce/fallout2-ce/issues/269) | Potential stability or use-after-free issues. Some are mod-specific and need save files/version validation. (#269 is a map-transition/script error, not necessarily a crash.) |
| Consider as user-facing improvements | [#686](https://github.com/fallout2-ce/fallout2-ce/issues/686), [#398](https://github.com/fallout2-ce/fallout2-ce/issues/398), [#134](https://github.com/fallout2-ce/fallout2-ce/issues/134), [#882](https://github.com/fallout2-ce/fallout2-ce/issues/882), [#554](https://github.com/fallout2-ce/fallout2-ce/issues/554) | Accessibility, usability, and configuration requests; weigh against vanilla behavior and platform support. |
| Keep in compatibility backlog | [#784](https://github.com/fallout2-ce/fallout2-ce/issues/784), [#711](https://github.com/fallout2-ce/fallout2-ce/issues/711), [#699](https://github.com/fallout2-ce/fallout2-ce/issues/699), [#559](https://github.com/fallout2-ce/fallout2-ce/issues/559), [#403](https://github.com/fallout2-ce/fallout2-ce/issues/403), [#378](https://github.com/fallout2-ce/fallout2-ce/issues/378), [#196](https://github.com/fallout2-ce/fallout2-ce/issues/196), [#203](https://github.com/fallout2-ce/fallout2-ce/issues/203) | Track mod requirements and compatibility status; implement capabilities in response to specific supported mods and safe API designs. |

## Issue-by-issue notes

### Possible bugs, crashes, and compatibility defects

#### [#929 — Fallout 2 CE Sonora date is incorrect: 2277 instead of 2167](https://github.com/fallout2-ce/fallout2-ce/issues/929)

**Type:** Support question / unclear report.  
**Problem:** The title claims a wrong in-game date, but the body asks whether Sonora is playable, whether Hakunin dreams should be disabled, and which Sonora release/DLC was tested. The body does not explain the date discrepancy.  
**CE take:** Clarify the actual symptom before engineering work. This may be a misfiled Sonora support question rather than a CE bug.

#### [#830 — Car bug](https://github.com/fallout2-ce/fallout2-ce/issues/830)

**Type:** Gameplay bug report.  
**Problem:** Using the world map hotkey while owning the Highwayman shows/uses the car and consumes fuel, but leaves the car in the departure town. At the destination, the car is missing.  
**CE take:** High-value reproduction target. Check the map-key travel path against normal world map travel and ensure vehicle location follows the player when fuel/travel state updates.

#### [#732 — Barter graphics](https://github.com/fallout2-ce/fallout2-ce/issues/732)

**Type:** UI rendering bug.  
**Problem:** The item description/text box overlaps the barter menu after using “look at” on an item.  
**CE take:** Reproduce at the reported UI scale/resolution and check window layering/cleanup when closing the item description.

#### [#726 — Camera stuck after entering Navarro gas station through air vent](https://github.com/fallout2-ce/fallout2-ce/issues/726)

**Type:** Map/camera bug report, possibly vanilla or mod interaction.  
**Problem:** Entering the Navarro gas station via the vent leaves the camera stuck. The reporter used Fallout 2 GOG 1.02, CE Linux, and the updated unofficial patch; a save is attached, but the author could not compare against the original executable.  
**CE take:** Reproduce using the save and compare with known original behavior if possible. Good candidate for map transition/camera investigation if CE-specific.

#### [#592 — Script-initiated use-after-free](https://github.com/fallout2-ce/fallout2-ce/issues/592)

**Type:** Memory-safety / script compatibility report.  
**Problem:** Some scripts use objects after destroying them. The original engine often did not crash in these cases, while CE may crash, especially under AddressSanitizer. The issue references RPU activity.  
**CE take:** Important to understand, but avoid masking genuine use-after-free errors. Identify known vanilla/script patterns, whether scripts violate object lifetime contracts, and whether CE needs safe compatibility behavior without weakening memory safety broadly.

#### [#515 — SDL race condition while the window initializes](https://github.com/fallout2-ce/fallout2-ce/issues/515)

**Type:** Platform/startup bug (Linux/SDL).  
**Problem:** A slow launch, such as under Valgrind, can expose a window-manager race where the SDL window is detected as inactive and left minimized. The reporter says maximizing it does not recover the window.  
**CE take:** Reproduce on a supported Linux desktop. Check SDL window show/activation ordering and initialization readiness.

#### [#468 — Does not launch on Linux Mint 22.2 Cinnamon with original CD install](https://github.com/fallout2-ce/fallout2-ce/issues/468)

**Type:** Installation/configuration support report.  
**Problem:** A copied Windows CD installation on Linux initially failed to load fonts; the user edited `fallout2.cfg` paths and still reported a launch problem.  
**CE take:** Review the full report/comments for the final error before coding. Could be path/config migration documentation or a real Linux path-resolution issue.

#### [#451 — Mapper mishandles temporary files due to DB loading order](https://github.com/fallout2-ce/fallout2-ce/issues/451)

**Type:** Mapper/VFS bug report.  
**Problem:** With folder-based mods in `mods`, mapper temporary map/save/config files may be written into a higher-priority mod directory instead of `master_patches`. Cleanup uses absolute paths and may fail; `DirErase` also reportedly fails.  
**CE take:** Reproduce with the described mod folder layout. Investigate VFS write destination selection and cleanup path handling; this is a concrete tooling defect.

#### [#278 — Context menu moves mouse down when closing](https://github.com/fallout2-ce/fallout2-ce/issues/278)

**Type:** Input/UI bug report.  
**Problem:** Holding the left mouse button to open a context menu in the game area, then exiting the menu, moves the pointer down by an amount related to the menu's scroll distance. The reporter is unsure whether it differs from original Fallout 2.  
**CE take:** Reproduce and compare with original. Investigate mouse capture/coordinate restoration after menu scroll.

#### [#271 — Planting dynamite on the Hubologist at NCR kills Duppo instead](https://github.com/fallout2-ce/fallout2-ce/issues/271)

**Type:** Gameplay/script targeting bug report.  
**Problem:** Planting dynamite on a Hubologist in NCR reportedly kills Duppo instead. The reporter notes the explosive was active in the save, while loading an earlier save avoided the problem; a video is attached.  
**CE take:** Unclear reproducibility and potentially save/script-specific. Reproduce from a clean sequence and inspect explosive ownership/targeting before treating as engine logic.

#### [#269 — `partyMemberPrepLoadInstance: Can't find script!`](https://github.com/fallout2-ce/fallout2-ce/issues/269)

**Type:** Map transition/script error report.  
**Problem:** In Modoc, the user set dynamite in the john and climbed ladders; an error appeared during a death/map transition. The author later clarified it was not a hard crash—the death video played—and suspected dying while loading a new map.  
**CE take:** Lower priority unless reproducible. Clarify whether the missing script is expected for a dead party member or indicates bad transition ordering.

#### [#246 — Crash on centipede attack (Sonora)](https://github.com/fallout2-ce/fallout2-ce/issues/246)

**Type:** Mod-specific combat crash report.  
**Problem:** With AddressSanitizer and Sonora 1.14–1.15, loading the attached save and skipping the turn reportedly crashes during a centipede attack. The report mentions the centipede using a scorpion AI packet.  
**CE take:** Reproduce with the exact mod version/save and current CE. Check whether this is related to the other Sonora object-lifetime reports (#126, #158) or a separate combat AI/data issue.

#### [#165 — Clicking upper info screen moves inventory in barter](https://github.com/fallout2-ce/fallout2-ce/issues/165)

**Type:** Barter input bug.  
**Problem:** After looking at an inventory item and using the transfer arrows, clicking the upper grid/info window can move the inventory as well.  
**CE take:** Straightforward UI hit-testing/state regression to reproduce and fix.

#### [#158 — Sonora: crash using Monster Skull on Bike](https://github.com/fallout2-ce/fallout2-ce/issues/158)

**Type:** Mod-specific crash report, AddressSanitizer.  
**Problem:** The attached save reportedly crashes when using a monster skull on a bike with ASan enabled. The author lacked a useful stack trace.  
**CE take:** Reproduce with the supplied save and exact Sonora version. Verify whether current builds still fail and collect a fresh trace; potentially related to object-use lifetime issues.

#### [#126 — Crash using glasses on Bemis (Sonora)](https://github.com/fallout2-ce/fallout2-ce/issues/126)

**Type:** Mod-specific crash report.  
**Problem:** Using repaired glasses on Henry Bemis crashes in Sonora. No save is available; the provided macOS stack trace enters `itemGetType` from the default item-use path.  
**CE take:** Hard to validate without a save. Attempt if the encounter is easy to reach; inspect null/stale object handling in `itemGetType` and the use-item path.

#### [#84 — Empty companion Ripper crashes when ammo is dropped during combat](https://github.com/fallout2-ce/fallout2-ce/issues/84)

**Type:** Mod-specific combat crash report.  
**Problem:** In a Sherief's Ripper save, dropping Micro Nuclear Cells during combat crashes. The reporter traced it to ammo caliber comparison in `weaponCanBeReloadedWith`; the ammo appears not to match the Ripper even though it is its ammo in Sonora.  
**CE take:** Reproduce with the save and data files. Check whether the custom weapon/ammo proto data is malformed or whether the compatibility logic assumes vanilla caliber IDs.

#### [#83 — Sonora: crash when picking up power armor](https://github.com/fallout2-ce/fallout2-ce/issues/83)

**Type:** Mod-specific crash / object lifetime report.  
**Problem:** The attached save crashes when using power armor. The report shows a freed/poisoned target object later used by script lookup during `_obj_use`; skipping one `objectDeallocate()` call made the armor enter inventory.  
**CE take:** Reproduce with ASan and inspect script-driven destruction during item use. Avoid retaining or using an object pointer after script code destroys it; likely high value as a general correctness issue if confirmed.

### Feature requests, polish, and developer improvements

#### [#882 — Option to keep `fallout2.cfg` clean](https://github.com/fallout2-ce/fallout2-ce/issues/882)

**Type:** Configuration behavior request.  
**Problem:** CE writes defaults for every supported setting after first run. The user wants an option to leave the config containing only explicitly set values.  
**CE take:** Low-risk usability request. Consider if config parsing already supports defaults without writing them; document precedence and whether users can still discover supported options.

#### [#686 — Outline dead critters hidden behind scenery](https://github.com/fallout2-ce/fallout2-ce/issues/686)

**Type:** Gameplay/UI enhancement.  
**Problem:** Dead critters can fall behind scenery or shoot-through walls, making loot difficult or impossible to target. The request proposes outlining and allowing clicks on the hidden body when hovering over the obstructing object, similar to recent item highlighting.  
**CE take:** Worth evaluating as an optional accessibility/QoL feature. Ensure it doesn't interfere with selecting the foreground scenery or alter vanilla interaction unexpectedly.

#### [#554 — Fallout Tactics full-sized button clicks](https://github.com/fallout2-ce/fallout2-ce/issues/554)

**Type:** Input/UI enhancement.  
**Problem:** Request to trigger a button when clicking anywhere in its full visual bounds rather than only its red-circle hit area, following Fallout Tactics behavior.  
**CE take:** Consider as an accessibility/usability option. Audit button-specific hitboxes and avoid broad changes where the smaller target is intentional.

#### [#446 — Change talking head during conversation](https://github.com/fallout2-ce/fallout2-ce/issues/446)

**Type:** Dialogue scripting feature request.  
**Problem:** Add a command to change the talking head, mood, and background during an ongoing conversation, possibly at the start of a dialogue node.  
**CE take:** Mod capability. Consider if dialogue tooling can expose this cleanly and safely without breaking existing head animation/state.

#### [#398 — Touch screen issues (iPad/Android)](https://github.com/fallout2-ce/fallout2-ce/issues/398)

**Type:** Platform usability/enhancement bundle.  
**Problem:** Requests touch-mode alerts and save screens, larger touch targets, tap-to-pick/tap-to-place inventory behavior, and pressed button states. The issue has multiple comments and groups several mobile interaction gaps.  
**CE take:** Relevant to mobile builds. Break into independent, testable tasks and prioritize touch target sizing and reliable inventory manipulation.

#### [#355 — Use handles instead of pointers for objects passed to scripts](https://github.com/fallout2-ce/fallout2-ce/issues/355)

**Type:** Script API/memory safety design request.  
**Problem:** Proposes passing handles instead of raw object pointers into scripts to reduce stale pointer/use-after-free risk.  
**CE take:** High architectural value but broad compatibility impact. Consider alongside #592 and existing script ABI; likely needs a versioned API or migration plan.

#### [#318 — Improve keycode mapping](https://github.com/fallout2-ce/fallout2-ce/issues/318)

**Type:** Script compatibility/API enhancement.  
**Problem:** sfall scripts use Windows DIK and VK keycodes, while CE and Tim Cain's engine use neither. The proposal is to map key identifiers in a platform-independent way while retaining compatibility with common script conventions.  
**CE take:** Useful for cross-platform mods. Review current key APIs and compatibility requirements before changing mappings; preserve legacy key behavior where possible.

#### [#302 — Scroll blocking at non-vanilla resolutions](https://github.com/fallout2-ce/fallout2-ce/issues/302)

**Type:** Resolution/scroller behavior enhancement or bug.  
**Problem:** Scroll blockers do not properly restrict scrolling beyond the intended view area at non-vanilla resolutions; the report illustrates vanilla blocker geometry versus the larger visible area.  
**CE take:** Reproduce at expanded resolutions. This may be a correctness bug in how scroll blockers are interpreted against the viewport, with implications for maps designed for high resolutions.

#### [#264 — Compile for Windows 98](https://github.com/fallout2-ce/fallout2-ce/issues/264)

**Type:** Legacy platform support request.  
**Problem:** Asks about accepting patches to compile CE for Windows 98, potentially requiring MinGW/Open Watcom and SDL 1.  
**CE take:** Niche platform request with substantial toolchain and dependency costs. Pursue only if retro hardware support is an explicit project goal.

#### [#222 — Possible visual glitch in options menu](https://github.com/fallout2-ce/fallout2-ce/issues/222)

**Type:** Visual bug report, uncertain vanilla parity.  
**Problem:** A 2-pixel light highlight appears at the lower-left of each options button and looks distracting to the reporter.  
**CE take:** Compare against original assets/rendering and fix only if it is a CE rendering artifact.

#### [#206 — Animate location scroll in World Map](https://github.com/fallout2-ce/fallout2-ce/issues/206)

**Type:** UI enhancement.  
**Problem:** Animate scrolling through multiple world-map locations so the player does not lose their place. References an earlier PR discussion.  
**CE take:** Low priority polish. Consider if the existing location-list navigation is confusing and animation can be added without slowing interaction.

#### [#167 — Visual glitches in barter, loot, inventory, and use-item-on screens](https://github.com/fallout2-ce/fallout2-ce/issues/167)

**Type:** UI polish bundle.  
**Problem:** Reports arrows fading into the background, barter button alignment issues, unclipped button shadows, and missing disabled states at list boundaries across several screens.  
**CE take:** Split into discrete fixes. Button clipping/alignment are likely actionable; disabled states are a usability improvement. Check against vanilla visuals and current screen redesigns.

#### [#146 — World map location buttons sometimes gain extra height](https://github.com/fallout2-ce/fallout2-ce/issues/146)

**Type:** Intermittent UI rendering bug.  
**Problem:** Scrolling world map locations can leave buttons with extra height; reporter says it seems random and asks a prior patch author whether they saw it.  
**CE take:** Reproduce across repeated scroll/open/close cycles and inspect button redraw/rectangle reset.

#### [#138 — Inventory button is wrong](https://github.com/fallout2-ce/fallout2-ce/issues/138)

**Type:** Art/UI mismatch report.  
**Problem:** The inventory button appears too small for the button background graphics.  
**CE take:** Compare the FRM state/scale and hitbox with original assets; likely a small visual alignment fix if confirmed.

#### [#134 — Easier weapon reload by dropping ammo onto a weapon](https://github.com/fallout2-ce/fallout2-ce/issues/134)

**Type:** Quality-of-life request.  
**Problem:** Dropping ammo onto a weapon requires choosing a quantity, which is tedious in Sonora where stacks may contain one round. Suggestions include defaulting to all or invoking the reload action, with the latter limiting partial reloads.  
**CE take:** Consider an optional/default behavior that preserves partial reloads. Stronger case for a mod/config option than changing semantics globally.

#### [#162 — Config setting for extra load/save slots](https://github.com/fallout2-ce/fallout2-ce/issues/162)

**Type:** Configuration request.  
**Problem:** Extra load/save slots exist, but the reporter wants an option to restore the 100% default slot count. The author planned to contribute an `ExtraSaveSlots` setting.  
**CE take:** Small and reversible compatibility/config option. Check whether it has since been implemented or superseded before work.

### Mod support trackers and project maintenance

#### [#784 — Ecco support tracker](https://github.com/fallout2-ce/fallout2-ce/issues/784)

**Type:** Mod compatibility tracker.  
**Problem:** Ecco Lite is described as partially supported/playable; Ecco is not. Remaining unchecked needs include hooks, metarules, drugs files, and derived stats; several checklist items are already marked complete.  
**CE take:** Use as a compatibility backlog only if Ecco support is a project goal. Implement specific safe requirements rather than treating every sfall opcode/hook as mandatory.

#### [#711 — Olympus 2207 support tracker](https://github.com/fallout2-ce/fallout2-ce/issues/711)

**Type:** Mod compatibility tracker.  
**Problem:** Olympus 2207 is said to mostly work but has not been extensively tested. The long checklist documents opcodes, hooks, offsets, and metarules used by the mod and remaining gaps.  
**CE take:** Useful test matrix for mod compatibility. Prioritize gameplay-blocking items, not raw opcode parity—some listed hardcoded offsets are inherently incompatible with a reimplementation.

#### [#699 — Mutants Rising support tracker](https://github.com/fallout2-ce/fallout2-ce/issues/699)

**Type:** Mod compatibility tracker.  
**Problem:** Tracks Mutants Rising requirements; many sfall features are marked implemented, while a debug menu and `ObjCanSeeObj_ShootThru_Fix` remain unchecked in the issue text.  
**CE take:** Use as a regression checklist when testing Mutants Rising. Verify the current branch/comments before adding any missing feature.

#### [#668 — Type-safe enum usage tracker](https://github.com/fallout2-ce/fallout2-ce/issues/668)

**Type:** Code quality/maintenance plan.  
**Problem:** Tracks migration from integer constants to strongly typed enums in stages: adopt enum types in APIs, stabilize casts/operators, then move toward scoped enums. Intended to reduce invalid values and make misuse visible.  
**CE take:** Valuable ongoing engineering work, not a bug request. Make incremental changes with ordinary code review and builds; keep this tracker as status rather than duplicating it.

#### [#559 — Native support for Inventory Filter mod](https://github.com/fallout2-ce/fallout2-ce/issues/559)

**Type:** Mod compatibility feature request.  
**Problem:** Inventory Filter scripts rely on sfall opcode `read_int` and unsafe reads/writes against hardcoded executable addresses, so they do not work on CE. The report notes CE already has some native inventory-filter functionality and asks about completing it natively.  
**CE take:** Do not implement arbitrary memory-address opcodes for compatibility. Identify the user-visible filtering behavior and expose a supported CE API or native feature if demand justifies it.

#### [#447 — Deobfuscation checklist](https://github.com/fallout2-ce/fallout2-ce/issues/447)

**Type:** Project maintenance checklist.  
**Problem:** Lists source files and complexity scores that remain to be deobfuscated/renamed for readability.  
**CE take:** Engineering hygiene, not a defect. Use when planning cleanup work and avoid mixing large mechanical renames with behavior changes.

#### [#403 — Hero Appearance Mod](https://github.com/fallout2-ce/fallout2-ce/issues/403)

**Type:** Mod port/support tracker.  
**Problem:** Documents the scope of porting sfall's Hero Appearance mod: selection UI, alternate art path lookup, FID/list handling, and script opcodes.  
**CE take:** Feature initiative rather than a bug. Prioritize only if CE wants first-class Hero Appearance support; the original mechanism depends on sfall internals and needs a CE-native design.

#### [#378 — FO2Tweaks compatibility tracker [SUPPORTED]](https://github.com/fallout2-ce/fallout2-ce/issues/378)

**Type:** Mod compatibility tracker.  
**Problem:** Documents FO2Tweaks opcode and hook usage; title marks it supported, with details/checklist serving as compatibility reference.  
**CE take:** Keep as a regression reference; no generic bug implied by the open state.

#### [#203 — Et Tu support tracker](https://github.com/fallout2-ce/fallout2-ce/issues/203)

**Type:** Mod compatibility tracker.  
**Problem:** Et Tu largely runs in CE but the issue says it is not recommended for a full playthrough because some behaviors remain incomplete or incorrect. Checklist entries cover Fallout 1 mechanics and related behavior.  
**CE take:** Compatibility project. Review unchecked/high-impact items and latest comments against a defined Et Tu support goal.

#### [#196 — RPU support tracker [SUPPORTED]](https://github.com/fallout2-ce/fallout2-ce/issues/196)

**Type:** Mod compatibility tracker.  
**Problem:** States RPU is fully supported except that the Slot Jinxer perk does not display (it still works). It also lists optional RPU components using lower-level filesystem and hero-style functions.  
**CE take:** Not a broad engine bug. The perk display is the clearest remaining user-visible issue; confirm whether it is still open in current CE. Keep optional component requirements separate from core RPU support.

#### [#195 — sfall `perks.ini`](https://github.com/fallout2-ce/fallout2-ce/issues/195)

**Type:** sfall compatibility / feature request.  
**Problem:** Requests configurable perk definitions and thresholds, referencing sfall's implementation and Et Tu as the motivation.  
**CE take:** Consider if configurable perk data is required for Et Tu or other supported mods. Prefer a CE-native configuration/data model over a literal copy of sfall internals.

## Suggested workflow

1. Reproduce the gameplay/UI/platform reports on the current CE branch, retaining the exact saves, data/mod versions, OS, and configuration.
2. Resolve or update the clearly reproducible defects first; close out stale reports when a newer build already fixed them.
3. Keep mod trackers as compatibility tests. Require a concrete mod workflow and safe API design before adding sfall compatibility surface.
4. Treat the visual and QoL requests as product choices; decide whether each should be optional, configurable, or vanilla-compatible.

## Limits

- This review does not run the attached saves or inspect issue patches/source discussions in depth.
- Some titles and bodies do not line up (#929), and some reports are explicitly uncertain about vanilla behavior (#222, #278, #726). Clarify before assigning implementation work.
- GitHub's open state is not proof that the issue is still current, especially for old visual reports and support trackers. Check issue comments and current CE behavior first.
