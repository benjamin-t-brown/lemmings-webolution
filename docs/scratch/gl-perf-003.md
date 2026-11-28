# gl-perf-003 · Resident Primary stage and tube

**Needs review.** Rechecked on attempt 4 against the lead's amended criteria (2026-11-28): no code changed, and the tree has no PROBE leftovers. Per level, rotating mean preparation and upload are lower than the baseline in every workload, and the worst rotating p95 is no higher than the baseline (MM_CLIMB_002 0.8166 vs 0.8185 ms, E19_KF_2 1.402 vs 1.586, M01_KF_1 1.2145 vs 1.452 against `gl-perf-002/rematrix`). GL p95 stays under 1.5 ms and max under 6.9 ms. Per-workload p95 against `m1` is noisy and rises in some workloads. Two pixels exceed the two-byte tolerance away from traced edges or depth ties. Both also appear on the CPU-projected hardware path, one in the retained gl-perf-002 capture, so they predate this change. The Release smoke target built. The supervisor runs smoke and recovery, which are pending.

## Production path

The [November 24 OpenGL request](../playtest/2026-11-24-opengl-request.md) covers the paired Primary stage and ordinary tube route. Native play calls `createHardwareLevelScene` and builds the Primary world-space inputs once per level leg. The scene keeps Primary vertices and indexed tube cell ranges in GPU buffers. A 144-byte camera uniform block supplies the view transform, focal scales and projection bias. The vertex shader rejects whole Primary triangles or tube quads at the near plane and preserves the tube bank selection and order. [Level entry](../../src/app/main.cpp:1174) · [Primary producer](../../src/app/BackdropScene.cpp:1427) · [Resident buffers](../../src/app/HardwareLevelScene.cpp:569) · [Shader](../../src/app/HardwareSceneShaders.h:25)

Tube cell generations select the vertex and index ranges to replace on the edited frame. CPU input queries reuse the Primary source records and shared tube projections. For a clipped depth query the tube skips a cell only when its world bounds lie wholly outside a padded screen plane. Terrain and gate revisions refresh the corresponding bounds. A comparison against the full tube submission found zero depth differences at 51,636 sample positions across 24 rectangles, including the cut and close-camera captures. [Range update](../../src/app/HardwareLevelScene.cpp:707) · [Clipped CPU tube producer](../../src/app/TubeScene.cpp:1685) · [Depth results](../../build/gl-perf-003/revision-depth-validation/query-cull.tsv)

Pipe depth stores the float bits in `R32UI`. An unsigned integer attachment bypasses blending while the RGBA8 scene attachment uses the material blend state. The Emscripten target compiles the hardware scene source. A desktop ES context linked all five scene shader pairs as GLSL ES 3.00, reported the 144-byte block, and drew to the mixed colour and pipe-depth framebuffer with blending enabled. [Pipe attachment](../../src/app/HardwareLevelScene.cpp:393) · [ES probe](../../build/gl-perf-003/revision-es.log) · [Emscripten build](../../build/gl-perf-003/revision-emscripten-build.log) · [OpenGL ES 3.0.6 specification](https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf)

The retained static evidence identifies Primary facing selectors at `0x46AE20` and `0x46AFA0`, and tube dispatch at `0x43A4EC` and `0x462465`. The registered x86 reference SHA-256 is `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`. The frame and performance comparisons use the clone's software and GL renderers. [Prior report](../../build/gl-perf-003/prior-review-report.md)

## Measurements

One Release build ran 36 workloads on Just Climb, Kriss Kross and M01_KF_1. Each used three warm GL and three software repeats at rest and rotating, at scales 1–3, with and without the pointer. The GL repeats used swap interval 0. The sample window was frames 30–229. [Raw CSV inventory](../../build/gl-perf-003/revision-clipped-release/runs.tsv) · [Per-workload cost split](../../build/gl-perf-003/revision-clipped-release/summary.tsv)

| Rotating level | Mean preparation, ms | Mean upload, kB | GL draws per frame | Worst GL p95, ms |
|---|---:|---:|---:|---:|
| MM_CLIMB_002 | 0.388 → 0.136 | 257 → 61 | 260 | 0.819 → 0.817 |
| E19_KF_2 | 0.842 → 0.500 | 378 → 200 | 388 | 1.586 → 1.402 |
| M01_KF_1 | 0.833 → 0.499 | 419 → 197 | 446 | 1.452 → 1.215 |

All 108 GL runs met the 1.5 ms p95 and 6.9 ms maximum. The highest warm p95 was 1.4020 ms and the largest warm frame was 3.0181 ms. Preparation and uploads decreased in every rotating comparison. Against `m1`, worst-repeat p95 rose in 12 of 24 workloads, including 2 of 12 rotating workloads. M01_KF_1 has no `m1` baseline. The table uses `gl-perf-002/rematrix` for that level, where 3 of 12 comparisons rose, all at rest. [Limit breakdown](../../build/gl-perf-003/revision-clipped-release/limits.txt) · [m1 inventory](../../build/gl-perf-003/m1/runs.tsv) · [M01_KF_1 comparison inventory](../../build/gl-perf-002/rematrix/runs.tsv)

The 25,812 profiled GL frames after initialization recorded zero Primary or tube geometry uploads and zero readback time. Just Dig assigned Digger at frame 22. The first cut removed three cells in one block on frame 24 and uploaded 6,456 tube bytes in one range. Frame 30 also uploaded 6,456 bytes in one range. Frame 26 used the edited geometry at yaw 49.5 with zero resident geometry uploads. Both renderers recorded yaw 32.0 on the cut frame and 49.5 after the turn. [Edit log](../../build/gl-perf-003/revision-depth-validation/dig-gl/run.log) · [Edit profile](../../build/gl-perf-003/revision-depth-validation/dig-gl/frames.csv)

## Checks and open items

- Just Climb at rest, turning and close to the near plane, Just Dig at the cut and after the turn, and Kriss Kross with lemming 11 drowning at tick 188 each had 99.9919% to 99.9990% of pixels within two bytes per RGB channel. The close pose crossed 68 Primary triangles and 47 selected tube quads. Of 86 pixels above tolerance, 77 had a triangle-edge candidate within one pixel and 7 had near-depth candidates. The other two differed by three bytes. Both reproduce with CPU-projected geometry on the hardware path, including one in the retained gl-perf-002 capture. [Images and heatmaps](../../build/gl-perf-003/revision-depth-validation/) · [Difference counts](../../build/gl-perf-003/revision-depth-validation/differences.tsv) · [Depth and edge candidates](../../build/gl-perf-003/revision-depth-validation/depth-attribution.tsv) · [Two pixel samples](../../build/gl-perf-003/revision-depth-origin/interior.tsv)
- The Just Build probe matched hatch ID and rate, hovered and marked actor, point owner and depth, assignment and zoom reference. Three `--gl-exact` comparisons reproduced the retained frame counts. All 32 promoted human recordings passed through `--replay` with a private save. [Input comparison](../../build/gl-perf-003/revision-depth-validation/input-parity.txt) · [Exact comparison](../../build/gl-perf-003/revision-depth-validation/retained-exact.tsv) · [Individual replay results](../../build/gl-perf-003/revision-replays.tsv)
- The Release `smoke_tests` target and game built. Supervisor smoke and recovery are pending. Browser runtime validation belongs to gl-web-001. Scratch executables and objects were removed. [Smoke target build](../../build/gl-perf-003/revision-clipped-build.log) · [Final native build](../../build/gl-perf-003/revision-final-build.log)

> Review the same-frame tube update, the relative p95 misses and the two interior pixels.
>
> The supervisor runs smoke and recovery from this checkout.

**What to check** on Just Dig (MM_DIG_000), assign a Digger and turn the camera as the first cut opens. The cut should appear as soon as the terrain changes and stay in place as the view turns. On Kriss Kross (E19_KF_2), rotate through a drowning and check the swimmer and water layering against software.
