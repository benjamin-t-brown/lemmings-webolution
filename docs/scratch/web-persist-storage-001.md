# web-persist-storage-001: request persistent storage on a click, offer a button when refused

User request of 2026-11-29 for the web Start page. No playtest-ledger defect; page polish, no game code touched, no binary analysis (REA not used).

**Production call path.**
- First setup click: `webolution.html` `wireSetup()` picker buttons and `#download` click → `requestPersistence()` (once per page) → `gameData.requestPersistence()` → `navigator.storage.persist()`. This runs before the file picker opens, the read or the download starts.
- Fallback: `install()` → `gameData.save(data)` now saves first, then calls `persist()` again. This covers drops, which have no click, and a refused first request.
- Start page: `prepare()` → `gameData.persisted()` → `prepareLaunch(data, persistent)` → `offerStart()` → `showStorage(persistent)`. `#keep-files` click → `gameData.requestPersistence()` → text update. [Page](../../src/web/webolution.html) · [Module](../../src/web/web-game-data.mjs)

- **Notes.** `storageNote()` is gone. `#storage-note` is its own muted centered `<p>` (`#9a9a9a`, no colour or icon) with the three agreed texts, kept apart from `#data-notes`. `persisted() === true` shows "The original game files are kept on this device." `false` shows the Notice text plus the **Keep game files on this device** button. After a click, a grant shows the granted text, and a refusal or error shows "Your browser chose not to guarantee storage. …". `null` shows no note. Hosted data passes `null`. Nothing mentions saved games.
- **Provisional.** After a successful click I used the "granted" wording from the later scope instruction, not the older 'Persistent browser storage granted.'.
- **Unchanged.** Nothing stored or loaded changes. Only the order of `persist()` relative to `store.save()` changed.

## Checks
- `build/web-persist-storage-001/check.mjs` runs the page's inline script in a vm with a stub DOM, stub `navigator.storage` and the real module. [Log](../../build/web-persist-storage-001/check.log) Results:
  - `persisted=false`, click grants: notice and button first, then the granted text with the button hidden.
  - `persisted=false`, click refuses: the refusal text.
  - `persisted=null`: no note.
  - `persisted=true`: granted note, no button.
  - Call order from the first picker click: `persist > click #folder-input > store.save > persist`.
  - No `navigator.storage`: `requestPersistence()` returns `null`.
- Emscripten release build succeeded and its `webolution.html` and `web-game-data.mjs` match the sources. [Log](../../build/web-persist-storage-001/web-build.log) The native `smoke_tests` and `webolution` targets were up to date. [Log](../../build/web-persist-storage-001/native-build.log)
- `python scripts/export_main.py`: "Export scan passed (264 files)".
- Smoke-labelled ctest (gcc-release): 95 of 95 passed. [Log](../../build/web-persist-storage-001/smoke-ctest.log) The supervisor's `verify.py --profile smoke` is pending.
- Replays: none run. No game code changed, so no promoted recording can diverge.
- Probe executables: none built.

## Limitations
- Not viewed in a real browser. Chrome's and Firefox's actual prompt or engagement behaviour is untested.
- `src/__test__/test_web_game_data.mjs` (legacy) already fails in `checkMobilePage` (`assert.ok(notice)`), as the previous task reported. It does not reach the storage assertions, which still match the new behaviour: `save()` returns `true`. I did not touch it.

- **Handoff** `needs_review`. The supervisor's smoke gate is pending.
- **Next action** Review the diff, then try the page in Firefox and Chrome.

**What to check** Open the built web page with game files already stored in a browser that does not grant persistence (for example a Firefox private window). Expect a calm centered note, "Notice: your browser may clear the original game files …", with **Keep game files on this device**. Click it. Expect either "The original game files are kept on this device." or "Your browser chose not to guarantee storage. …", and the button disappears. On a fresh profile, pressing **Choose folder** should trigger Firefox's storage prompt before the file picker.
