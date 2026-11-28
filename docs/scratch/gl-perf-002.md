# gl-perf-002: ordinary GL play on normal GPU drawing (attempt 4, Claude)

Status: **partly met.** Release builds, matrix and image checks ran on the final tree. Two matrix limits are not met:
GL first present is slower than software in all 108 workloads, and GL p95 is above 1.5 ms in 4 of 108 (rotate cases).
Smoke gate: pending (the supervisor runs it).

## What this attempt found and changed
- The committed tree did **not compile**: a leftover `TMP icon/scale/show` timing `fprintf` in
  `src/app/SdlWindow.hpp` had a newline inside its string literal. The probe is removed (file now equals 8169659).
- `src/web/WebGlPresenter.cpp` (gl-web-001) no longer compiled in the Emscripten build because an earlier attempt added
  a required `borrowedColour` parameter to `NativeCompositor::allocateTarget`. It now defaults to 0
  (`src/app/NativeCompositor.h:78`). `build/gl-perf-002/final-web-build.log`: Emscripten software/web build links.
- **E19_KF_2 rotate hitches** (the 66 ms max in the previous 144 Hz matrix). Per-frame trace
  (`build/gl-perf-002/native-144hz-final/E19_KF_2-rotate-2x-none-gl-1.csv`): frame 0 swap 113 ms, frame 47 scene 15.8 ms,
  frame 49 swap 65 ms. Cause (inference from timing): the drowning, carried-brick and blue-sky targets, and the first
  depth blit, were allocated lazily mid-play. Fix in `HardwareLevelScene.cpp`: `warmUp()` runs once per target size
  from `draw()` (flag `warm_`, set in `resize()`). It allocates and touches the fluid-depth, sky, actor, brick and probe
  targets and does both depth snapshots. `prepareSky()` is split out of `fillSky()`; `prepareEffects(actors, all)`
  can force every target. Result (`build/gl-perf-002/hitch/`): no frame after 0 exceeds 3 ms, and frame 0 is 16 ms
  instead of 191 ms.
- Previous attempt's `glGetError` reductions (unmeasured then) stay.

## Production call path (source-traced, then run)
`main.cpp` level loop creates `app::createHardwareLevelScene(*glCompositor->programCache())` when the native GL
presenter is active, `--gl-exact` is absent and no GL comparison option is set; otherwise `createOpaqueGpu` builds the
exact path of phases 3 to 7. `HardwareScene::draw` uses one mesh program, `glDepthFunc`/`glDepthMask`/
`glBlendFuncSeparate`, one draw per material batch, sprite draws per actor, no texture barrier, no destination copy,
no readback. Frame profile CSVs show `gl_readback_ms` = 0 and `gl_query_ms` about 0.001 ms (asynchronous timer queries).
Pick, hover and highlights use the displayed frame's prepared CPU data (`nativeLevelQueries`), not GPU pixels.
Exact mode: `build/gl-perf-002/final-checks.log` and `frames-final/checks.tsv` (26 checks incl. exact-menu-map,
exact-MM_CLIMB_002 rest/rotate, exact-E19_KF_2, exact-dig, exact-opt-in, exact-drowning, compare-*), all exit 0.

## Matrix (criterion 2)
Release `build/cmake/gcc-release/webolution.exe`, 144 Hz display, levels MM_CLIMB_002, MM_E1_4SKILLS, E19_KF_2,
E20_MG_1, MM_ALL_8_001, M01_KF_1 x rest/rotate/fast x scale 1,2,3 x pointer none/320,240 = 108 workloads,
3 runs each. GL runs: `build/gl-perf-002/final-matrix/runs.tsv` (all 6 levels, M01_KF_1 also software). Software
runs for the other five levels were reused from `native-144hz-final/runs.tsv` (software code unchanged); the merge is
`final-runs-combined.tsv`, the per-workload table is **`build/gl-perf-002/summary.tsv`** (`summarize.py`: GL mean of
means, worst p95/max/GPU p95 over the 3 runs, mean swap, mean first present).

| limit | result over 108 workloads |
|---|---|
| GL p95 <= 1.5 ms | 104 pass; 4 fail: E19_KF_2 rotate 1x pointer 1.94, MM_ALL_8_001 rotate 2x none 1.52 and 2x pointer 1.56, E19_KF_2 rotate 3x none 1.62 |
| GL max <= 6.9 ms | all pass (largest 2.96 ms) |
| GL mean <= half software mean | all pass (GL 0.27 to 1.21 ms vs software 2.3 to 6.9 ms) |
| GPU p95 <= 0.5 ms | all pass (0.09 to 0.19 ms) |
| mean swap <= 0.3 ms | all pass (0.018 to 0.048 ms) |
| GL first present <= software | **fails in all 108**: GL about 340 to 395 ms, software about 250 to 300 ms |

The 4 p95 failures are all rotate cases where CPU `preparation_ms` (about 0.8 ms mean, tube geometry rebuilt per
frame) dominates; the same workload passes in other repeats, so it is marginal, not a stall. Not fixed.

First present (`profile:` lines in `a4-gl.log`, `a4-software.log`): the GL timeline is about 46 ms to "before GL
window", then about 160 ms in `SDL_CreateWindow` with an OpenGL flag (driver load), about 8 ms context, about 60 ms
before "GL window ready", 26 ms linking the mesh, sprite, sky and visibility programs, then the first frame.
Software reaches its first present at about 280 ms. The window/driver share is not removable without changing the
window path, and I did not find a cheap cut in the remaining budget. About 50 ms between "compositor ready" and
"GL window ready" is unattributed. Matrix rows were recorded with the `TMP` probe still compiled in (stderr only);
it was removed afterwards and the final binary was not re-measured.

## Image comparison (criterion 3)
`build/gl-perf-002/final-framediff.tsv` (`framediff.py`; software vs GL, 640x480 window shots from
`frames-final/`): pixels within two bytes per channel: climb-rest 99.994%, climb-rotate 99.993%, drowning 99.991%,
dig first-edit and rotated-edit 99.994%, MM_BOMB frames 0, 6 and 13 99.993%, menu and map 100.000%. The 18 to 29
differing pixels per frame are isolated (all have at most 4 differing neighbours), max difference 177 on one byte.
No heatmaps were produced; hovered-actor and hatch frames are in `frames-final/input-mark-gl/`
(`actor.png`, `hatch.png`) and were not diffed pixel by pixel. Pick targets for those were checked by the retained
`input-mark` and `input-control` runs, which exit 0.

## Replays and other checks
- `build/gl-perf-002/replays.tsv`: all 32 recordings under `docs/playtest/replays/` PASS. These runs are headless
  simulation, so they do not exercise GL drawing. No recording was touched.
- Emscripten software/web build: links (see above).
- Native Release build after the final edit: `final-build-attempt4d.log`, rc 0.
- Probe executables and objects under `build/gl-perf-002/` deleted. `smoke_tests` not built by me; the supervisor's
  smoke gate is pending.

## Limitations and unknowns
- First present parity and 4 rotate p95 values are open. Swap interval left at 0.
- Software baselines for five levels come from the earlier `native-144hz-final` run, not rerun with this binary.
- The cause of the old frame 47 and 49 hitches is inferred from the effect of the warm-up, not from a driver trace.

## Handoff
Fixed a non-compiling tree and the E19_KF_2 hitch (max now below 3 ms everywhere); matrix passes every limit except
first present (all 108) and p95 in 4 rotate workloads.
Next: attribute the 160 ms window/driver creation and the 50 ms before "GL window ready", then cut rotate-frame
`preparation_ms`.

What to check: E19_KF_2, rotate with right mouse + NUMPAD4/6 through a Kriss Kross drowning, `--renderer gl`.
Expect no stall when the first lemming drowns, and the same picture as `--renderer software`.
