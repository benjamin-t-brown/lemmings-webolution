# readme-shots-001

Refreshed the three README screenshots under [release/main/docs/screenshots/](../../release/main/docs/screenshots/) from the current source-built tree on the default WebGL2 (`HardwareLevelScene` + `GlCompositor`) renderer, updated `SCREENSHOT_HASHES` in [scripts/export_main.py](../../scripts/export_main.py), and updated the main menu alt text in [release/main/README.md](../../release/main/README.md).

## Changed files and framing

- [release/main/docs/screenshots/main-menu.png](../../release/main/docs/screenshots/main-menu.png) (`640x480`, SHA-256 `01004f9dbd85a1ad657fdf889573d97455548c1025439ee9131c420c9ec6cb96`): main menu showing the `Lemmings WEBOLUTION` logo and menu options with the canvas unfocused so no crosshair covers the logo artwork.
- [release/main/docs/screenshots/gameplay-landscape.png](../../release/main/docs/screenshots/gameplay-landscape.png) (`640x480`, SHA-256 `aedc59682e87f22a9475852ecf2b44fd3b5a3c8d1ca098a350686c89bbfae296`): `MM_BOMB` entered from the map (`yaw=162`, `04:44`, 5 lemmings walking on the upper ledge, left-side skill panel with `20` Bombers, green crosshair at `(433, 288)`).
- [release/main/docs/screenshots/gameplay-portrait.png](../../release/main/docs/screenshots/gameplay-portrait.png) (`390x780`, SHA-256 `8acea93f243e55253f3f201f0beeda2c9cea55faccca8bb0f0496b72d8be0a9b`): `MM_BOMB` in portrait mobile WebGL2 (`390x780`, coarse pointer + touch emulation) at `04:43` with 5 lemmings walking on the upper ledge, top touch controls, `+` zoom button, and bottom 2x4 touch skill panel.
- [scripts/export_main.py](../../scripts/export_main.py): updated `SCREENSHOT_HASHES` to the three new SHA-256 digests.
- [release/main/README.md](../../release/main/README.md): changed main menu image alt text from `Lemmings Revolution logo` to `Lemmings Webolution logo`.
- No C++ production or simulation source files were modified, so no gameplay call path or level behavior changed and no promoted playtest replay levels are affected.

## Verification

- **Builds**: `cmake --build --preset gcc-release --target webolution smoke_tests -j 8` and `cmake --build --preset emscripten-release -j 8` both exited `0` (already up to date with the workspace).
- **Screenshot capture ([capture-browser.mjs](../../build/readme-shots-001/capture-browser.mjs))**: headless Chrome (`--headless --mute-audio --in-process-gpu --use-angle=swiftshader`, fresh profile per run, `SDL_AUDIODRIVER=dummy`) against `scripts/serve-web.py` confirmed `requested=gl actual=gl` (`OpenGL ES 3.0` / `WebGL 2.0`), `softwareFrames=0` in both [portrait-390x780/run.log](../../build/readme-shots-001/portrait-390x780/run.log) and [desktop-640x480/run.log](../../build/readme-shots-001/desktop-640x480/run.log).
- **Export check ([export_main.log](../../build/readme-shots-001/export_main.log))**: `python scripts/export_main.py` exited `0` and reported `Export scan passed (243 files).`.
- **Smoke tests ([smoke-ctest.log](../../build/readme-shots-001/smoke-ctest.log))**: `ctest --test-dir build/cmake/gcc-release -L "^smoke$" --output-on-failure -j 4` (with private `LOCALAPPDATA` under `build/readme-shots-001/localappdata`) passed `95/95`. Supervisor `verify.py --profile smoke` is pending.
- **Line endings**: `git diff --check` exited `0`; `git ls-files --eol` confirmed `w/lf` on `release/main/README.md` and `scripts/export_main.py`.

## Limitations

- Browser screenshots were captured under headless Chrome SwiftShader rather than a physical phone display; `gameplay-landscape.png` and `main-menu.png` were captured from the Emscripten WebGL2 default renderer (same `HardwareLevelScene` / `GlCompositor` pipeline) so connected map entry (`LevelStartSequence`) and menu unfocus worked deterministically on the hidden desktop.

**Handoff** — `readme-shots-001` is ready for review (`needs_review`). Supervisor `verify.py --profile smoke` is pending.
**Next action** — Review the three PNGs, `SCREENSHOT_HASHES` in `scripts/export_main.py`, the README alt text diff, and the export/smoke logs.

**What to check** — Open `release/main/README.md` and verify `main-menu.png` (`640x480`) shows the `Lemmings WEBOLUTION` logo, `gameplay-landscape.png` (`640x480`) shows `MM_BOMB` with walking lemmings and the left skill panel, and `gameplay-portrait.png` (`390x780`) shows `MM_BOMB` with the bottom 2x4 touch skill panel.
