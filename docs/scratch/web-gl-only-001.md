# web-gl-only-001

The [November 29 web renderer request](../playtest/2026-11-24-opengl-request.md) removes the renderer choice from the browser Start screen. The installed browser check route is **Just Climb** (`MM_CLIMB_002`), reached from the map.

## Production path

[webolution.html](../../src/web/webolution.html) runs the existing Start handler with `main(0, 0)`. [Browser.cpp](../../src/web/Browser.cpp) defaults `requestedWebGl()` to true. Only `?renderer=software` sets the hidden developer override. [runApplication](../../src/app/main.cpp) selects `RendererChoice::Gl` for that default browser launch. `SdlWindow::ensure` handles creation failure. `recoverLevelRenderer` calls `WebGlPresenter::fallbackToSoftware` on context loss and continues with the same simulation and input canvas. The page holds the IDBFS lock until `main` returns. Both READMEs now describe the renderer defaults, and the three retained browser checks under `build/gl-web-001/` use the URL override.

## Checks and evidence

- The native `webolution` and `smoke_tests` targets were up to date ([build log](../../build/web-gl-only-001/native-build.log)). Emscripten compiled `Browser.cpp` and linked `webolution.js` ([build log](../../build/web-gl-only-001/emscripten-build.log)). Node syntax and built artifact source checks passed ([checks](../../build/web-gl-only-001/checks.log)). Sandbox policy blocked an optional Node VM check of the inline Start handler.
- `scripts/export_main.py` reported **Export scan passed (243 files)** ([log](../../build/web-gl-only-001/export.log)). That scan checks the export allowlist. It currently omits the native and web GL presenter sources referenced by CMake. The build results above are for this checkout.
- All 32 promoted recordings reproduced. The 31 wins include Just Climb, which saved 10/1 at step 1252. The Playtest 29 `MM_TELE_003` recovered run reproduced its recorded return to map at step 12893 ([all results with per-recording logs](../../build/web-gl-only-001/replays.tsv)).
- Browser runtime evidence is pending the lead run. From the repository root, this command records creation failure, context loss, the default route, and the override. The script uses muted headless SwiftShader and isolated profiles. Logs and canvas frames go under `build/web-gl-only-001/lead/`.

  ```powershell
  & 'C:/progs/emsdk/node/22.16.0_64bit/bin/node.exe' 'build/web-gl-only-001/browser-check.mjs'
  ```

- **Handoff** `needs_review`. Supervisor `verify.py --profile smoke` is pending.
- **Next action** Run the lead command before review and review the browser logs, frames, and supervisor smoke result.

**What to check** Open the normal Start page, enter Just Climb (`MM_CLIMB_002`) from the map, and press **P** to pause. Expect a WebGL2 session with no renderer control. On induced context loss, expect the same level and save lock to persist in software while paused, and **P** to resume. With WebGL2 creation denied, expect the same Start, map, and pause flow in software.
