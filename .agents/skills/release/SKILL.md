---
name: release
description: >-
  Cut a new Lemmings Webolution release from develop: bump VERSION in
  CMakeLists.txt, export and scan the clean public main branch via
  scripts/export_main.py, commit via a temporary worktree, tag vX.Y.Z,
  and push main + tag to trigger GitHub Pages and desktop release workflows.
  Use when the user invokes /release or asks to cut/publish a new release.
---

# Cut a New Release

`main` is a clean public export branch — **never** `git merge develop` into `main`.
Always export from `develop` using [scripts/export_main.py](../../../../scripts/export_main.py)
and follow [release/main/RELEASING.md](../../../../release/main/RELEASING.md).

## 1. Pre-flight checks

1. Confirm you are on `develop` and check `git status -sb`. Commit any pending
   accepted work on `develop` first so the tree is clean.
2. Read the current `VERSION` in [CMakeLists.txt](../../../../CMakeLists.txt) and
   check the latest tags (`git tag --sort=-creatordate`).
3. Determine the next version (`MAJOR.MEDIUM.MINOR` / `X.Y.Z`) and a short
   one-line release summary from commits since the previous release commit:
   - **Minor (`X.Y.Z+1`)**: default for retail-parity bug fixes and small UI/polish tweaks.
   - **Medium (`X.Y+1.0`)**: bigger improvements and new features.
   - **Major (`X+1.0.0`)**: reimplementations, ports, or major rewrites.
4. Check `git rev-parse main origin/main` (fetch first if needed) to confirm local
   `main` matches `origin/main` and has not diverged.

## 2. Bump version on `develop`

1. Update `VERSION <new>` in `CMakeLists.txt` (preserve LF line endings).
2. Commit on `develop`:
   ```sh
   git add CMakeLists.txt
   git commit -m "Webolution <version>: <summary>"
   ```
3. Record the short commit SHA (`git rev-parse --short HEAD`).
4. If the user asked to push `develop` as well, run `git push origin develop`.

## 3. Export and scan the public tree

Run from the repository root:

```sh
python scripts/export_main.py
```

Require `Export scan passed (<N> files).` with exit code 0. If the scan reports
any hits (development-history text, non-LF endings, excluded files), stop and
fix them on `develop` before updating `main`.

## 4. Commit to `main` via a temporary worktree and tag

Use a temporary worktree so `develop` stays checked out and untouched:

1. Create the worktree:
   ```sh
   git worktree add build/main-worktree main
   ```
2. Replace the worktree contents (preserving `.git`) with `build/main-export/`:
   ```python
   import shutil
   from pathlib import Path

   src, dst = Path("build/main-export"), Path("build/main-worktree")
   for p in list(dst.iterdir()):
       if p.name == ".git":
           continue
       shutil.rmtree(p) if p.is_dir() else p.unlink()
   for f in src.rglob("*"):
       if f.is_file():
           out = dst / f.relative_to(src)
           out.parent.mkdir(parents=True, exist_ok=True)
           shutil.copyfile(f, out)
   ```
3. Inspect `git -C build/main-worktree diff --stat` and `status --short` to
   verify only expected production files changed.
4. Commit, tag, and clean up the worktree:
   ```sh
   git -C build/main-worktree add -A
   git -C build/main-worktree commit \
     -m "Webolution <version>: <summary>" \
     -m "Exported from the develop branch at <short-sha> by scripts/export_main.py."
   git -C build/main-worktree tag v<version>
   git worktree remove build/main-worktree
   ```

## 5. Push `main` and the release tag

Never push without the user's permission (if the user already asked to push /
cut the release, proceed):

```sh
git push origin main v<version>
```

Pushing `main` deploys the browser build to GitHub Pages (`.github/workflows/pages.yml`),
and pushing `v<version>` triggers the Windows & Linux desktop release workflow
(`.github/workflows/release.yml`). Report the commit SHAs on `develop` and `main`,
the pushed tag, and the export file count.
