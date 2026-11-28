# gl-perf-004 · Resident stage meshes with GPU node poses (partial, attempt 2)

**Needs review, criteria not fully met.** Animated Legacy, GadgetEffect, FluidPipe and TeleportEffect roots (hatch sway, exit bob, levers, pads, crabs, hazards) now draw from resident node-local vertices posed by a per-frame node-matrix texture, so they no longer re-upload geometry. The Secondary stage, FluidGate stage, counter gates, decals and actors are **not** converted. Rest and rotate uploads stay above the 32 KB limit on E19_KF_2 and M01_KF_1 (about 90–98 KB, almost all Secondary). The 108-workload matrix, the Emscripten build and the ES probe were not run: the worker budget ran out. The supervisor smoke gate is pending.

## What changed (production path)

- `BackdropScene::prepareResidentStageMeshes` ([BackdropScene.cpp](../../src/app/BackdropScene.cpp)) now also emits animated roots. Their corners and facing plane are node-local and each triangle carries a node slot. It returns node-local bounds per node. `OwnedRoot::animated` still marks roots a presentation call rewrites. Hidden animated roots keep their slots.
- `BackdropScene::residentStageNodes` walks the same animated roots in the same order each frame and returns the node-to-world matrix, the camera eye in node space (`eyeLocal(world - eye)`, the same inverse the static facing plane used) and the root's visibility. `prepareLevelScene` in [main.cpp](../../src/app/main.cpp) calls it every frame into `PreparedLevelScene::residentNodes`, so a camera move or an animation step rebuilds no mesh.
- `prepareStage(..., residentMeshes)` now skips all mesh records of the four resident stages (not only static roots). Billboards, sprites, fluid and Secondary keep the CPU path.
- `HardwareScene::syncResidentNodes` ([HardwareLevelScene.cpp](../../src/app/HardwareLevelScene.cpp)) writes five RGBA32F texels per node (three basis rows, translation and visible flag, node-space eye) into a per-stage texture only when a pose changed, counted as a plain upload. The node-local bounds, transformed each frame, extend the depth range. `ResidentVertex` gains a node slot (attribute 7, -1 = world space). The resident vertex shader ([HardwareSceneShaders.h](../../src/app/HardwareSceneShaders.h)) fetches the node with `texelFetch` and transforms the corner and its three peer corners. Features used: RGBA32F texture, `texelFetch`, `TexImage2D`, vertex attribute 7, all in ES 3.0 and WebGL2. No readbacks, barriers or queries added.
- Software and `--gl-exact` producers are unchanged (`prepareStage` default arguments).

## Measurements (Release, scale 1, no pointer, one GL run each, frames 30–229)

[CSVs and summary](../../build/gl-perf-004/n1/summary.tsv), per-pass columns via [attr.py](../../build/gl-perf-004/attr.py).

| Workload | Preparation ms (gl-perf-004 before → now) | p95 / max ms | Upload B/frame | Draw calls | Remaining per-frame geometry upload |
|---|---|---|---:|---:|---|
| MM_CLIMB_002 rest | 0.125 → 0.067 | 0.40 / 1.57 | 22,537 | 257 | Secondary 20,400 B |
| MM_CLIMB_002 rotate | 0.129 → 0.063 | 0.61 / 1.49 | 24,111 | 259 | Secondary ~18,400 B |
| E19_KF_2 rest | 0.518 → 0.293 | 0.96 / 1.44 | 98,525 | 388 | Secondary 83,040, Fluid 1,440, Legacy 240 |
| E19_KF_2 rotate | 0.491 → 0.301 | 1.29 / 1.48 | 98,353 | 385 | Secondary ~81,900, Fluid ~2,070 |
| M01_KF_1 rest | 0.373 → 0.296 | 0.92 / 1.15 | 89,962 | 454 | Secondary 83,040, Fluid 2,400, Legacy 480 |
| M01_KF_1 rotate | 0.383 → 0.324 | 1.40 / 1.81 | 93,620 | 448 | Secondary ~81,900, Fluid ~2,400 |

Legacy geometry upload at rest fell from 40,080 / 99,996 / 54,240 B to 0 / 240 / 480 B (the remainder is Legacy billboards). Criterion 1 is met only on MM_CLIMB_002 (22–24 KB, no HUD split). Criterion 2: GL p95 and max are within 1.5 / 6.9 ms in these runs and preparation is lower than the previous attempt, but I did not run scales 2–3, the pointer runs, the software runs, or compare against the accepted gl-perf-003 CSVs, so that criterion is not demonstrated.

## Checks

- Headless GL against software frames (`--shot`, scale 1), pixels within two bytes per channel: MM_CLIMB_002 99.9932% (21 bad, isolated, max 114); E19_KF_2 99.9434% at tick 40 and 99.8558% at tick 180 (443 bad); M01_KF_1 99.9277% / 99.9333%. All above 99.5%. I did not trace the bad pixels to edges or ties, and no heatmaps were made. The menu, map, Just Dig, Kriss Kross drowning, Just Bomb, teleporter and hover scenes were not compared. [Differences](../../build/gl-perf-004/px/differences.tsv)
- All 32 promoted recordings run with `--replay` pass ([results](../../build/gl-perf-004/replays.tsv)). Those runs are headless simulation and do not draw with GL, so they show only that nothing diverged.
- Release `smoke_tests` and `webolution` built ([log](../../build/gl-perf-004/build-smoke2.log)); `ctest -L smoke` passed 95 of 95 ([log](../../build/gl-perf-004/ctest-smoke2.log)). Supervisor smoke and recovery are pending.
- Not run: pick/hover comparison, `--gl-exact` comparison, Emscripten build, ES probe. Pick and hover use the unchanged CPU path (`ensureCpuGeometry` rebuilds full stages).
- No scratch executables were built under `build/gl-perf-004/`.

## Remaining

1. Secondary stage (20–83 KB/frame): `dispatchSecondaryChildren` orders meshes, billboards and sprites by camera depth, so it needs resident node-local meshes plus a per-frame index list in dispatch order (about 12 B per triangle instead of 120 B), and the water UV tracks as a uniform offset.
2. FluidGate stage (1–2 KB), Legacy billboards, counter gates, explosion decals, instanced actors.
3. The full 108-workload matrix, the remaining pixel scenes, the Emscripten build and the ES probe.

Handoff: animated Legacy/GadgetEffect/FluidPipe/TeleportEffect roots now pose on the GPU from a node-matrix texture; Legacy uploads at rest are near zero and preparation is about halved on Just Climb and E19_KF_2.
Handoff: Secondary, FluidGate, counter gates, decals, actors and the full matrix are still open, so acceptance criteria 1–4 are not all met.

**What to check:** on MM_CLIMB_002 (Just Climb) at rest and rotating, the hatch and exit should sway and bob exactly as before, and the same under `--renderer software`. On E19_KF_2 and M01_KF_1 pipes, levers, pads and gravity shafts should look unchanged while the camera rotates.
