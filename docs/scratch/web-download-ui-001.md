# web-download-ui-001 · Web setup page: Basher faces right, centered layout, progress bar

User request of 2026-11-29 for the web Start page. No playtest-ledger defect; this is page polish with no game code touched.

**Production call path.** `webolution.html` `#download` click → `install()` → `gameData.download(report, signal)` → `downloadIso` → `forwardReader` (unchanged). The report callback now calls `dataTools.downloadProgress(bytes)` from `web-game-data.mjs` and writes a `<progress>` bar and a percent/megabytes line. [Page](../../src/web/webolution.html) · [Module](../../src/web/web-game-data.mjs)

- **Basher.** `src/app/icon/loading/basher.gif` is now a mirrored copy. The page still loads `basher.gif`; `blocker.gif` is untouched (empty diff). `mirror_gif.py` decodes each frame's LZW data, flips every row and sets the left offset to `96 - (left + width)`. Palettes, graphic-control blocks and the loop extension are copied verbatim. `compare_gif.py` found 24 frames, 96×96, loop 0 on both, and 0 mismatches in flipped pixels, delay (6), disposal and transparency (index 255). [Scripts and comparison](../../build/web-download-ui-001/gif-compare.log) · [Mirrored output](../../build/web-download-ui-001/basher-mirrored.gif)
- **Centering.** `text-align: center` comes from CSS on `main`, `#setup`, `#setup-options`, `.route`, `#status` and `#data-notes`. `.actions` and the new `#transfer` use `justify-content: center`. The inline `style="text-align: center;"` is gone.
- **Download route.** The archive.org link and the "You can also download the CD image yourself." sentence are removed. The route keeps its heading and **Download game data** button. While downloading, the `downloading` class moved from `#setup-options` to `#setup`, which now hides the heading, intro and all routes. Only the progress bar, its percent/MB line and **Cancel** remain, and the status line stays above them.
- **Progress.** No indeterminate state. The bar and line are shown only for the archive.org download (`#progress-area`). Local installs and CD images still show only Cancel, as before. The 150 ms throttle stays, except that a report at or past the final count always draws, so the bar reads 100%. Megabytes are 10^6 bytes.
- **Total.** `archiveImageBytes = 773,944,416` (329,058 raw 2352-byte sectors). `archiveDownloadBytes = 494,682,048`. The static ISO 9660 read of the retained local image (read in place, not copied) puts `LEMMIN~1/LEMPATCH.EXE` at LBA 207,663 with 5,447,696 bytes, which is 2,661 sectors and ends at LBA 210,324. 210,324 × 2352 = 494,682,048, which also matches the `lastNeededSectorEnd` recorded by `web-game-data-001`. The streamed reader counts raw bytes from offset 0, so the count includes the 304 bytes of per-sector overhead (2352 vs 2048). Real network chunks end somewhat past the total, so the percentage is clamped. [Derivation script and output](../../build/web-download-ui-001/sfx-end.log)
- **Export scan.** `scripts/export_main.py` pins the loading-GIF SHA-256, so the `basher.gif` pin is updated to `ff01884c…80efb`. Only that line changed.

## Checks

- `check_page.mjs` parses the page and applies its own `display:none` rules. In the idle state it lists the routes with no archive.org link or sentence. In the downloading state exactly `<progress>`, the percent/MB line and Cancel are visible, with no h1, h2, anchor or fieldset. It also checks the CSS alignment rules, the absence of inline `text-align`, the progress label, and the math at 0 / half / final / past-final: 0%, 50%, 100% ("494.7 of 494.7 MB"), 100%. The DOM state is modelled from the handler's writes rather than by running the inline script. [Check log](../../build/web-download-ui-001/check_page.log)
- The inline script passes `node --check`. The Emscripten release build succeeded and its `webolution.html`, `web-game-data.mjs`, `basher.gif` and `blocker.gif` match the sources. The native `smoke_tests`/`webolution` targets were already up to date. [Web build](../../build/web-download-ui-001/web-build.log) · [Native build](../../build/web-download-ui-001/native-build.log)
- **Review fix (hidden cascade).** `#transfer { display: flex }` (specificity 1,0,0) overrode `[hidden] { display: none }`, so Cancel showed on the idle page. The global rule is now `[hidden] { display: none !important; }` (src/web/webolution.html:80). `build/web-download-ui-001/check_page.mjs` now models the display cascade (specificity, `!important`, order) with `hidden` as a rule, asserts that no `[hidden]` element is re-shown, and that the idle page lists no `#transfer` or Cancel. It passes ([log](../../build/web-download-ui-001/check_page.log)) and fails on the old rule (negative control run, exit 1). The export scan was re-run and passed (264 files). The Emscripten build was not re-run after this CSS-only edit, and the supervisor's smoke gate is pending.
- `python scripts/export_main.py` reports "Export scan passed (264 files)".
- Smoke-labelled tests from the existing gcc-release tree: 95 of 95 passed. [Log](../../build/web-download-ui-001/smoke-ctest.log) The supervisor's `verify.py --profile smoke` is pending.
- Replays: none run. No game code, asset or controller changed, so no promoted recording can diverge.

## Limitations

- **Unrun.** The page has not been viewed in a browser, and no live archive.org transfer was made. Only the static DOM model and the arithmetic were checked.
- **Range fallback.** In the range-request fallback of `downloadIso` the callback counts only bytes fetched (377,136,304), so the bar would stop near 76%. It is unchanged by this task, and archive.org serves the full stream in the known case.
- **Legacy test.** `src/__test__/test_web_game_data.mjs` already fails at HEAD in `checkMobilePage` (no `mobile-warning` aside in the page). It is a legacy, Emscripten-only test, and I did not touch it.

- **Handoff** `needs_review`. The supervisor's smoke gate is pending.
- **Next action** Review the diff, then check the download page in a browser.

**What to check** Open the built web page with empty browser storage and press **Download game data**. Expect a right-facing Basher above a centered progress bar, a percent with "x of 494.7 MB", and Cancel, with no archive.org link or intro text. The bar should reach 100% as the download ends. Before pressing it, the setup text and buttons should be centered.
