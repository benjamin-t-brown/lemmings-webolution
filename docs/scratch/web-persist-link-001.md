# web-persist-link-001: storage notice link and wording

Playable v1, web Start page. Follows web-persist-storage-001. Only `src/web/webolution.html` changed in this task.

## Change
- `#keep-files` stays a `<button type="button" hidden>`; its text is now `Grant Permissions: Persistent Data`. Id, `keepButton.onclick`, `disabled` while the request runs and hide-after-answer are untouched.
- CSS: removed `#storage-note button { margin-top }` and `#keep-files` from the `#change-data` size rule (`#change-data` unchanged). New `#keep-files` rule: inline, no border or background, colour `#abe4ff` (the page's earlier link colour; no other link remains in the page), underline, `cursor: pointer`, `font: inherit`. The existing `button:focus-visible` outline still applies. `#keep-files:disabled` stays link-like, dimmed, `cursor: wait`. The link sits inline after the notice text in the centred `#storage-note`.
- `showStorage()` not-granted text now ends `You may have to load them again, including saves.` The granted note, the refusal note and the unreported (no note) state are unchanged.

Call path: `showStorage(persistent)` (from `install` / `launch`) -> `#storage-note` / `#keep-files`; click -> `gameData.requestPersistence()` (unchanged).

## Checks
- Stub DOM, real `showStorage` and `onclick` extracted from the file: [stub.mjs](../../build/web-persist-link-001/stub.mjs). True: granted note, link hidden. False: new notice, link shown. Unreported: note hidden, link hidden. Click: link disabled during the request. After granted: link hidden, granted text. After refused: link hidden, refusal text. Output was in the session; rerun with `node build/web-persist-link-001/stub.mjs`.
- `python scripts/export_main.py`: Export scan passed (264 files).
- Emscripten release build OK, built html equals source. [log](../../build/web-persist-link-001/web-build.log). Needed `unset EMSDK_PYTHON` in this shell (it points at a directory, not Python). Environment only; no repo change.
- Native `smoke_tests`/`webolution` (gcc-release): up to date, no C++ changed. [log](../../build/web-persist-link-001/native-build.log)
- Smoke-labelled ctest: 95/95 passed. [log](../../build/web-persist-link-001/smoke-ctest.log)
- Supervisor smoke gate: pending.
- Replays: none run; no game code changed, so no recording can diverge.

## Limitations
Not viewed in a real browser: the look of the link (colour, underline, focus outline) is from the CSS only. The link colour is provisional.

## Handoff
web-persist-link-001 done: the keep-files control is a link-styled button reading "Grant Permissions: Persistent Data", and the not-granted notice now names saves.
Needs review; the supervisor smoke gate is pending.

## What to check
Web Start page in a browser that reports non-persistent storage, after loading game data: the notice reads "...You may have to load them again, including saves." followed by an underlined blue "Grant Permissions: Persistent Data" link, centred. Tab to the link: a focus outline shows. Click it: it dims while the request runs, then disappears, and the note changes to the granted or refusal text.
