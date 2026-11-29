# Portrait level-select map and results screen (`portrait-map-results-001`)

User request (2026-11-28, following [2026-11-23-mobile-request.md](../playtest/2026-11-23-mobile-request.md)): support portrait orientation on `Screen::Map` (with enlarged `>= 48` CSS px square touch targets per unlocked node) and `Screen::Results` (victory and defeat stacked vertically to fit portrait width) while keeping landscape, desktop, mouse, and GL-fallback behavior unchanged.

## Call Path and Implementation

- Portrait viewport enablement & CSS width tracking:
  - `supportsPortrait` in [FrontendWindow.cpp](../../src/app/FrontendWindow.cpp#L37-L48) now enables `Screen::Map` and `Screen::Results` (portrait remains off when `presentation.usesGl()` is true).
  - `applyPortraitCanvasLayout` / `layoutPortraitCanvas` ([Browser.cpp](../../src/web/Browser.cpp#L105-L125)) and `webCanvasLayout` ([SdlWindow.hpp](../../src/app/SdlWindow.hpp#L42-L46)) record `portraitCssWidth` alongside `portraitHeight`.
  - `LevelLayout::minTouchTarget(48)` ([LevelLayout.h](../../src/app/LevelLayout.h#L19-L23)) converts 48 CSS pixels to render pixels (scaling up when `portraitCssWidth < 390`).
- Portrait Map (`Screen::Map`):
  - `portraitMapLayout` and `portraitScaledMap` in [FrontendSession.cpp](../../src/app/FrontendSession.cpp#L74-L127) scale the 640x480 map bilinearly to full portrait width (`390x293`), placing the `"Level Select"` heading and hover readout above and the `"Back to Main Menu"` button (`portraitTextButton`, height `minTouchTarget(48)`) below.
  - `MapScene::build` ([MapScene.cpp](../../src/app/MapScene.cpp#L318-L333)) computes each node's centroid `nodeCenters_` from `LEVEL MASK.BMP`; `MapScene::pickPortraitNode` ([MapScene.cpp](../../src/app/MapScene.cpp#L397-L418)) maps centroids into the scaled portrait map rectangle, checks a `minTouchTarget(48)` CSS px square box (`half = targetSize * 0.5 + 0.5`), ignores locked/blank nodes (`states_[i]` not 2/3 or `!levelForNode(i)`), and resolves overlaps by minimum squared distance to the touch point.
  - `MapScene::drawPortraitHover` ([MapScene.cpp](../../src/app/MapScene.cpp#L462-L484)) draws centered readable white/gold hover counts, title, and clock above the map (falling back to `baseY = 4` on very short viewports so text never draws black-on-black).
  - `FrontendSession::composePortraitMenu`, `pickMapNode`, `composeFrame`, and `click` ([FrontendSession.cpp](../../src/app/FrontendSession.cpp#L330-L412), [L647-L654](../../src/app/FrontendSession.cpp#L647-L654)) route portrait Map composition, hover, node selection, and footer click.
- Portrait Results (`Screen::Results`):
  - `ResultsScene::build` retains unannotated `rawBackdrop_` alongside `titleText_`, `neededText_`, and `savedText_` ([ResultsScene.h](../../src/app/ResultsScene.h#L17-L34)).
  - `buildPortraitLayout` and `ResultsScene::portraitImage` ([ResultsScene.cpp](../../src/app/ResultsScene.cpp#L59-L102), [L173-L198](../../src/app/ResultsScene.cpp#L173-L198)) scale the splash logo, word-wrap the outcome message (`wrapMessage`) and counts at 1:1 `^FONT.BMP` scale (`kLineHeight = 29`, larger in CSS px than landscape's scaled 640-wide canvas), and stack `Continue` (win) or `Try Again`, `Continue`, `Quit` (defeat) vertically at `minTouchTarget(48)` height.
  - `ResultsScene::rowAt` / `actionAt` ([ResultsScene.cpp](../../src/app/ResultsScene.cpp#L200-L213)) hit-test portrait stacked buttons without altering landscape `boxes_` or `image()`.
- Legacy unit test: [test_portrait_map_results.cpp](../../src/__test__/test_portrait_map_results.cpp) registered as legacy in [webolution_tests.cmake](../../cmake/webolution_tests.cmake#L1555-L1560).
- Provisional choices: portrait map header/footer spacing, bilinear map scaling, `minTouchTarget(48)` rounding, and portrait results splash/text/button stacking layout.

## Evidence and Checks

- Headless Chrome (`--headless --mute-audio`, SwiftShader, `390x844`, `mobile: true`, `pointer: coarse`, software renderer) via [portrait-check.mjs](../../build/portrait-map-results-001/portrait-check.mjs):
  - Map renders in portrait (`390x844`): [portrait-map.png](../../build/portrait-map-results-001/portrait-390/portrait-map.png), [portrait-map-hover.png](../../build/portrait-map-results-001/portrait-390/portrait-map-hover.png).
  - Locked node tap `(280, 455)` ignored; 48 px edge taps start `MM_CLIMB_002` (node 0 left & top edges), `MM_FLOAT` (node 1 left edge), and `MM_BOMB` (node 2 left edge); overlap nearest-wins picked node 0 at `y=444` and node 1 at `y=447`.
  - Defeat results (`390x844`): [portrait-results-loss.png](../../build/portrait-map-results-001/portrait-390/portrait-results-loss.png); tapping `Try Again` re-entered `MM_CLIMB_002`, tapping `Continue` and `Quit` returned to portrait Map.
  - Victory results (`390x844`): [portrait-results-win.png](../../build/portrait-map-results-001/portrait-390/portrait-results-win.png), [portrait-map-after-win.png](../../build/portrait-map-results-001/portrait-390/portrait-map-after-win.png); tapping `Continue` returned to updated Map and edge-tapping newly unlocked node 3 started `MM_BLOCK_001_A`.
  - Portrait GL (`390x844`, `renderer=gl`): stayed landscape (`640x480`, `data-portrait-level` absent).
  - Landscape (`1440x1040`, `software`): [landscape-map.png](../../build/portrait-map-results-001/landscape-1440/landscape-map.png) is byte-identical to `build/gl-presenter-web-001/software/map.rgba`; [landscape-results-loss.png](../../build/portrait-map-results-001/landscape-1440/landscape-results-loss.png) and [landscape-map-after.png](../../build/portrait-map-results-001/landscape-1440/landscape-map-after.png) verified unchanged.
  - Browser check log: [test.log](../../build/portrait-map-results-001/portrait-390/test.log) (`ALL BROWSER CHECKS PASSED`).
- Native desktop frames (`FrontendRenderDump.exe`): [map.png](../../build/portrait-map-results-001/native/map.png), [win.png](../../build/portrait-map-results-001/native/win.png), [loss.png](../../build/portrait-map-results-001/native/loss.png), [completed-map.png](../../build/portrait-map-results-001/native/completed-map.png).
- Builds: `cmake --build --preset emscripten-release -j 8` and `cmake --build --preset gcc-release --target smoke_tests test_portrait_map_results FrontendRenderDump -j 8` succeeded with zero warnings in changed files.
- Tests after final edits: `test_portrait_map_results.exe` (`0 failures`), `ctest --test-dir build/cmake/gcc-release -L "^smoke$" --output-on-failure -j 4` (`95/95` passed), and `git diff --check` passed.
- Promoted replays (`docs/playtest/replays/`): all `.replay` files are headless in-level recordings and do not open `Screen::Map` or `Screen::Results` (not affected).
- Supervisor `verify.py --profile smoke` gate: pending after worker exit.

**Handoff** — `needs_review`. Emscripten/native builds, browser portrait/landscape checks, `test_portrait_map_results`, and 95/95 smoke tests pass; supervisor `verify.py --profile smoke` is pending.
**Next action** — Review the diff and smoke gate, then playtest portrait Map and victory/defeat Results on a portrait phone viewport.

**What to check** — Open the web build in a portrait phone viewport (`pointer: coarse`, software renderer), go to Level Select, tap near the edge of an unlocked node and tap a locked node (expect the unlocked level to start and the locked node to do nothing), then lose and win a level to verify the stacked **Try Again** / **Continue** / **Quit** buttons and counts are readable and functional.
