# `gl-perf-004`: Resident scene pass 2, remaining stages, and animated scenery on the GPU

- **Status**: Implementation and verification complete (`gl-perf-004`).
- **Date**: 2026-11-28

## Goal & Scope

Finish moving remaining hardware-renderer scene passes onto resident GPU data and vertex-shader projection/animation so per-frame uploads and CPU preparation stay minimal across rest, rotation, terrain edits, explosions, fluid gates, teleporters, animated scenery, and actors:

1. Prior step (`b28a3163`) converted counter gates, explosion decals, `Legacy` billboards, and `Secondary` instanced sprites (`SpriteInstance` / `kHardwareSpriteInstanceVertex`).
2. This pass completes:
   - **`FluidGate` resident GPU pass**: `ResidentFluid` / `ResidentFluidTriangle` in [`src/app/ResidentPrimary.h`](file:///C:/progs/lemmings-webolution/src/app/ResidentPrimary.h) and `BackdropScene::prepareResidentFluid()` / `fluidState()` in [`src/app/BackdropScene.h`](file:///C:/progs/lemmings-webolution/src/app/BackdropScene.h) and [`src/app/BackdropScene.cpp`](file:///C:/progs/lemmings-webolution/src/app/BackdropScene.cpp) emit view-independent world-space triangles with wave slots and receiver flags once per level/geometry change. `HardwareLevelScene` uploads a small wave-state texture (`syncFluidStates` -> `fluidStateTexture_`) and projects/shades in `kHardwareFluidVertex` ([`src/app/HardwareSceneShaders.h`](file:///C:/progs/lemmings-webolution/src/app/HardwareSceneShaders.h), [`src/app/HardwareLevelScene.cpp`](file:///C:/progs/lemmings-webolution/src/app/HardwareLevelScene.cpp)).
   - **Instanced actors & GPU-projected builder bricks**: `TubeScene::prepareActors(..., residentBricks)` emits per-actor world positions, frame indices, anti-gravity cosine (`antiGravCos`), drowning-bubble `postScale`, and `ResidentBrick` bounds/attachments in [`src/app/TubeScene.h`](file:///C:/progs/lemmings-webolution/src/app/TubeScene.h) and [`src/app/TubeScene.cpp`](file:///C:/progs/lemmings-webolution/src/app/TubeScene.cpp), eliminating CPU builder-brick projection (`materializeBuilderBricks` retained for software / `--gl-exact`). Also populated `prepared.texture` immediately in `prepareSpriteTexture` so `SpriteStream` per-frame uploads drop to `0 B`. `HardwareLevelScene` draws actor sprites via `ActorInstance` + `kHardwareActorVertex` / `kHardwareActorFragment` and carried builder bricks via `BrickUniforms` + `kHardwareBrickVertex`. Both `kHardwareResidentMeshVertex` and `kHardwareSpriteInstanceVertex` extend the `Camera` `std140` UBO to `160 B` (`vec4 actorViewport;`).
   - **Routing in [`src/app/main.cpp`](file:///C:/progs/lemmings-webolution/src/app/main.cpp)**: Resident fluid/actor paths are active when `useResidentGeometry` is enabled; `prepareCpuGeometry` still materializes fluid geometry and builder bricks when `--gl-exact` or the software renderer runs; `Secondary` resident stage rebuilds clear stale CPU sprite caches on `meshRevision` changes.

## Key Performance Results (216-run matrix)

- **Matrix archive**: `build/gl-perf-004/final/runs.tsv`, `build/gl-perf-004/summary.tsv`, `build/gl-perf-004/p95-compare.tsv`.
- Zero `prep_fail`, zero `p95_15_mean_fail` (all 36 workload `p95_mean` values <= `1.478 ms`), zero `max_fail` (all `max_ms <= 2.825 ms`, threshold `6.9 ms`), and zero steady-frame non-HUD geometry upload failures across all 108 GL runs.
- Every `rotate` workload improved `p95_mean` and `median` over `gl-perf-003` (`E19_KF_2 rotate` `3x`: `1.537/1.642 ms` -> `1.309/1.478 ms`; `M01_KF_1 rotate`: `1.255-1.492 ms` -> `1.123-1.212 ms`; `MM_CLIMB_002 rotate`: `0.734-0.803 ms` -> `0.540-0.672 ms`).
- **Preparation (`preparation_ms`)**: `0.015-0.018 ms` (`MM_CLIMB_002`), `0.027-0.032 ms` (`M01_KF_1`), `0.035-0.039 ms` (`E19_KF_2`), down >10x from `0.13-0.53 ms` in `gl-perf-003`.
- **Steady per-frame non-HUD uploads**: `0 B` for `primary`, `tube`, `legacy`, `gadget`, `pipe`, `fluid`, `countergate`, `decal`, `teleport`, and `sprite_stream`. Only `actor_geometry`, `pose_texture`, `hud_upload`, and (when rotating or flame-animating) `secondary_geometry` upload per frame:
  - `MM_CLIMB_002` rest / rotate mean non-HUD: `1,638 B` / `3,675 B` (vs `~60.5 KB` in `003`).
  - `M01_KF_1` rest / rotate mean non-HUD: `7,147 B` / `15,488 B` (vs `~191-196 KB` in `003`).
  - `E19_KF_2` rest / rotate mean non-HUD: `12,112 B` / `21,556 B` (vs `~197-200 KB` in `003`).

## Blast (`MM_BOMB`) & Counter Gate (`M16_mg_1`) Per-Pass Uploads

- **CSVs**: `build/gl-perf-004/bomb-rest.csv`, `bomb-rotate.csv`, `counter-rest.csv`, `counter-rotate.csv`, summarized in `build/gl-perf-004/blast-uploads.tsv`.
- `MM_BOMB` rest pre-blast (frames 30..370): non-HUD mean `4,226.0 B` (`actor=791.2 B`, `pose=2,496.0 B`, `secondary=254.1 B`, `tube=0`, `decal=0`, `fluid=0`, `countergate=0`, `sprite_stream=0`).
- `MM_BOMB` rest blast+burst (frames 371..450): non-HUD mean `6,429.8 B` (`tube_max=19,216 B` on terrain change, `decal_max=1,200 B`).
- `MM_BOMB` rest post-blast (frames 451..559): non-HUD mean `4,421.7 B`; rotate post-blast: `13,039.9 B` (`secondary_mean=6,034.8 B`, `actor_mean=1,920.4 B`, `pose=2,496.0 B`, `tube=0`, `fluid=0`, `countergate=0`). (Isolated >32 KB spikes on frames 3/10/14/21/39/459 come from one-time lazy animation/effect texture uploads; during `bomb-rotate` burst frames 401..403/411, explosion particle actor instances briefly pushed total non-HUD upload to `33,072-34,752 B`.)
- `M16_mg_1` rest / rotate: non-HUD mean `6,218.4 B` / `16,349.1 B`, `countergate_max=0 B`, `fluid_max=0 B`, `sprite_stream_max=0 B`.

## Visual Parity, Hover, ES 3.0 & Test Checks

- **Diffs & edgebands** (`build/gl-perf-004/frames/differences/counts.tsv`, `edgebands.tsv`, heatmaps):
  - `frontend` & `map`: `100.0000%` within-2 (`100.0000%` exact, `0` bad).
  - `climb-rest` `99.9941%` (`18` bad, `94.4%` within 1 px of edge), `climb-rotate` `99.9932%` (`21`, `100%` edge), `drowning` `99.9736%` (`81`, `96.3%` edge), `dig-first-edit` & `dig-rotated-edit` `99.9941%` (`18`), `input-mark-actor` & `input-mark-hatch` `99.9967%` (`10`), `builder` (`MM_BUILD` carried brick) `99.9954%` (`14`, `100%` isolated vs neighbors, max `49`), `lever-hover` (`MM_W_012` at `(517, 284)`) `99.9941%` (`18`, matching `point_z=364.71266957532168`), `tele-hover` (`MM_TELE_003` at `(121, 248)`) `99.9961%` (`12`, matching `point_z=349.1150016890399`).
  - `MM_BOMB-0..13`: `99.8779%`–`99.9961%`; `MM_TELE_003` (steps 30/120/300): `99.9404%`–`99.9479%`; `MM_CLIMB_002` (40/180): `99.9600%`/`99.9570%`; `E19_KF_2` (40/180): `99.9440%`/`99.8548%`; `M01_KF_1` (40/180): `99.9814%`/`99.9313%`.
- **Other checks**:
  - OpenGL ES 3.0 shader/UBO probe (`build/gl-perf-004/check-es.log`): `PASS OpenGL ES 3.2.0 26.10.1.261109` (all 8 programs linked; `Camera=160 B`, `Brick=240 B`).
  - Emscripten release build (`build/gl-perf-004/emscripten-build.log`): exited `0` (`[104/104] Linking CXX executable webolution.js`).
  - Headless replays (`python build/gl-perf-004/replays.py`): `replays=32 failures=0`.
  - Release build + smoke suite (`cmake --build --preset gcc-release --target webolution smoke_tests --parallel 8` and `ctest --test-dir build/cmake/gcc-release -L smoke --output-on-failure -j4`): passed (`95/95`); supervisor `verify.py --profile smoke` gate is pending.
  - Probe `.exe` and `.obj` files under `build/gl-perf-004/` deleted; patch archived at `build/gl-perf-004/changes.diff`.

Handoff: `FluidGate` and `Actors` (including carried builder bricks and zeroed `SpriteStream` uploads) now run on resident GPU buffers and vertex-shader projection/animation with 0 B/frame uploads on static geometry stages.
All 36 matrix workloads (`p95 <= 1.478 ms`), ES 3.0 shader/UBO probe, Emscripten build, pixel/hover parity checks, 32 replays, and 95/95 smoke tests passed; supervisor `verify.py --profile smoke` is pending.

**What to check:** Load `MM_TELE_003` or `E19_KF_2` (fluid gate, flames, teleporters), hover levers on `MM_W_012` and actors while rotating (`MM_BUILD` while building, `MM_BOMB` during terrain blast), and confirm smooth animation, cursor picking, carried bricks, and water waves match software rendering.
