# web-save-upload-001: upload and download a saved game on the web Start page

## Production call path
- Path the game uses: `makeDefaultSaveStore` -> `localAppDataDirectory` (non-Windows: `xdgDataDirectory`) -> `cloneSavePathUnder`,
  `src/save/SaveStore.cpp:142-175`. With `Module.ENV.XDG_DATA_HOME = '/store'` (`webolution.html` preRun) that is
  `/store/LemmingsWebolution/SavedGame.dat` on the IDBFS mount made by `loadSaveAndOfferStart()`. The game writes a temporary
  `SavedGame.dat.tmp` beside it and `web::replaceSave` (`src/web/Browser.cpp:165-198`) renames it over the target, then `FS.syncfs(false)`.
- Load timing (source trace): `main()` runs only on the Start click (`noInitialRun`), and `FrontendSession::create(*library, store, ...)`
  (`src/app/main.cpp:3526`, `FrontendSession.cpp:131-139`) calls `store->load()` inside it, reading the file then. Nothing reads the
  save before the mount, so an uploaded file is used with no C++ change.
- Import: `offerStart()` shows `#upload-save`; `#save-input` (`.dat`) -> `File.arrayBuffer()` -> `importSavedGame(Module.FS, bytes, confirm)`
  in `src/web/web-game-data.mjs`. Export: `#download-save` -> `exportSavedGame(Module.FS)` -> Blob + temporary object URL (revoked after 1 s)
  -> download `SavedGame.dat`. The Start click hides both controls and the status line.

## Behavior
- Not exactly 1504 bytes: "That file is not a saved game (expected 1504 bytes, got N)."; nothing touched, no prompt.
- Existing save: `confirm('Replace the saved game stored in this browser?')`; declined changes nothing.
- Order: write `.tmp`; copy previous save to `SavedGame.dat.bak` (one backup); `FS.rename(.tmp, SavedGame.dat)`; `FS.syncfs(false)`.
  A failure before the rename removes the `.tmp` and leaves the old save. A `syncfs` failure restores the previous bytes (or removes the first save),
  as `commitSave` does. Rewritten files get an mtime past the old one so IDBFS pushes them (same rule as `commitSave`).
- Download is hidden when there is no save, so no empty file; a stored file that is not 1504 bytes reports an error instead of downloading.
- Markup: `#page-actions` wraps Change game data and the two links (`:has` rule hides the empty wrapper); links use the `#keep-files` look.

## Checks
- `node src/__test__/test_web_saved_game.mjs` (stub FS; legacy ctest `web_saved_game`, registered in `cmake/webolution_tests.cmake`): wrong size,
  first save, declined replace, replace with one backup, rename/tmp-write/backup-write failure leaving the old save, syncfs failure rollback,
  export is read-only, export-then-upload round trip, markup. Passed.
- Real bytes: `build/web-save-upload-001/realfile.mjs` imports a copy of `Lemmings Revolution/SavedGame.dat` (1504 bytes) and exports it byte-identical
  (`realfile.log`). The installed save was only copied.
- `python scripts/export_main.py`: Export scan passed (264 files).
- Native `smoke_tests` build and `ctest -L smoke -j4` with `-DWEBOLUTION_GAME_DIR` set: 95/95 passed (`build/web-save-upload-001/smoke.log`,
  `native-build.log`). Emscripten build of `build/cmake/emscripten-release` linked (`emscripten-build.log`); the built `webolution.html` has the controls.
- Supervisor smoke gate: pending. Replays: none run; no game code, codec or SaveStore changed, so no recording can diverge.
- Line endings: my edit of `cmake/webolution_tests.cmake` wrote CRLF; converted back to LF.

## Limitations
- Not viewed in a real browser (no input focus, file chooser or download prompt exercised); the stub FS models the Emscripten FS calls used
  (`analyzePath`, `mkdir`, `readFile`, `writeFile`, `stat`, `utime`, `rename`, `unlink`, `syncfs`). Link colour and layout are CSS only.
- Provisional: 1-s object URL revoke delay; the controls are not shown after a game ends (the runtime has exited; reload to play again).
- `test_web_game_data.mjs` was not touched; it checks a mobile-warning shell that the page no longer has, and is outside this task.

## Handoff
web-save-upload-001: Start page has "Upload saved game" and "Download saved game" links backed by `importSavedGame`/`exportSavedGame` (tmp + rename, `.bak`, `syncfs`), no C++ change.
Needs review; node stub-FS test and local smoke pass, supervisor gate pending.

## What to check
Web Start page after loading game data: "Upload saved game" and (once a save exists) "Download saved game" sit under Start, centered, next to Change game data.
Choose the copy of `SavedGame.dat`: "Saved game loaded..." shows; choosing a 10-byte file shows the size message; choosing a second file asks to replace.
Start game: the Level Select shows the uploaded progress. Download returns a 1504-byte `SavedGame.dat` that uploads again.
