# options-escape-keeps-001

[Playtest 31 H6](../playtest/2026-11-29-playtest-31.md) (user decision 2026-11-29) rejects the unrequested review change in `options-accept-hitbox-001` (`1465ce6`) that made Escape on the Options page discard changes. On both callers—main-menu Options and Play Current Game → Just Climb (`MM_CLIMB_002`, node 0) → Escape → Options—Escape must keep and commit the changes, as before `1465ce6`.

## Production call path and test justification

- Both callers route `SDLK_ESCAPE` through `handleSoundOptionsInput` ([FrontendWindow.cpp](../../src/app/FrontendWindow.cpp#L81-L97), called from `runFrontendWindow` at [line 169](../../src/app/FrontendWindow.cpp#L167-L169) and the `SoundOptions` branch of `main.cpp` at [line 2222](../../src/app/main.cpp#L2221-L2226)) to `FrontendSession::pressEscape` ([FrontendSession.cpp](../../src/app/FrontendSession.cpp#L519-L522)).
- `FrontendSession::pressEscape` now calls `closeSoundOptions(true)` when on `Screen::SoundOptions`, restoring the pre-`1465ce6` behavior: `finishSoundEdit(true)` commits `editingSound_` to `acceptedSound_`, refreshes the map if `unlockAllLevels` changed, writes `SoundSettings.dat` through the existing `soundFile_` sink when changed, and `state_.returnFromSoundOptions()` returns to `Screen::Menu` or `Screen::Dialog` (`levelMenu->open()` in `main.cpp`). Escape on `KeyboardShortcuts` still falls through to `state_.press(shell::Key::Esc)` (`Screen::SoundOptions`), and `O` in-level still closes via `closeLevelMenu(true)` → `finishSoundEdit(true)`.
- The `SoundMenu` Accept plate hit test ([SoundMenu.cpp](../../src/app/SoundMenu.cpp#L177-L179)), Return on Accept, volume controls, keyboard focus, portrait targets, and caller return actions are untouched ([Archived `1465ce6` diff](../../build/options-escape-keeps-001/1465ce6-options.patch)).
- In [test_menupointer.cpp](../../src/__test__/test_menupointer.cpp#L140-L276), `1465ce6` changed phases 5–6 to exit frontend Options with `UP` + `RETURN` on Accept instead of Escape, and changed phase 12 to assert Escape discarded the in-level Music preview (`segmentsAfterFrontendClick`). Those expectations encoded the rejected behavior, so phases 5–6 are restored to `SDLK_ESCAPE` (retaining the phase 6 `Screen::Menu` check) and phase 12 is restored to require `segmentsAfterFrontendClick + 1`, while keeping all Accept plate edge and 1 px miss checks added in `1465ce6`.

## Checks

- Native `smoke_tests` and `test_menupointer` compiled under MinGW-w64 GCC 16.1.0, and Emscripten linked `webolution.js` (`293326` B) / `webolution.wasm` (`4864805` B); browser runtime and audio playback remain unverified (SDL dummy audio). [Native build](../../build/options-escape-keeps-001/native-build.log) · [Emscripten build](../../build/options-escape-keeps-001/emscripten-build.log)
- `menupointer` passed in 1.11 s, and all 95 smoke-labelled CTests passed in 33.39 s (including the 102-level sweep chunks). [Pointer test](../../build/options-escape-keeps-001/menupointer-test.log) · [Smoke CTests](../../build/options-escape-keeps-001/smoke-ctest.log)
- All 30 promoted recordings under `docs/playtest/replays/` reproduced (`total=30 fail=0`), including Just Climb (`MM_CLIMB_002`, step 1252, `saved=10/1 won=1 completed=1`). [Replay table](../../build/options-escape-keeps-001/replays.tsv)

**Handoff** `needs_review`. Supervisor `verify.py --profile smoke` is pending.\
**Next action** Review the diff and supervisor smoke result, then confirm in playtest.

**What to check** With a private save root, open Options from the main menu, add a Music segment, press Escape, and reopen Options (and repeat inside Just Climb `MM_CLIMB_002` via Escape → Options → change Music → Escape → reopen Options); expect return to the caller and the extra Music segment to remain kept and persisted across restart without altering `SavedGame.dat`.
