# Open sfall issues: CE triage

> **Temporary work reference.** A triage snapshot of sfall's open issues, kept while this fork's sfall migration and parity fixes are checked against them. Not a description of this fork and not maintained. Delete it once the in-scope issues are handled. Which fork changes touch which issue: [ISSUE_CHANGE_CROSSWALK.md](ISSUE_CHANGE_CROSSWALK.md).

**Reviewed:** 2026-12-17  
**Source:** [sfall-team/sfall open issues](https://github.com/sfall-team/sfall/issues)  
**Scope:** 17 issues reported open by GitHub at review time. Issue status and summaries can change; confirm the linked discussion before implementing anything. These are sfall reports, not verified Fallout 2 CE defects.

## Summary

The list mixes engine bugs, sfall scripting and compatibility gaps, graphics/runtime concerns, and mod-author feature requests. The best candidates for CE investigation are issues that describe incorrect game behavior or crashes independent of sfall's scripting API: weapon drop/destroy flags (#541), the `fs_copy` crash (#247), voiced floating one-liners (#581), and DX9 high GPU usage (#322). Verify each against our own engine and current build before treating it as a CE bug.

Requests around sfall's script compiler, opcodes, hooks, and configuration are mostly upstream sfall scope. Some have CE value if they identify a missing capability needed by mods, but they should be considered as compatibility/features rather than bugs. The broader requests with the clearest potential value are portable Hero Appearance assets (#251), safer script data access (#479), and optional imported script symbols (#489).

### Suggested triage

| Priority | Candidate | Recommendation |
| --- | --- | --- |
| Investigate as possible CE bug | [#541](https://github.com/sfall-team/sfall/issues/541), [#247](https://github.com/sfall-team/sfall/issues/247), [#581](https://github.com/sfall-team/sfall/issues/581) | Reproduce on vanilla/CE and identify whether the faulty code path exists in our engine. Fix only if present. |
| Investigate if CE's DX9 renderer is affected | [#322](https://github.com/sfall-team/sfall/issues/322) | Measure uncapped frame rate, GPU load, and timing behavior. Rendering architecture may differ from sfall. |
| Consider for mod compatibility | [#251](https://github.com/sfall-team/sfall/issues/251), [#479](https://github.com/sfall-team/sfall/issues/479), [#489](https://github.com/sfall-team/sfall/issues/489) | These improve asset packaging/localization or script robustness and may matter to CE mod support. Scope depends on our APIs. |
| Defer unless a target mod needs it | [#545](https://github.com/sfall-team/sfall/issues/545), [#540](https://github.com/sfall-team/sfall/issues/540), [#521](https://github.com/sfall-team/sfall/issues/521), [#518](https://github.com/sfall-team/sfall/issues/518), [#466](https://github.com/sfall-team/sfall/issues/466), [#289](https://github.com/sfall-team/sfall/issues/289), [#195](https://github.com/sfall-team/sfall/issues/195), [#6](https://github.com/sfall-team/sfall/issues/6) | Feature/API requests; assess demand and maintainability before adding CE-specific equivalents. |
| Low priority / likely workaround exists | [#602](https://github.com/sfall-team/sfall/issues/602) | Recent discussion identifies a script-side workaround; the reporter says they will withdraw the request for now. |
| Upstream toolchain issue | [#349](https://github.com/sfall-team/sfall/issues/349) | Applies to sfall's script compiler behavior; not a CE runtime bug unless we ship or depend on the affected compiler. |

## Issue-by-issue notes

### Likely bugs or defects

#### [#541 — Broken `DAM_DROP` and `DAM_DESTROY` flags (Vanilla bug)](https://github.com/sfall-team/sfall/issues/541)

**Type:** Gameplay bug report.  
**Problem:** On a hit, `DAM_DROP` reportedly fails to drop the target's weapon, while `DAM_DESTROY` can destroy the attacker's weapon instead of the target's. The report attributes this to `show_damage_to_object` passing attacker/attack-weapon arguments through the drop/destroy operations regardless of which critter's damage flags are being processed.  
**CE take:** Strong candidate to reproduce. If CE shares this logic, fix the target/weapon selection. Keep the behavior aligned with intended vanilla semantics and check both normal attacks and critical-failure paths.

#### [#581 — Voice-acted floating one-liners don't play until you've talked to the voiced NPC](https://github.com/sfall-team/sfall/issues/581)

**Type:** Audio/gameplay bug report.  
**Problem:** Floating one-liners with attached ACM audio are silent until the player has first heard the NPC's voiced talking-head dialogue. The reporter works around it by putting audio in `SFX` and calling `play_sfx`.  
**CE take:** Reproduce with a fresh game and an NPC never spoken to. Investigate sound/resource initialization and the distinction between Speech and SFX paths. Good candidate if CE aims to preserve mod-authored voice behavior.

#### [#247 — Crash after simple `fs_copy`](https://github.com/sfall-team/sfall/issues/247)

**Type:** Crash report (sfall filesystem override).  
**Problem:** With `UseFileSystemOverride` enabled, loading a save and entering the menu reportedly crashes after a global script invokes `fs_copy(path, path)` on an ACM file. The report tested sfall 4.1.5, 4.1.6, and 4.1.9.  
**CE take:** Lower certainty because the reproducer depends on sfall's filesystem override and is old. Check whether our filesystem API has equivalent same-source/destination behavior and reproduce only if the feature exists.

#### [#322 — Unnecessary high and GPU-unfriendly framerate in DX9 mode](https://github.com/sfall-team/sfall/issues/322)

**Type:** Performance/rendering defect report, labeled enhancement/help wanted.  
**Problem:** sfall/HRP DX9 reportedly runs at 300–1000+ FPS, causing GPU noise and heat; refresh-rate capping reportedly makes gameplay too slow, and even a 200 FPS cap feels sluggish. The author points to alternative wrappers as examples of a different pacing solution.  
**CE take:** Check only if our DX9 path has the same uncapped render loop. Measure frame pacing and CPU/GPU usage before changing it; ensure simulation timing is independent of render caps.

#### [#349 — Empty statements not working?](https://github.com/sfall-team/sfall/issues/349)

**Type:** Compiler bug report.  
**Problem:** A script macro that expands to a statement ending in a semicolon causes an “expecting ';'” compile error when the macro call itself is also followed by a semicolon. The issue says the behavior differs from expected convenience documented for empty statements and notes it was reopened.  
**CE take:** Primarily a compiler/toolchain concern. Consider only if CE ships or maintains this compiler, or if our target mod workflow relies on it.

### Feature requests and scripting/API improvements

#### [#602 — Read or set game speed from scripts](https://github.com/sfall-team/sfall/issues/602)

**Type:** Script API / usability request.  
**Problem:** Scripted sequences need to adjust floating-text display duration to current game speed. Reading `ddraw.ini` is unreliable when players change speed in-game; setting game speed during a cut-scene or exposing an in-game setting is suggested.  
**Discussion status:** In the latest comments, contributors debate forcing normal speed during UI-locked sequences. A suggested script workaround based on `SpeedMulti#` was accepted by the reporter, who said they would withdraw the request for now. The issue remains open in the issue list, but demand may have cooled.  
**CE take:** Low priority unless CE users/modders report the same need. If revisited, prefer letting scripts read live speed or a script-side workaround over forcing speed changes globally.

#### [#545 — Add buttons to vanilla interface windows from scripts](https://github.com/sfall-team/sfall/issues/545)

**Type:** UI scripting feature request (`feature`, `research`).  
**Problem:** Existing scripted buttons belong to managed sfall windows, not built-in game windows. Drawing a button is possible, but reliably handling clicks on a vanilla window without overlay-window/HRP overlap problems is not. A workaround uses mouse hooks and window detection.  
**CE take:** Modding capability, not a bug. Consider if CE has a stable widget/window abstraction that can support both drawing and input while respecting scaled layouts.

#### [#540 — Let AI use called shots when appropriate](https://github.com/sfall-team/sfall/issues/540)

**Type:** AI feature request (`feature`, `scripting`).  
**Problem:** The author describes conditions for AI aimed shots: sufficient AP, weapon support, a frequency roll, difficulty-based intelligence threshold, and a hit chance meeting the AI packet minimum.  
**CE take:** Optional combat-balance feature. Evaluate only with a specific design goal; it changes enemy behavior and can affect difficulty/mod balance.

#### [#521 — Change displayed weapon damage through a script hook](https://github.com/sfall-team/sfall/issues/521)

**Type:** UI/script hook request.  
**Problem:** `HOOK_ITEMDAMAGE` changes calculated damage but not the minimum/maximum damage shown for weapons or unarmed attacks in inventory menus, so displayed values can disagree with actual damage.  
**CE take:** Consider if CE supports damage-modifying hooks. A display hook could help custom damage systems, but should make the source of displayed values clear and avoid promising a range that combat does not use.

#### [#518 — Let `set_drugs_data` work without `drugs.ini`](https://github.com/sfall-team/sfall/issues/518)

**Type:** Configuration/API suggestion.  
**Problem:** The author wants `set_drugs_data`, especially `NumEffects`, to work without a configured `drugs.ini`.  
**CE take:** Small convenience request. Check whether CE requires this configuration for the data model; consider only if script-set values can be defined safely without it.

#### [#489 — Optional importing of variables/procedures](https://github.com/sfall-team/sfall/issues/489)

**Type:** Script interoperability feature request (`feature`).  
**Problem:** Scripts need a way to test whether an exported variable/procedure exists before importing it. This would let a mod use optional communication with another global script without crashing or requiring that mod.  
**CE take:** Good compatibility candidate if CE implements imported/exported script symbols. A presence check or optional import can reduce hard dependencies between mods.

#### [#479 — Functions marked safe can still perform unsafe memory access](https://github.com/sfall-team/sfall/issues/479)

**Type:** Scripting safety/API design enhancement.  
**Problem:** `get/set_proto_data` accept byte offsets without range checks, while `get/set_object_data` permit direct pointer/offset access even when `UnsafeScripting` is disabled. Proposed options include bounds/type checks, disabling or deprecating unsafe accessors, or replacing them with typed field APIs. The author notes compatibility breakage risk and portability issues.  
**CE take:** Relevant to CE's scripting boundary and binary-compatibility promises. Audit our equivalent APIs; favor typed access and validation where feasible, and document compatibility impact before restricting existing scripts.

#### [#466 — O(1) check for key existence in map arrays](https://github.com/sfall-team/sfall/issues/466)

**Type:** Script array API enhancement.  
**Problem:** There is no constant-time way to distinguish a missing map key from a key whose value is zero. Iterating `array_key` is O(n); lookup arrays also have constraints around zero values.  
**CE take:** Consider only if CE has compatible map arrays or a script API layer; likely low priority unless scripts show a real performance or correctness need.

#### [#289 — Dynamically register new protos](https://github.com/sfall-team/sfall/issues/289)

**Type:** Modding/content loading feature request.  
**Problem:** A runtime registration function could add protos and descriptions without editing shared `.lst` files, improving compatibility when multiple mods add content. The proposal is analogous to `add_extra_msg_file`.  
**CE take:** Potentially useful for mod packaging, but touches prototype IDs, save compatibility, and load order. Needs a design for stable IDs and collisions before implementation.

#### [#251 — Un-hardcode Hero Appearance paths](https://github.com/sfall-team/sfall/issues/251)

**Type:** Packaging/localization feature request.  
**Problem:** Hero Appearance assets and message paths are hardcoded in sfall, making it harder to package the mod like a normal `.dat` and to integrate appearance text with translation tooling. The request suggests including the appearance name in message paths.  
**Discussion status:** Older comments describe support for packing FRMs into individual DATs and loading message files from folders, but the reporter still described limitations around packaging the mod under a mods directory and translation-tool integration. Treat the request as potentially partially addressed and verify current sfall/CE behavior before starting work.  
**CE take:** Worth considering if CE includes or supports Hero Appearance. Translation-friendly resource lookup would improve portability; first establish which parts remain broken in current versions.

#### [#195 — Improve debug log format](https://github.com/sfall-team/sfall/issues/195)

**Type:** Developer tooling enhancement.  
**Problem:** The author asks for forced line breaks, script names, and timestamps in debug logs to make output easier to inspect.  
**CE take:** Low-risk quality-of-life improvement if CE has comparable script logs. Check current log structure before acting; this is not a player-facing bug.

#### [#6 — Combat AI hooks](https://github.com/sfall-team/sfall/issues/6)

**Type:** Long-running research/feature request (`research`).  
**Problem:** Investigate hooks for customizable AI behavior, with examples including flanking, morale systems, playable cover, and AI awareness of new weapon types such as smoke grenades.  
**CE take:** Broad research umbrella, not a single actionable defect. Treat as separate design proposals tied to specific AI behaviors and mods.

## Notes and limitations

- The classifications and recommendations above are a first-pass read of issue titles and reported descriptions, not independent reproductions or code audits.
- Several issues are old, and some have comment activity without a clear resolution in the issue body. Check current comments and CE/sfall source before implementation.
- An upstream issue labeled “bug” or “feature” does not establish that the same behavior exists in CE. Validate on the CE build and supported data/mod setup.
