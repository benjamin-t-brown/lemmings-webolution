# Teleport timing on Under and Up.

Playtest 32 K1 (node 44, `M17_MT_1`) called for a lemming to walk into the departure pad, be caught and pulled in, disappear, then emerge from the partner and walk on. The shipped clone incremented the departure frame in both `World::stepTeleporting` and the common step tail. It spent 600 ms spinning in place, then snapped straight to the partner's stationary arrival spin. [Playtest 32 K1](../playtest/2026-12-12-playtest-32.md#defects)

## Original static evidence

Ghidra 12.1.4 inspected the registered x86 `Lemmings Revolution.exe`, SHA-256 `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`. The session closed without a snapshot. The pad updater's pseudocode was cross-checked against its instructions and constants. The durations calculated from the clip are nominal. [REA evidence](../../build/teleport-timing-001/static-rea.json) · [Retained clip clock and vtables](teleport-spin-out-001.md) · [Installed pad records](../../build/teleport-timing-001/probe-dep-final.log)

| Phase | Shipped instructions and level data | Duration on Under and Up. |
| --- | --- | --- |
| Catch | AABB call `0x4354CB → 0x430BA1`, exclusion check `0x435501`, then attach type `0x28` at `0x435675`. Constructor `0x41A317` initializes state `+0x18` to four wraps. | On overlap |
| Align | Countdown 4 and 3 at `0x434D8C–0x434E58`. Forward cartwheel at the caught X. Y and Z interpolate from the caught pose to source pad Y + 2 and Z − 0.1. | Two wraps, nominal 0.96 s |
| Pull in | Countdown 2 and 1 at `0x434E5D–0x434F0A`. X interpolates to the pad centre at the aligned Y/Z. `0x42E254` doubles the requested extents, so the sprite shrinks from a 32-unit rectangle to zero before the renderer's size adjustment. Both spins set controller view phase 0.5 at `0x4356B8` and `0x4352D2`. | Two wraps, nominal 0.96 s |
| Hidden wait | Fourth wrap attaches type `0x2C` via `0x41A35D → 0x41B590`. `0x434D37` clears actor visibility. Reader `0x434952–0x43495D` loads a double into pad `+0xA0`, which `0x43553D–0x43554F` copies into the visit. `0x4350BB–0x4350DB` subtracts elapsed time until it is negative. All four installed pads store 3.0. | 3.0 s authored, with relocation on the update that takes it below zero |
| Emerge and release | `0x435156–0x435188` copies the partner pose and restores visibility. `0x43528C` attaches a fresh forward cartwheel. `0x434FAE–0x4350B1` advances up to six units in the incoming facing at partner Y + 2 and Z − 0.1 while growing from zero to the full rectangle. On type `0x2C`, `0x434F7E–0x434F95` attaches Walker and clears the size and view overrides. | Four wraps, nominal 1.92 s |

## Clone implementation and evidence

`readTeleportLinks → loadRetailLevelReport` carries the source pad's authored wait into `World::stepTeleporting`. `World::step` catches the actor and resumes walking at the end of the arrival spin. The existing departure cue is sent at catch and the partner cue at relocation, when emergence starts. `LemmingMotionTracker::positionOf` samples the staged pose on current level time. `LemmingAnimTracker::poseOf` uses the same progress to sample four cartwheel wraps. `injectedWalkersFromWorld → prepareNativeSprite` applies visibility and scale to the actor path shared by native rendering and picking. The hidden actor retains its slot, and the existing contact latches still govern re-entry.

**Provisional clone choices.** Each nominal 1.92 s spin takes 2.0 s at 5 Hz. The strict negative wait check quantizes the 3.0 s authored wait to 3.2 s. The fallback for missing or invalid wait data is 600 ms. Sprite sizes use the clone's usual cartwheel size as their full-size reference. The sim holds the source and partner cells during each effect and commits up to six cells of outward travel at release, stopping at solid terrain. The draw pose settles into the walking height and lane in the last wrap. Hazard contacts therefore use the sim cells during the effect. Original live frame timing and hazard contact during transit remain unverified.

The source-built OpenGL clone recorded 89 frames per camera from the normal hatch with no assignments, using dummy audio and private LocalAppData. The two views follow the same first actor from source pad centre x=33 to partner x=36. [Departure sequence](../../build/teleport-timing-001/frames-final/M17_MT_1/dep/sequence.csv) · [Partner sequence](../../build/teleport-timing-001/frames-final/M17_MT_1/arr/sequence.csv) · [Probe source](../../build/teleport-timing-001/frames.cpp) · [Partner log](../../build/teleport-timing-001/probe-arr-final.log)

| Level time | Observed clone phase |
| --- | --- |
| 7.6–8.5 s | Walker approaches the source. |
| 8.6–9.5 s | Catch at x=27. Cartwheel aligns from world Y 52 and lane 0.75 toward Y 54 and lane 0.4. |
| 9.6–10.5 s | Actor spins and shrinks toward x=33. The last visible sample is at x=32.4. |
| 10.6–13.7 s | Actor is absent from both views. |
| 13.8–15.7 s | Emergence starts at x=36. The first nonzero sprite sample is at 13.9 s. |
| 15.8 s onward | Walker starts at x=42 and moves beyond the partner pad. |

## Checks

- `smoke_tests` built and all 95 smoke-labelled CTests passed, including the 102-level sweep. The teleport sweep recorded zero immediate re-entries on Lock In (`M16_MG_1`), Under and Up. and The Lone Ranger (`MM_TELE_003`). [Target build](../../build/teleport-timing-001/smoke-target-final-build.log) · [CTest](../../build/teleport-timing-001/ctest-smoke-final.log) · [Teleport sweep](../../build/teleport-timing-001/softlock-final/visits.csv)
- The bounded-transit checks now account for the four-wrap pull and each pad's authored wait. The first focused run caught a rat punch at the M19_MT_1 destination edge. The directed pad 1 left-facing fixture suppresses its rats and retains the exit, no-bounce and rearm assertions. The natural sweep retains installed hazards. The arrival and motion legacy expectations now follow the intended relocation and walker release phases. Legacy tests remain for milestone sign-off. [Focused run](../../build/teleport-timing-001/focused-smoke-final.log) · [Rat trace](../../build/teleport-timing-001/m19-directed-diagnostic.log) · [Directed results](../../build/teleport-timing-001/softlock-final/directed.csv)
- The 30 promoted replay headers have no overlap with the 18 installed pad levels. No recording qualified for a replay run. The probe executable and object files were removed. [Replay coverage](../../build/teleport-timing-001/replays-final.tsv)

**Handoff** `teleport-timing-001` is `needs_review`.  
**Next action** The supervisor's smoke profile, including recovery, is pending. Review the phase transitions in the next human playtest.

**What to check** On Under and Up. (node 44), let a lemming walk into the first pad. Expect it to spin and shrink into the pad, disappear for about three seconds, then grow out of the lower partner pad and walk on without bouncing back.
