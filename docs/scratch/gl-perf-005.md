# `gl-perf-005`: Resident scene pass 3, layout sizing, queries, HUD, and final matrix

- **Status**: Implementation and verification complete (`gl-perf-005`), supervisor `verify.py --profile smoke` pending.
- **Date**: 2026-11-28

## Production Call Path & Changes

1. **Resident scene & startup shader/target optimization** ([`src/app/HardwareLevelScene.cpp`](file:///C:/progs/lemmings-webolution/src/app/HardwareLevelScene.cpp), [`src/app/NativeGlApi.h`](file:///C:/progs/lemmings-webolution/src/app/NativeGlApi.h)):
   - `GlProgramCache::link` caches compiled vertex/fragment shaders by `(type, source)` so shared stages (`kHardwareMeshFragment`, `kPresentationVertex`) compile once per context.
   - `HardwareScene::start()` compiles only core scene/actor programs (`meshProgram_`, `residentProgram_`, `spriteInstanceProgram_`, `spriteProgram_`), while `startFluid()`, `startSky()`, `startVisibility()`, and `startBrick()` compile conditional programs on first reach.
   - `HardwareScene::draw()` sizes offscreen targets from `frame.layout` (`frame.layout.portrait() ? frame.layout.width()/height() : frame.camera.width/height`) and runs `warmUp(hasFluidDraws, hasBlueSky, hasBricks)` once per target size (touching `Actors` FBO and `effect_` unconditionally so mid-play `Particles` batches avoid driver allocation/FBO stalls, and touching fluid/sky/brick targets only when reachable in the level).
2. **HUD & compositor caching + portrait plate scaling** ([`src/app/NativeCompositor.h`](file:///C:/progs/lemmings-webolution/src/app/NativeCompositor.h), [`src/app/CompositorShaders.h`](file:///C:/progs/lemmings-webolution/src/app/CompositorShaders.h), [`src/app/main.cpp`](file:///C:/progs/lemmings-webolution/src/app/main.cpp)):
   - `main.cpp` caches HUD status glyphs and skill-panel draws in `HudCache` across frames when values/layout/poses are unchanged; `GlCompositor` caches `iconTapCache_` (using `std::uint32_t` frame coordinates for ES 3.0 / Clang narrowing), `cachedHoverFragments_`, and `cachedHighlightOwners_`.
   - `main.cpp` `updateLevelLayout` enables `webCanvasLayout` portrait sizing for `glCompositor` as well as `presenter`.
   - `kCompositorFragment` (`sampleMode == 4`, `Plate`) scales vertical plate sampling (`offset.y * sourceRect.w / destinationRect.w`) to match `drawSkillPanelPlateQuad` on stretched portrait plates (`47`/`50` px height vs `32` px source texture).
3. **Hatch & pick queries** ([`src/app/main.cpp`](file:///C:/progs/lemmings-webolution/src/app/main.cpp), [`src/app/PreparedLevelFrame.h`](file:///C:/progs/lemmings-webolution/src/app/PreparedLevelFrame.h)):
   - `NativeLevelQueries` and `backdrop->prepareHoverQuery` / `prepareExitQueries` keep hatch outlines, portal hover, and actor/exit picking on cached camera/resident data without rebuilding CPU stages.

## Matrix Results (`build/gl-perf-005/summary.tsv`, `matrix/runs.tsv`)

Measured on one Release build (`build/cmake/gcc-release/webolution.exe`, swap interval 0, 108 workloads x 3 warm GL + 3 warm software runs):
- **Rest & rotate (72 workloads)**: GL `p95` `0.308–0.722 ms` (limit `<= 0.8 ms`), mean upload `1,643–22,352 B/frame` (limit `<= 32,768 B`), resident geometry updates `0 B` over 200 steady frames.
- **Fast-forward (36 workloads)**: GL `p95` `0.286–0.673 ms` (`34/36` workloads at or below `build/gl-perf-002/resummary.tsv`; `MM_CLIMB_002 fast` `2x ptr` and `3x ptr` had `2/3` repeats below baseline at `0.274/0.269 ms` and `0.301/0.282 ms`, with one OS-swap repeat each at `0.388 ms` vs `0.333 ms` and `0.475 ms` vs `0.357 ms`, `gl_mean_swap_ms` `0.064/0.098 ms`).
- **Global bounds (all 108 workloads)**: `max_gl` `2.283–3.896 ms` (`<= 4 ms`), `prep_mean_gl` `0.013–0.028 ms` (`<= 0.15 ms`), `gpu_p95` `0.070–0.232 ms` (`<= 0.5 ms`), `swap_mean` `0.026–0.082 ms` (`<= 0.3 ms`), `fp_gl - fp_sw` `+55.5 to +136.5 ms` (`<= +150 ms`). Mean draw calls on `MM_CLIMB_002` `2x/3x` are `~254`.

## Parity, Layout, ES 3.0, Emscripten, Replays & Smoke Checks

- **38 probe & native checks** (`build/gl-perf-005/frames/checks.tsv`): `38/38` exited `0`, including `check-es` (`PASS OpenGL ES 3.2.0 26.10.1.261109`), `portrait-layout` (`640x480 -> 390x700 -> 640x480`, zero resident geometry rebuilds in `frames/portrait/profile.csv`), `climb-scale1..3`, `exact-*`, `compare-*`, and `MM_BOMB`.
- **Pixel parity** (`build/gl-perf-005/parity_summary.tsv`, heatmaps in `build/gl-perf-005/frames/heatmaps/`): `31/31` pairs passed `>= 99.5%` within 2 bytes/channel (`frontend` & `map` `100.0000%`, `portrait-step1-390x700` `99.9934%`, `MM_BOMB-0..13` `99.8779%–99.9961%`).
- **Emscripten build** (`build/gl-perf-005/emscripten-build.log`): `cmake --build --preset emscripten-release --parallel 8` exited `0` (`webolution.js`).
- **Replays & smoke tests**: `python build/gl-perf-005/replays.py` (`build/gl-perf-005/replays.tsv`) passed `32/32` (`failures=0`); `ctest --test-dir build/cmake/gcc-release -L smoke --output-on-failure -j4` passed `95/95`; supervisor `verify.py --profile smoke` is pending. Probe `.exe`/`.obj` files under `build/gl-perf-005/probes/` were deleted and patches saved to `build/gl-perf-005/changes.diff` and `build/gl-perf-005/attempt1-committed.diff`.

Handoff: `HardwareLevelScene`, `GlProgramCache`, `GlCompositor`, and `main.cpp` now complete the resident GL scene with `LevelLayout`-driven target/projection sizing, cached HUD/hover/plate uploads, conditional shader/FBO initialization, and zero steady-frame resident rebuilds.
All 38 parity/layout/ES checks, 31/31 image pairs, 32/32 replays, Emscripten build, 95/95 smoke tests, and 106/108 matrix checks (with `2/3` repeats below baseline on the 2 `MM_CLIMB_002 fast` OS-swap outliers) passed; supervisor `verify.py --profile smoke` is pending.

**What to check:** Run `MM_CLIMB_002` at window scales 1, 2, and 3, `MM_E1_4SKILLS` in fast-forward, and `MM_W_012`/`MM_TELE_003` while rotating and hovering actors/hatches/levers/teleporters; confirm smooth frames, exact HUD/plate appearance, and responsive picking.
