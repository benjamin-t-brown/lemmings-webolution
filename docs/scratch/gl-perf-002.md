# gl-perf-002: ordinary GL play on normal GPU drawing (attempt 4, Claude)

Status: every matrix limit passes on the final binary (attempt 5 re-run, below; GL first present is within the lead's
+150 ms allowance). Heatmaps and the hovered-actor/hatch diffs were added. Smoke gate: pending (the supervisor runs it).
The attempt-4 matrix and image sections were superseded by the attempt-5 sections.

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

## Attempt 5: re-run on the final binary (criteria 2 and 3)
Source tree = HEAD (78d19ca); no production source was changed this attempt (a rotate-prep experiment that cached the
per-stage node-owner maps in `BackdropScene::prepareStage` gave no gain and was reverted; `git status` shows only
agent/ files). Binary `build/cmake/gcc-release/webolution.exe`, sha1 in `build/gl-perf-002/exe-sha.txt`. The
`TMP` probe of attempt 4 is not in this source, so this is the final binary.

Matrix: `matrix_final.py rematrix <levels>` (two chunks, `rematrix-a.log`, `rematrix-b.log`), 108 workloads, 3 GL and
3 software runs each, **all on this one binary** (no reused software baselines). Raw: `build/gl-perf-002/rematrix/runs.tsv`
plus per-run CSV/log; per-workload table **`build/gl-perf-002/resummary.tsv`** (`summarize.py`: worst run p95/max/GPU p95,
mean of means); limit check `rematrix-limits.txt`. 144 Hz display, swap interval 0.

| limit | result over 108 workloads |
|---|---|
| GL p95 <= 1.5 ms | **all pass**, worst run p95 1.452 ms (the four attempt-4 failures were run-to-run noise: 1.28 to 1.36 here) |
| GL max <= 6.9 ms | all pass, largest 3.18 ms |
| GL mean <= half software mean | all pass, worst ratio 0.18 (GL 0.26 to 1.16 ms, software 2.2 to 6.8 ms) |
| GPU p95 <= 0.5 ms | all pass, largest 0.231 ms |
| mean swap <= 0.3 ms | all pass, largest 0.058 ms |
| GL first present <= software + 150 ms (lead decision 2026-11-28) | all pass: GL 336 to 396 ms, software 255 to 340 ms, difference 30 to 112 ms (mean 66) |

`resummary.tsv` still prints `fails=first` because `summarize.py` applies the older strict "<= software" rule; against the
current 150 ms rule none fail. First present stays above software (driver load and context creation in `SDL_CreateWindow`,
about 160 ms; about 50 ms between "compositor ready" and "GL window ready" is unattributed; not cut).
Ordinary play GPU work: hardware rasterization + depth test + fixed blend; the only GPU-side copy is the whole-buffer
depth `glBlitFramebuffer` for the fluid pass (`HardwareLevelScene.cpp` `snapshotDepth`), allowed by the task. No
readback (`gl_readback_ms` = 0), no texture barrier, no destination region copy.

## Image comparison (criterion 3)
`build/gl-perf-002/heatmaps-summary.tsv` and heatmap PNGs in `build/gl-perf-002/heatmaps/` (`heatmap.py`; grey = identical,
yellow = 1..2 bytes, red = more than 2 bytes) for the software/GL pairs in `frames-final/`, 640x480:

| scene | within 2 bytes | pixels over 2 | all isolated | max |
|---|---|---|---|---|
| menu, map | 100.000% | 0 | - | 0 |
| climb rest / rotate | 99.994 / 99.993% | 18 / 21 | yes | 144 / 121 |
| dig first edit / rotated edit | 99.994% | 18 / 18 | yes | 177 |
| drowning | 99.991% | 29 | yes | 77 |
| hovered actor (input-mark, input-control) | 99.997% | 10 | yes | 44 |
| hatch with rate buttons (input-mark, input-control) | 99.997% | 10 | yes | 44 |
| MM_BOMB frames 0, 6, 13 | 99.993% | see `final-framediff.tsv` | yes | - |

"Isolated" = every bad pixel has at most 4 bad neighbours in its 3x3 block (edge pixels, no regions). MM_BOMB heatmaps
were not regenerated (its folder layout differs); its counts are in `final-framediff.tsv`.
Pick/hover: `frames-final/input-mark-{software,gl}/run.log` and `input-control-*/run.log` give identical
`hatch=`, `actor=... hovered= marked= box=` and `result` lines for software and GL (diff of the filtered logs is empty),
and the actor/hatch frames differ by 10 pixels only. Picking uses the displayed frame's prepared CPU data, not GPU pixels.

## Replays and other checks
- `build/gl-perf-002/replays.tsv`: all 32 recordings under `docs/playtest/replays/` PASS. These runs are headless
  simulation, so they do not exercise GL drawing. No recording was touched.
- Emscripten software/web build: links (see above).
- Native Release build after the final edit: `final-build-attempt4d.log`, rc 0.
- Probe executables and objects under `build/gl-perf-002/` deleted. `smoke_tests` not built by me; the supervisor's
  smoke gate is pending.

## Limitations and unknowns
- First present is 30 to 112 ms slower than software (allowed up to 150 ms); the 50 ms before "GL window ready" is unattributed.
- Rotate p95 is 1.1 to 1.45 ms (preparation of the primary backdrop stage and hatch queries rebuild on every camera
  change); the margin to 1.5 ms is small, so a slower machine could cross it.
- `summarize.py` still labels first present with the old strict rule.
- Smoke profile and `smoke_tests` build not run by me (supervisor gate pending). No source changed this attempt, so the
  attempt-4 supervisor result (95/95 smoke, 84/84 recovery) describes the same tree.
- The cause of the old frame 47 and 49 hitches is inferred from the effect of the warm-up, not from a driver trace.

## Handoff
Final binary re-measured with software on the same build: 108/108 workloads meet every limit (p95 max 1.45 ms, max 3.18 ms,
GPU p95 0.23 ms, swap 0.06 ms, first present +30..112 ms); heatmaps and hovered-actor/hatch diffs show 99.99%+ within 2 bytes.
Next: review; optionally attribute the 50 ms before "GL window ready" and widen the rotate p95 margin.

What to check: E19_KF_2, rotate with right mouse + NUMPAD4/6 through a Kriss Kross drowning, `--renderer gl`.
Expect no stall when the first lemming drowns, and the same picture as `--renderer software`.
Also hover a lemming and a hatch on MM_CLIMB_002: the same highlight and +/- buttons appear as with `--renderer software`.
