# main-export-gl-001

The November 29 WebGL2 request led to the standalone export defect recorded in `web-gl-only-001`. That task's 243-file export passed the exclusion scan even though the allowlist omitted files named by CMake and included by the game. The installed route for the follow-up check is **Just Climb** (`MM_CLIMB_002`). [OpenGL playtest ledger](../playtest/2026-11-24-opengl-request.md), [prior export evidence](web-gl-only-001.md).

## Production path

`export_main.py` builds the allowlist in `manifest()` and `export()` copies it to `build/main-export/` before scanning the result. The public CMake targets compile the shared hardware scene and comparison code for both builds and select `NativeGlPresenter.cpp` on Windows or `WebGlPresenter.cpp` in Emscripten. `runApplication` selects the platform presenter, and `FrontendSession::create` calls `rewriteMenuLogo` from the shared game sources. `MenuRender.h`, `SkillPanel.h`, and `LemmingAnim.h` include `GlyphDraw.h`. [Export manifest](../../scripts/export_main.py), [CMake targets](../../CMakeLists.txt), [shared sources](../../cmake/webolution_sources.cmake).

The manifest adds 21 files under the existing source group reasons.

- `src/app/` implementation files `HardwareLevelScene.cpp`, `MenuLogo.cpp`, `NativeGlPresenter.cpp`, `NativeOpaqueComparison.cpp`, and `OpaqueSceneComparison.cpp`.
- `src/app/` headers `ActorGlShaders.h`, `CompositorShaders.h`, `HardwareLevelScene.h`, `HardwareSceneShaders.h`, `MenuLogo.h`, `NativeCompositor.h`, `NativeGlApi.h`, `OpaqueMeshShaders.h`, `OpaqueSceneComparison.h`, `PreparedLevelFrame.h`, `PreparedLevelLayers.h`, `PresentationBackend.h`, `PresentationShaders.h`, and `ResidentPrimary.h`.
- `src/shell/GlyphDraw.h` and `src/web/WebGlPresenter.cpp`.

## Checks and evidence

- `python scripts/export_main.py` reported **Export scan passed (264 files)**. The manifest audit matched the files written to disk, found 21 additions and zero removals, and checked the CMake compile inputs and Ninja dependencies. It found 226 distinct export inputs for Windows and 230 for WebAssembly, zero missing paths, and zero smoke targets in either export build. The existing exclusions still keep tests, decompilation notes, development tooling and game data out of the export. [Export scan](../../build/main-export-gl-001/export.log), [manifest audit](../../build/main-export-gl-001/manifest-audit.log), [prior manifest](../../build/main-export-gl-001/git-show.txt).
- Standalone `gcc-release` configured with the registered UCRT64 GCC 16.1.0 and linked `webolution.exe`. `emscripten-release` configured with the registered Emscripten 5.0.3 and linked `webolution.js` and `webolution.wasm` using the cached SDL2 port. Both builds used `build/main-export/` as the source root. The first web configure inherited an invalid `EMSDK_PYTHON` value. The successful build used the installed SDK Python through a process-local setting. [Native configure](../../build/main-export-gl-001/native-configure.log), [native build](../../build/main-export-gl-001/native-build.log), [initial web configure](../../build/main-export-gl-001/web-configure-initial.log), [web configure](../../build/main-export-gl-001/web-configure.log), [web build](../../build/main-export-gl-001/web-build.log), [artifact and cleanup log](../../build/main-export-gl-001/artifacts.log).
- The builds emitted warnings in existing code and the Emscripten link flags. This task changes packaging only, so there are no affected replay routes. Runtime play and original-game comparison were outside these checks. The supervisor smoke result is pending.

**Handoff** `needs_review`. Supervisor `verify.py --profile smoke` is pending.\
**Next action** Review the manifest diff and standalone build logs, then record the supervisor smoke result.

**What to check** Build the export, start the Windows and browser versions with the installed game data and a private save, and choose **Just Climb** (`MM_CLIMB_002`) from the map. Expect the **WEBOLUTION** menu logo, a rendered level on both platforms, and WebGL2 on the browser's normal Start path when available.
