# Release for Windows and Linux

## Versioning (`MAJOR.MEDIUM.MINOR` / `X.Y.Z`)

- **Minor (`X.Y.Z+1`)**: retail-parity bug fixes and small polish tweaks.
- **Medium (`X.Y+1.0`)**: bigger improvements and new features.
- **Major (`X+1.0.0`)**: reimplementations, ports, or major rewrites.

Before releasing, raise `VERSION` in `CMakeLists.txt` to the new release
version (for example `1.0.2`), export and push `main`, then run the workflow or
push the matching `v` tag. The release workflow validates that the requested or
tagged version core (ignoring any prerelease or build suffix) matches `VERSION`
in `CMakeLists.txt` at the release commit.

Use GitHub **Actions → Publish desktop release → Run workflow**. Select
**main**, enter the matching semantic version such as **1.0.2** without the
`v` prefix, and check **prerelease** if appropriate. GitHub Actions builds
that commit for both platforms and tags it `v1.0.2` after checking both packages.

You can also push the matching tag on a commit from public `main`. For example,
from that commit run `git tag v1.0.2` and `git push origin v1.0.2`.
Versions with a prerelease suffix such as `v1.0.2-rc.1` are marked as
prereleases automatically.

Each release contains generated notes and both archives with their `.sha256` files.

- `lemmings-webolution-<tag>-windows-x64.zip` bundles the executable and its DLLs.
- `lemmings-webolution-<tag>-linux-x64.tar.gz` is built on Ubuntu 24.04 and links
  against system SDL2 (2.0.22 or later). Install SDL2 with
  `sudo apt install libsdl2-2.0-0` or your distribution's equivalent.

Both archives include a `README.txt` and `LICENSE`. Players put the two game boxes
or a CD image (`.iso` or raw `.bin`) beside the executable. Linux writes imported
boxes to `GameData/` and progress to `SavedGame.dat` under
`$XDG_DATA_HOME/LemmingsWebolution` or `~/.local/share/LemmingsWebolution` by default.
The Windows data folder is `%LOCALAPPDATA%\LemmingsWebolution`.

The browser game published to GitHub Pages and the desktop build checks use the
project `VERSION` from `CMakeLists.txt` directly; the version only changes when
preparing a release.

**Check desktop builds** also runs for pull requests. Desktop packages are
published separately using the version entered above or the pushed tag.
