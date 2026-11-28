# gl-perf-004 · Resident Secondary stage and GPU node poses (attempt 4, partial)

**Needs review.** Criteria 2 and 3 are met, and criterion 4 is met except for a lever/teleporter hover run. Criterion 1 is met on its numbers (at most 32 KB per frame outside the HUD) but not in its strict wording: counter gates, explosion decals, FluidGate, Legacy billboards, Secondary sprites and actors still build their geometry on the CPU each frame. The supervisor smoke gate is pending; my own `ctest -L smoke` run passed 95 of 95.

## What changed (production path)

- **Secondary meshes and billboards are resident.** `BackdropScene::prepareResidentStageMeshes(…, Stage::Secondary, …, &ResidentStageMeshes)` ([BackdropScene.cpp](../../src/app/BackdropScene.cpp)) emits node-local triangles. Every (node, material) pair is a pose slot, and branch-0 billboards become node-posed billboard triangles. It records each node's triangle ranges in `ResidentStageMeshes::nodeRanges`. `residentStageNodes` poses the same slots every frame, so spins move the matrix and **water UVs scroll through a per-slot UV offset** instead of rebuilt vertices.
- **Dispatch order is the only per-frame mesh input.** `prepareStage(…, residentMeshes=true)` still runs `dispatchSecondaryChildren` (depth sort and the original gates) and records `PreparedStage::residentOrder`, which lists mesh and billboard nodes in dispatch order, each with the number of CPU draws that precede it. Sprites (branch 1) stay on the CPU.
- **GPU side** ([HardwareLevelScene.cpp](../../src/app/HardwareLevelScene.cpp)): `buildSecondarySteps` turns that order into one 16-bit index list (32-bit if the stage has more than 65,535 vertices) and uploads it only when it changed. `drawSecondary` interleaves indexed resident runs with the CPU billboard and sprite runs in dispatch order, so blending order matches software. If the CPU frame is complete, for example after a query materialized it, the old path draws instead (`PreparedStage::residentMeshes`).
- **Pose texture**: six RGBA32F texels per slot (three basis rows, translation and visibility, unused, UV offset). Only changed rows are written with `TexSubImage2D`. **The camera eye in node space is no longer uploaded.** The vertex shader derives it with `inverse(mat3)` from the pose and the camera uniform ([HardwareSceneShaders.h](../../src/app/HardwareSceneShaders.h)). Rotating no longer rewrites the pose texture. Billboards use the same slot pose (`projectionKind == 3`).
- Camera-built stream vertices (`StreamVertex`) quantize the tint to bytes, 28 B per vertex instead of 40 B.
- **Upload attribution**: `FrameProfile` gains `gl_pose_texture_*`, `gl_sprite_stream_*` and `gl_hud_upload_*` columns. The compositor's overlay uploads (`NativeCompositor.h`) go to the HUD column.
- Everything uses ES 3.0 / WebGL2 constructs only: `texelFetch`, `inverse`/`determinant` on `mat3`, `TexSubImage2D`, element buffers with `BufferSubData`, RGBA32F textures. No mapping, persistent buffers or geometry shaders. Software and `--gl-exact` producers are unchanged.
- Two bugs found while testing and fixed: a node-bounds index written before the vector grew (crashed `MM_CLIMB_002` at rest), and the facing test needing the node-space eye.

## Measurements

Release build, `build/gl-perf-004/matrix.py` (the gl-perf-003 harness, extended to all upload columns): MM_CLIMB_002, E19_KF_2 and M01_KF_1, rest and rotate, scales 1–3, no pointer and pointer, 3 GL and 3 software runs each (216 runs), swap interval 0. Baseline is the accepted `build/gl-perf-003/final-release/runs.tsv`. [Runs](../../build/gl-perf-004/final/runs.tsv) · [Per-workload summary](../../build/gl-perf-004/summary.tsv) · [p95, mean vs worst repeat](../../build/gl-perf-004/p95-compare.tsv).

Averages over the 6 workloads of each level and motion (gl-perf-003 → now; software mean is 2.3–6.8 ms):

| Level / motion | Preparation ms | Mean ms | p95 ms (mean of repeats) | Upload B/frame (incl. HUD) | Draw calls | Hatch queries ms |
|---|---|---|---|---|---|---|
| MM_CLIMB_002 rest | 0.137 → 0.014 | 0.318 → 0.260 | 0.433 → 0.341 | 62,137 → 2,175 | 258 → 260 | 0.07 → 0.17 |
| MM_CLIMB_002 rotate | 0.131 → 0.015 | 0.607 → 0.439 | 0.763 → 0.519 | 61,431 → 5,284 | 260 → 268 | 0.37 → 0.35 |
| E19_KF_2 rest | 0.513 → 0.047 | 0.899 → 0.845 | 1.117 → 1.063 | 198,761 → 19,734 | 388 → 391 | 0.20 → 0.63 |
| E19_KF_2 rotate | 0.506 → 0.048 | 1.256 → 1.052 | 1.492 → 1.258 | 199,735 → 26,327 | 388 → 397 | 0.60 → 0.87 |
| M01_KF_1 rest | 0.492 → 0.041 | 0.804 → 0.751 | 0.956 → 0.879 | 193,882 → 11,026 | 454 → 458 | 0.10 → 0.53 |
| M01_KF_1 rotate | 0.505 → 0.043 | 1.155 → 0.962 | 1.379 → 1.116 | 196,886 → 19,908 | 446 → 455 | 0.51 → 0.80 |

GPU p95 is 0.11–0.19 ms. Against the criterion:

- **Mean preparation** is lower in 36 of 36 GL workloads.
- **GL p95 ≤ 1.5 ms**: 34 of 36 using the worst of three repeats. The two failures are E19_KF_2 rotate at scale 2 with pointer (1.70, one noisy repeat; the other two repeats are 1.13 and 1.11) and scale 3 with pointer (1.74, same pattern). gl-perf-003 had these same workloads at 1.66 and 1.80, and it exceeded 1.5 ms in more.
- **GL p95 not above gl-perf-003**: 29 of 36 using the worst repeat and 31 of 36 using the mean of the repeats. The exceptions are single noisy repeats, mostly in rest workloads; no workload is slower in median.
- **GL max ≤ 6.9 ms**: 36 of 36 (worst 4.08 ms).
- **Upload outside the HUD ≤ 32 KB**: 36 of 36 (worst 26.3 KB, E19_KF_2 rotate at scale 3). HUD is a separate column, about 1.7–2.5 KB per frame.
- **Hatch-query cost rose** (the right-hand column) because the queries now materialize the full CPU stages for the displayed pose (`prepareCpuGeometry` → `full()`), which used to be paid in preparation. That cost is gl-perf-005's job (queries from cached data). It is the main remaining item in the frame, and it is why p95 gains are smaller than the preparation gains.

Per-pass upload attribution at rest and rotating (mean B/frame, [CSV columns](../../build/gl-perf-004/final/)): E19_KF_2 rest has Secondary 4.5 KB (CPU sprites plus the index list), pose texture 4.2 KB (spinning and water slots), Fluid 1.4 KB, Legacy 0.2 KB, sprite stream 3.5 KB and HUD 1.7 KB. Rotating adds about 3.7 KB of Secondary sprites, and the pose texture stays at 4.2 KB. **No terrain, tube, Primary, Legacy mesh, Pipe, Gadget or Teleport geometry is uploaded in these frames.**

## Pixel comparison with software (same frame, 640×480)

[Images and heatmaps](../../build/gl-perf-004/frames/differences/) · [Counts](../../build/gl-perf-004/frames/differences/counts.tsv) · [Edge bands](../../build/gl-perf-004/frames/differences/edgebands.tsv). Percent of pixels within two bytes per channel: menu 100%, map 100%, Just Climb rest 99.994% and rotating 99.993%, Just Dig after a dig 99.994% (first edit and after rotating), Kriss Kross with a drowning 99.986%, Just Bomb 99.88–99.99% over 14 frames, teleporter (MM_TELE_003, ticks 30/120/300) 99.947–99.951%, and hovered actor and hatch 99.997%. `--shot` frames of MM_CLIMB_002, E19_KF_2 and M01_KF_1 at ticks 40 and 180: 99.86–99.99%.

Where the bad pixels are: 80–100% of them in each frame lie within one pixel of an image edge (a neighbour differing by more than 16 in either frame), which is the triangle-edge band. The exception is Just Bomb frames 1, 4, 9 and 12, with 370 bad pixels of which 250 are interior. They form one cluster in the upper right (x 570–640, y 95–135) that is identical to the retained gl-perf-002 capture (372 bad pixels, 352 in the cluster), so it predates this task. I did not trace it to an object.

## Other checks

- **Pick, hover, highlight**: the input probe (`revision-input`) reports `result app=0 hatch=1 rate_changed=1 mark=1 point=1 assign=1 zoom=1` for both software and GL, with the same actor, hatch and pointer values ([GL](../../build/gl-perf-004/frames/input-mark-gl/run.log), [software](../../build/gl-perf-004/frames/input-mark-software/run.log)). The query code is unchanged and uses the CPU path. A lever or teleporter hover run was not done; the teleporter frames above are not hover frames.
- **Software and `--gl-exact` unchanged**: the nine software capture PNGs and 79 `--gl-exact` and compare PNGs (exact menu/map, MM_CLIMB_002 rest and rotate, E19_KF_2, dig, drowning, opt-in) have the same MD5 as the gl-perf-002 retained frames, and all exact probes exited 0 ([log](../../build/gl-perf-004/exact.out)).
- **Emscripten** target compiled and linked ([log](../../build/gl-perf-004/emscripten-build.log)).
- **ES 3.0 probe**: the resident mesh vertex and fragment shaders (with `inverse`, `determinant`, `texelFetch`) link on an `SDL_GL_CONTEXT_PROFILE_ES` 3.0 context (ES 3.2 driver), with the Camera block at 144 bytes: PASS ([log](../../build/gl-perf-004/check-es.log)). No browser run.
- **Replays**: all 32 recordings under `docs/playtest/replays/` pass `--replay` with no divergence ([TSV](../../build/gl-perf-004/replays.tsv)). These are headless simulation runs, so they only show that simulation is unaffected.
- **Smoke**: Release `smoke_tests` and `webolution` built ([log](../../build/gl-perf-004/build-smoke3.log)); `ctest -L smoke` passed 95 of 95 ([log](../../build/gl-perf-004/ctest-smoke3.log)). The supervisor smoke and recovery run is pending.
- Probe and scratch executables and objects under `build/gl-perf-004/` were deleted; sources, logs and frames are kept.

## Limitations and unknowns

- **Not converted (CPU, camera-projected, rebuilt each frame):** counter gates, explosion decals, FluidGate, Legacy billboards, Secondary sprites (the 3.7 KB rotate increment above) and actors. Their per-frame upload is small in the measured levels, but counter-gate, decal and actor levels (for example a blast) were measured only for pixels, not for upload. The strict "uploads no gate, decal or scenery geometry" wording is therefore not demonstrated for them.
- LevelLayout sizing, HUD upload-on-change and cached-data queries are left to gl-perf-005. The resident shaders still read the camera from the uniform block, so a layout change needs no geometry rebuild. I did not test a non-640×480 layout.
- Float `inverse(mat3)` in the shader replaces the double eyeLocal of the CPU. The pixel counts changed by a few pixels either way (for example E19_KF_2 tick 40: 163 → 306 bad pixels, M01_KF_1 tick 180: 208 → 207), and every scene stays above 99.86%.
- p95 numbers vary by ±0.3 ms between matrix passes on this machine. I ran the whole matrix twice during development; only the final pass is retained and reported.

Handoff: Secondary meshes and billboards, with spinning nodes and scrolling water UVs, now draw from resident node-local geometry, a pose texture and a per-frame index list. Preparation is 10× lower and non-HUD uploads are 2–26 KB per frame at rest and rotating on all three levels.
Handoff: counter gates, decals, FluidGate, Legacy billboards, Secondary sprites and actors still upload every frame, and the hatch query cost (now 0.5–0.9 ms) is the largest remaining CPU item; both belong to gl-perf-005.

**What to check:** on MM_CLIMB_002 (Just Climb), E19_KF_2 and M01_KF_1, rest and rotate the camera. Water should scroll, spinning scenery should turn, and billboards and torches should face the camera exactly as under `--renderer software`. On MM_BOMB, E19_KF_2 (drowning) and MM_TELE_003, the portals, the blast and the water should look the same as software.
