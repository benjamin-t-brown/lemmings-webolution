# teleport-spin-out-001

[Playtest 31 H5](../playtest/2026-11-29-playtest-31.md) reports that a lemming spins into a portal and appears walking at its partner on Lock In (node 43, `M16_MG_1`). The clone granted Walker immediately after relocation in `World::stepTeleporting`. The source recording is `build/lead/pt31/M16_MG_1-1795971169481916100-1.replay`. The second observation route is The Lone Ranger (node 38, `MM_TELE_003`).

## Original static evidence

The registered `Lemmings Revolution/Lemmings Revolution.exe` is x86, SHA-256 `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`. Targeted Ghidra pseudocode was cross-checked against instructions and vtable bytes. The static session closed without a snapshot. [New REA evidence](../../build/teleport-spin-out-001/static-rea.json) · [Retained round 16](../../old/docs/scratch/phase3-round16-teleport.md) · [Retained animation clock](phase-a6-actor-anim-clock.md)

| Address | Shipped behavior supported by the instructions |
| --- | --- |
| `0x434998`, `0x4349AD`, `0x435675`, `0x43528C` | The reader loads the departure and arrival clip names into pad `+0xA8/+0x128`. The departure attaches type `0x28` from the source name. After the snap, the pad attaches a fresh type `0x28` from its partner's arrival name if populated. All six pads across the two observed levels supply `cartwheel` in both fields. |
| `0x41A310`, vtable `0x4B0C1C`, `0x41A1DA`, `0x41A20C` | Type `0x28` initializes `+0x18` to four and binds the authored clip at entry zero. It enables forward looping through `0x43CFC8` → `0x468BD9`. The update decrements on a clip completion flag (`0x41A23A` → `0x43CFAF` → `0x468BA3`) and rebinds the clip each time before the fourth completion. The cartwheel is played forward again on arrival. The four wraps are the end condition. The installed 16-entry, rate-2 strip and the 0.06-second controller threshold imply a nominal 1.92 seconds of clip time for four wraps. |
| `0x41A35D`, `0x41B590`, vtable `0x4B0CE8`, `0x41B5DC` | The fourth completion replaces type `0x28` with type `0x2C`. Type `0x2C` selects no new clip, has no local motion code, and returns zero remaining update time. `0x434B0F` owns the intervening pad wait and relocation. Its destination-pose copy at `0x435156`–`0x435182` precedes the second type `0x28` attachment. |
| `0x434FAE`–`0x43508D`, `0x434F29`–`0x434F95`, `0x41BDBA` | During the arrival spin, the pad writes X along the lemming's facing from the partner's center by up to six world units, using completed cycles plus the current clip's time. It writes partner Y + 2.0 and partner Z − 0.1. On detecting the arrival type `0x2C`, the pad attaches Walker via `0x42F8B9` and clears the temporary presentation setting. Walker entry selects `walk`. |
| `0x45A0E9`–`0x45A111` | Skill eligibility exits before dispatch while type `0x28` is attached, covering both spins in the original. |

The installed clip names came from the source-built compiled-level reader and are logged in the two frame sequences. No original runtime observation ran for this task. [Lock In pad names](../../build/teleport-spin-out-001/frames/M16_MG_1/gl/run.log) · [The Lone Ranger pad names](../../build/teleport-spin-out-001/frames/MM_TELE_003/gl/run.log)

## Clone implementation and observation

`World::stepTeleporting` still snaps and registers the partner on the existing departure schedule. It enters `TeleportArrival` at frame zero after the existing arrival gadget event. `World::step` holds that state through three 5 Hz ticks, and `World::canAssign` refuses skills during the spin. Normal movement and local exit and fluid checks resume with Walker. `LemmingMotionTracker::observePosition` already snaps across the two stationary states. `LemmingAnimTracker::advance` resets the clip clock on the state change. `TubeScene::injectedWalkersFromWorld` sends the new `cartwheel` pose to the same software and GL actor preparation. Pairing, departure cartwheel and four-count rule, gadget sound dispatch, pad latch, hover and depth code are untouched. [World](../../src/sim/World.cpp) · [Clip selection](../../src/app/LemmingAnim.cpp) · [Actor preparation](../../src/app/TubeScene.cpp)

**Provisional clone behavior.** Each arrival holds the existing partner feet position and radial lane for 600 ms, the clone's current departure duration. It uses the existing forward cartwheel playback and tick schedule. The four-wrap duration, intermediate wait, outward motion in X, Y and Z offsets and presentation gain remain original fidelity questions for the clone. The clone keeps its existing departure assignment rules.

The installed levels ran from their normal hatches with no gameplay input in native software and hardware OpenGL. Each sequence has nine composed frames and a CSV with the computed position, clip and temporal entry. Lock In arrived at `(149,27)` at level time 9.0 s. The Lone Ranger arrived at `(241,31)` at 17.0 s. Both display distinct cartwheel poses through +500 ms, then `walk` at +600 ms and movement on subsequent updates. In the contact sheet, rows are Lock In software and GL, then The Lone Ranger software and GL. Columns are +0, 100, 200, 300, 400, 500, 600 and 800 ms. [Frame sequences](../../build/teleport-spin-out-001/frames/) · [Contact sheet](../../build/teleport-spin-out-001/frames/arrival-detail.png) · [Observation source](../../build/teleport-spin-out-001/frames.cpp)

## Checks and recordings

- Native `smoke_tests` and Emscripten `webolution` built. The fast source test passed and checks the departure delay, relocation, arrival duration and skill eligibility, and exit from the latched pad. Seven focused smoke-labelled tests passed, including the installed teleport sweep. The sweep previously observed relocation as `Teleporting → Walker`; it now observes `Teleporting → TeleportArrival` with the same coordinates, facing, bounds and re-entry checks. The first run exposed a stale `ratVictim` flag copied into the new Bamboo Maze test world after the extra 600 ms. That fixture now discards the orphaned flag while retaining all pad latches and the two-actor re-entry assertion. [Native build](../../build/teleport-spin-out-001/native-build.log) · [Final smoke target build](../../build/teleport-spin-out-001/native-smoke-final-build.log) · [Unit run](../../build/teleport-spin-out-001/arrival-unit.log) · [Focused smoke](../../build/teleport-spin-out-001/focused-smoke.log) · [Fixture diagnosis](../../build/teleport-spin-out-001/softlock-diagnostic.log) · [Emscripten build](../../build/teleport-spin-out-001/emscripten-build.log)
- The CLI checked both promoted recordings for the 18 teleport levels plus the H5 recording. All recordings stay as supplied. [Commands and exact results](../../build/teleport-spin-out-001/replays.tsv)

| Recording | Result |
| --- | --- |
| The Lone Ranger, `MM_TELE_003-1795374979657686700-1.replay` | Diverges at step 11381, level clock 46.123 s. Expected 26 spawned, 0 saved and 1 dead. Actual 26 spawned, 0 saved and 0 dead. The added hold delays actors reaching later hazards. The exact actor behind the missed death was not identified. |
| The Lone Ranger, `MM_TELE_003-1795419339808551800-7.replay` | Diverges at step 5399. The assignment expects actor 1 walking at `(73,57)` and finds the walker at `(79,57)`. The arrival hold shifts when the actor walks to the assignment cell. |
| Lock In, `M16_MG_1-1795971169481916100-1.replay` | Reproduces the recorded return to the map at step 69056 with 0/11 saved. |

The clone ran with inherited SDL dummy audio and private LocalAppData. The frame probe executable and object files were removed. Browser runtime and human playtest acceptance remain pending.

**Handoff** `teleport-spin-out-001` is `needs_review`.\
**Next action** Run the supervisor smoke profile and review both Lone Ranger divergences under the replay retirement policy.

**What to check** On Lock In (node 43) and The Lone Ranger (node 38), let a lemming enter a pad and turn the camera toward the linked pad. Expect a second cartwheel at the partner, then walking in the original facing without bouncing back through the portal.
