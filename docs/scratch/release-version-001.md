# release-version-001

[Playtest 31](../playtest/2026-11-29-playtest-31.md) ("Release versioning", user decision 2026-11-29) requires the patch number to advance only for releases instead of on every commit to `main`.

## Changes

- [CMakeLists.txt](../../CMakeLists.txt#L3-L16): bumped `project(webolution VERSION ...)` from `1.0.1` to `1.0.2`, removed `option(WEBOLUTION_MAIN_BUILD ...)` and its `git rev-list --first-parent --count` patch-increment block, kept the `WEBOLUTION_VERSION` override, its character check, `WEBOLUTION_VERSION_STRING`, and the Windows `Version.rc.in` file/product version logic, and logged `-- Webolution version: ${WEBOLUTION_VERSION}` at configure time.
- [build-check.yml](../../release/main/.github/workflows/build-check.yml#L26-L56) and [pages.yml](../../release/main/.github/workflows/pages.yml#L30-L33): removed `-DWEBOLUTION_MAIN_BUILD=...` from Linux, Windows, and WebAssembly configures so desktop build checks and GitHub Pages builds use the `CMakeLists.txt` project `VERSION` (`1.0.2`).
- [release.yml](../../release/main/.github/workflows/release.yml#L56-L70): updated the `validate` job to capture the `major.minor.patch` core of the requested or tagged semantic version, parse `project(webolution ... VERSION ...)` from `CMakeLists.txt` at `HEAD`, and fail with a clear error when the version core differs (while keeping semver, `origin/main` ancestry, tag existence, and existing-release checks).
- [RELEASING.md](../../release/main/RELEASING.md): documented raising `VERSION` in `CMakeLists.txt` and exporting/pushing `main` before running **Publish desktop release** or pushing the matching `v` tag, updated examples to `1.0.2`, and replaced the commit-counting paragraph.

## Checks

- `python scripts/export_main.py` passed (`Export scan passed (264 files)`). [Export log](../../build/release-version-001/export-main.log) · [Saved diff](../../build/release-version-001/changes.patch)
- Configuring a scratch copy of `build/main-export/` under `build/release-version-001/` printed `-- Webolution version: 1.0.2` (and `-- Webolution version: 1.0.2-rc.1` with `-DWEBOLUTION_VERSION=1.0.2-rc.1`); scratch tree/build directories were deleted afterward. [Configure log](../../build/release-version-001/export-configure.log) · [Override log](../../build/release-version-001/export-configure-override.log)
- Exercised the `release.yml` PowerShell version-core check against exported `CMakeLists.txt` (`1.0.2`, `1.0.2-rc.1`, `1.0.2+build.7` passed; `1.0.1`, `1.0.3`, `1.0.3-rc.1`, `bad` failed). [Validation check](../../build/release-version-001/release-validate-check.log)
- Native `gcc-release` `smoke_tests` (520 Ninja steps, MinGW-w64 GCC 16.1.0, `-U WEBOLUTION_VERSION` to clear stale `0.1.0-dev` cache) compiled; `webolution.exe --version` printed `Lemmings Webolution 1.0.2`, and all 95 smoke-labelled CTests passed in 34.72 s. [Native build](../../build/release-version-001/native-build.log) · [Smoke CTests](../../build/release-version-001/smoke-ctest.log)
- `emscripten-release` compiled and linked `webolution.js` (`293325` B) and `webolution.wasm` (`4864788` B); `node build/cmake/emscripten-release/webolution.js --version` printed `Lemmings Webolution 1.0.2`. [Emscripten build](../../build/release-version-001/emscripten-build.log)
- No game code or simulation paths changed; GitHub Actions workflows and browser runtime were not executed remotely. Supervisor `verify.py --profile smoke` is pending.

**Handoff** `needs_review`. Supervisor `verify.py --profile smoke` is pending.\
**Next action** Review the diff and supervisor smoke result, then export/push `main` for `1.0.2` or confirm locally.

**What to check** Run `webolution.exe --version` and launch the game into the main menu or Just Climb (`MM_CLIMB_002`, node 0); expect `Lemmings Webolution 1.0.2` in `--version` and the window title, and expect `1.0.2` on Pages after exporting `main`.
