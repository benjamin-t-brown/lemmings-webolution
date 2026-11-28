# gl-perf-003: resident GPU level geometry (attempt 1, Claude): NOT IMPLEMENTED, scope blocker

Status: no production change. `git diff -- src` is empty and the tree equals HEAD. Acceptance criteria 1 to 5 are **not met**.
Smoke gate: pending (the supervisor runs it). The only checks I ran are the measurements below.

## Why it did not fit in this attempt
Camera-by-uniforms needs the CPU producers to emit world-space data, and today they emit camera-projected triangles
(source-traced, not run):
- `src/app/main.cpp:983-1046` `prepareLevelScene` calls `BackdropScene::prepareStage(camera, ...)` for Primary, Legacy,
  GadgetEffect, FluidPipe, FluidGate, Secondary and TeleportEffect, `scene->prepareTube(camera, ...)`,
  `prepareCounterGates(camera, ...)`, `prepareExplosionDecals(camera)` and `prepareActors(camera, ...)`.
- `src/app/BackdropScene.cpp:1446` builds each vertex with `adaptPackedSceneMeshVertex(camera.cx + focalX*x/z, camera.cy - focalY*y/z, z, scale, projectionBias, ...)`.
  Triangles with non-positive depth are rejected per triangle (`projectionRejected`, lines 1450, 1624, 1682, 1727). Billboards and sprite quads
  are camera-facing, and the Secondary dispatch and kind-5 predicates take the camera.
- `HardwareLevelScene.cpp` `prepare()`/`append()` then copies those screen-space `SceneRasterVertex` values into `Vertex{x, y, viewZ, rhw}`;
  its vertex shader only maps them to clip space.
- Resident geometry therefore needs world-space (or node-local plus matrix) output from `prepareStage` and `prepareTube`, a vertex shader
  that applies `worldToView`, the perspective divide and the per-vertex projection bias, and a GPU-side stand-in for the per-triangle
  rejection and the camera-dependent predicates. This is a rewrite of the producers (about 4,000 lines: `BackdropScene.cpp`, `TubeScene.cpp`)
  plus re-proving parity on every scene. I judged it unsafe to start under a 50-minute budget with a 108-workload matrix still to run.

## Measurements taken (to guide the next attempt)
`build/gl-perf-003/m1/runs.tsv` (script `build/gl-perf-003/matrix.py`, summary `summ.py`): GL only, MM_CLIMB_002 and E19_KF_2, all
modes, scales and pointer, three runs each, one Release build equal to HEAD semantics (see the experiment below).
Worst-run GL p95 at scale 2, no pointer: MM_CLIMB_002 rest 0.44 ms, rotate 0.79 ms; E19_KF_2 rest 0.95 ms, rotate 1.45 ms. Mean upload per frame:
MM_CLIMB_002 rest 60 KB, rotate 246 KB; E19_KF_2 rest 191 KB, rotate 370 KB. Mean preparation: 0.12 / 0.39 ms and 0.48 / 0.85 ms.
So E19_KF_2 would still miss the 0.8 ms p95 and 0.15 ms preparation limits, and rest uploads exceed 32 KB.

## Experiment (reverted)
I added a CPU shadow copy in `HardwareScene::upload` so that an identical rebuild skips `glBufferData`. Result in `m1`: no change at rest
(MM_CLIMB_002 61 KB to 60 KB, E19_KF_2 194 KB to 191 KB) and preparation 0.01 to 0.02 ms higher, so it was removed.
A temporary stderr probe (also removed) showed why: on MM_CLIMB_002 at rest, two geometry uploads of 20,400 and 40,080 bytes still happen
in nearly every frame. Their vertices differ between frames, so some stage prepared per frame is animated scenery (inference: Secondary and/or
Legacy/GadgetEffects; I did not attribute the passes). Resident buffers would still need per-frame data for that scenery, or GPU-side animation
(node matrices and UV offsets as uniforms) to reach the 32 KB rest limit.

## Suggested split for the next attempts
1. Attribute the per-frame uploads at rest to passes and node kinds (hatch, pad beam, flipper, water UV); decide which animate on the GPU.
2. Make `prepareStage` for Primary and the tube emit view-independent vertices (one buffer per level leg); move projection and bias into the mesh vertex shader
   with camera matrices in a uniform block (ES 3.0 compatible); keep the CPU path for software and `--gl-exact` unchanged.
3. Take target size, viewport and projection from `LevelLayout` (the hardware scene already sizes from `frame.camera.width/height`; `main.cpp:1997` and
   `FrontendWindow.cpp:127` still disable portrait for GL), then the layout change only resizes targets.
4. Rebuild hatch and pick queries from the camera matrix and cached data (E19_KF_2 spends 0.17 ms there).

## Cleanup and checks not run
Probe sources and executables: none left under `build/gl-perf-003/` besides the matrix script, summary script, logs and CSVs.
Not run: smoke_tests build, replays, Emscripten build, images and heatmaps, window scales 1/2/3 comparison, the 108-workload matrix with software.

## Handoff
No source change. Camera-by-uniform resident geometry requires the producers to emit world-space data; a CPU-side skip-identical-upload experiment gave no gain and was reverted.
Next: split gl-perf-003 as above, starting with the per-pass attribution of rest uploads; Opus or higher, one pass per attempt.

What to check: nothing has changed for play. Level MM_CLIMB_002, `--renderer gl`, rest and rotate: expect the same picture and timing as gl-perf-002.
