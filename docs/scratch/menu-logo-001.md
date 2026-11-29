# Menu logo WEBOLUTION (`menu-logo-001`)

User request (2026-11-28): rewrite the decoded main-menu splash backdrop `TEXTURES\MAIN_LOGO.BMP` at load time so the subtitle reads **WEBOLUTION** instead of **REVOLUTION**, changing only `R` to `W` and `V` to `B` while leaving `E` and `OLUTION` and all surrounding pixels untouched.

## Call Path and Implementation

- Production call path: `FrontendSession::create` ([FrontendSession.cpp](../../src/app/FrontendSession.cpp#L87-L115)) decodes `TEXTURES\MAIN_LOGO.BMP` via `loadTexture`, validates `640x480`, and calls `rewriteMenuLogo(*logo)` ([MenuLogo.h](../../src/app/MenuLogo.h), [MenuLogo.cpp](../../src/app/MenuLogo.cpp)) before storing `menuBackdrop_` and rendering `menu_` (desktop + GL), `languageImage_`, `soundImage_`, `shortcutsImage_`, and `composePortraitMenu`.
- `loadTexture` itself is unchanged, so asset decoding and texture-cache tests continue to observe the installed `MAIN_LOGO.BMP` directly; only `FrontendSession`'s copy is rewritten, and no game files or pixel-derived assets are added to the repository.
- Load-time synthesis in `rewriteMenuLogo`:
  - Samples per-row yellow foreground RGB values directly from untouched letters `E..N` (`x=248..406, y=147..161`) and `E`'s lower-edge alpha profile (`x=253..258, y=161`).
  - Restores clean background behind `R` (`x=227..247`) and `V` (`x=265..285`) by smooth vertical interpolation between clean surrounding scanlines (`y=145`/`146` and `y=160..166`).
  - Extracts normalized foreground coverage masks for `R` (`x=228..244`) and `V` (`x=265..285`).
  - Builds `W` (`24x15` at `x=221..244`, keeping the `3` px gap `x=245..247` before `E` and expanding leftward into clean backdrop) by combining `R`/`V` vertical outer stems with `V`'s diagonal stroke resampled at identical perpendicular stroke thickness and mirrored around the centre peak.
  - Builds `B` (`17x15` at `x=266..282`, balanced between `E` ending at `261` and `O` starting at `286`/`287`) by mirroring `R`'s upper bowl vertically, matching `E`/`O`'s bottom bar (`y=158..161`), and adding a subtle right-edge waist indent at `y=154`.
  - Composites `W` and `B` with a Gaussian drop shadow (`dx=2.8`, `dy=2.9`, `sigma=1.25`, `opacity=0.80`) fitted to `E`/`O`/`I` over the restored background, clamped strictly to `[219..247]` (`W`) and `[265..285]` (`B`).
- Test update ([test_frontendsession.cpp](../../src/__test__/test_frontendsession.cpp#L62-L82)): the prior oracle check compared `s->image().rgba` byte-for-byte against `renderMainMenu(*logo, ...)` using raw `MAIN_LOGO.BMP`, which directly encoded the `REVOLUTION` subtitle. It now asserts exact pixel equality everywhere outside the two rewritten boxes (`y in [145..166]`, `x in [219..247]` or `[265..285]`) and verifies `W` stem, `B` bottom bar, and cleared `V` flare pixels inside them.

## Evidence and Checks

- Before/after and crop frames:
  - Raw `MAIN_LOGO.BMP`: [before_main_logo.png](../../build/menu-logo-001/before_main_logo.png)
  - Rewritten `MAIN_LOGO.BMP`: [after_main_logo.png](../../build/menu-logo-001/after_main_logo.png)
  - 6x enlarged comparison crop: [crop_before_after_6x.png](../../build/menu-logo-001/crop_before_after_6x.png)
  - Language page and portrait menu frames: [after_language.png](../../build/menu-logo-001/after_language.png), [after_portrait_menu.png](../../build/menu-logo-001/after_portrait_menu.png), [after_portrait_language.png](../../build/menu-logo-001/after_portrait_language.png)
- Difference mask & pixel count ([diff_mask.png](../../build/menu-logo-001/diff_mask.png), [probe_frames.log](../../build/menu-logo-001/probe_frames.log)): `changed_pixels=994`, `total_pixels=307200`, `outside_rewritten_box=0`, `bbox=(220..285,146..166)`.
- Software and native GL main menu screenshots (`webolution.exe --game-dir "Lemmings Revolution" --frontend --no-audio --renderer software|gl --frames 2 --window-shot ...`, private `LOCALAPPDATA`): [menu_software.png](../../build/menu-logo-001/menu_software.png), [menu_gl.png](../../build/menu-logo-001/menu_gl.png); `soft==gl: True`.
- Native build (`cmake --build build/agent-native/main --parallel 8 --target smoke_tests`) and Emscripten build (`cmake --build build/cmake/emscripten-release --parallel 8 --target webolution`) compiled cleanly with zero warnings in `MenuLogo.cpp`.
- Smoke CTest suite (`ctest --test-dir build/agent-native/main -L smoke -j 4 --output-on-failure`, [smoke_ctest.log](../../build/menu-logo-001/smoke_ctest.log)): 95/95 passed after the final edit.
- Promoted replays (`docs/playtest/replays/`): all 32 `.replay` files are headless in-level recordings and do not load `MAIN_LOGO.BMP` or open `FrontendSession` (not affected).
- Supervisor `verify.py --profile smoke` gate: pending after worker exit.

**Handoff** — `needs_review`. Supervisor `verify.py --profile smoke` is pending.
**Next action** — Review the diff and smoke gate, then confirm the main menu, Language page, and portrait menu in desktop and browser playtest.

**What to check** — Open the game to the Main Menu (software and GL/browser), click **Language Selection**, and check a portrait viewport: expect the splash subtitle to read **WEBOLUTION** cleanly in matching yellow-gold lettering with drop shadow, no remnants of **R** or **V**, and the rest of the artwork unchanged.
