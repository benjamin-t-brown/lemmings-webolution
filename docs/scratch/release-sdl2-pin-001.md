# release-sdl2-pin-001

[Playtest 31](../playtest/2026-11-29-playtest-31.md) ("Release versioning" / Release v1.0.2) records that the v1.0.2 Windows release job hung for 40 minutes in `Check package and write checksum` while running `lemmings_webolution.exe --version` with a system-only `PATH`: `msys2/setup-msys2@v2` installed `mingw-w64-ucrt-x86_64-sdl2-compat` (`2.32.74-5`) and `mingw-w64-ucrt-x86_64-sdl3` (`3.4.20`), whose `SDL2.dll` loads `SDL3.dll` at runtime without an import-table entry for `file(GET_RUNTIME_DEPENDENCIES)`, so `SDL3.dll` was omitted from `build/windows-release` and the missing-library dialog blocked the runner.

## Changes

- [release.yml](../../release/main/.github/workflows/release.yml#L104-L214) (`windows` job):
  - Removed `mingw-w64-ucrt-x86_64-SDL2` from `msys2/setup-msys2@v2` and added `Install pinned SDL2 2.32.10` (`shell: msys2 {0}`) right after `setup-msys2` and before configuring, installing `https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-SDL2-2.32.10-1-any.pkg.tar.zst` with `pacman -U --noconfirm` (keeping default `RemoteFileSigLevel = Required` signature verification), failing if any `sdl2-compat` or `sdl3` package is installed, asserting `pacman -Q mingw-w64-ucrt-x86_64-SDL2` is `2.32.10-1`, and checking `/ucrt64/bin/SDL2.dll` contains no `SDL3.dll` reference.
  - Added `objdump -p` checks in `Build and install Windows x64` confirming `webolution.exe` imports `SDL2.dll` and does not import `SDL3.dll`.
  - Updated `Check package and write checksum` (`shell: pwsh`) to verify `build/windows-release/SDL2.dll` is present, `SDL3.dll` is absent, `SDL2.dll` has `FileVersionRaw`/`ProductVersionRaw` `2.32.10.0` and no ASCII/UTF-16 `SDL3.dll` string, and to launch `lemmings_webolution.exe --version` with `SetErrorMode` (`0x8003`: `SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX`), a 60-second `WaitForExit(60000)` timeout with `Kill()` on timeout, and explicit failure reporting the exit code (decimal + hex), expected/actual output, and staged file list.
  - Kept `validate`, version-core checks against `CMakeLists.txt`, `Compress-Archive` packaging, `.sha256` generation, artifact upload names, `linux`, and `publish` unchanged.
- [build-check.yml](../../release/main/.github/workflows/build-check.yml#L39-L153) (`windows` job):
  - Applied the same `setup-msys2` removal, `Install pinned SDL2 2.32.10` (`pacman -U --noconfirm`) and `sdl2-compat`/`sdl3` rejection, `objdump -p` `SDL3.dll` import guard, `UCRT64_BIN` export to `$GITHUB_ENV`, and `Check built executable` (`shell: pwsh`) `SDL2.dll` `2.32.10.0` + `SetErrorMode` + 60-second guarded `webolution.exe --version` check against `CMakeLists.txt` `VERSION`.
  - Kept `linux` and [pages.yml](../../release/main/.github/workflows/pages.yml) unchanged.

## Checks and limitations

- `python scripts/export_main.py` passed (`Export scan passed (264 files)`). [Export log](../../build/release-sdl2-pin-001/export-main.log) · [Saved diff](../../build/release-sdl2-pin-001/changes.patch)
- Both workflow files parsed cleanly with `yaml-bench --canonical` (`exit 0` for both). [Release YAML](../../build/release-sdl2-pin-001/release-yaml-canonical.txt) · [Build-check YAML](../../build/release-sdl2-pin-001/build-check-yaml-canonical.txt)
- Built `build/main-export` (`-DWEBOLUTION_BUILD_TESTS=OFF -DWEBOLUTION_VERSION=1.0.2`) and staged it via `cmake --install` under `build/release-sdl2-pin-001/`; ran [run-guard-tests.ps1](../../build/release-sdl2-pin-001/run-guard-tests.ps1) against it:
  - Full staged package passed (`Lemmings Webolution 1.0.2`) in `437 ms`; build-check guard against `UCRT64` passed in `171 ms`.
  - Removing `SDL2.dll` failed fast via preflight in `8 ms` and via the `SetErrorMode` + `Process` launch guard in `25 ms` (`exit code -1073741515 (0xC0000135)`, with staged file list, no dialog/hang).
  - Mismatched version failed fast in `70 ms` with exit code `0` and staged file list. Scratch build and staged binaries/objects were deleted afterward. [Install log](../../build/release-sdl2-pin-001/export-install.log) · [Guard log](../../build/release-sdl2-pin-001/guard-checks.log)
- Native `gcc-release` `smoke_tests` compiled (`ninja: no work to do`), and all 95 smoke-labelled CTests passed in `34.51 s`. [Native build](../../build/release-sdl2-pin-001/native-build.log) · [Smoke CTests](../../build/release-sdl2-pin-001/smoke-ctest.log)
- Limitations: GitHub Actions workflows and remote `pacman -U` download/signature verification against `repo.msys2.org` were not executed remotely; no game code or gameplay replays were affected. Supervisor `verify.py --profile smoke` is pending.

**Handoff** `needs_review`. Supervisor `verify.py --profile smoke` is pending.\
**Next action** Review the workflow diff and smoke result, then export/push `main` and re-run the `v1.0.2` release workflow (or `Check desktop builds`) on GitHub Actions.

**What to check** After exporting and pushing `main`, run **Publish desktop release** for `1.0.2` (or trigger `Check desktop builds`) on Just Climb (`MM_CLIMB_002`, node 0, in the resulting Windows zip); expect `Install pinned SDL2 2.32.10` to install `2.32.10-1`, `Check package and write checksum` to pass without hanging, and the packaged `lemmings_webolution.exe --version` to print `Lemmings Webolution 1.0.2` and launch cleanly into Just Climb.
