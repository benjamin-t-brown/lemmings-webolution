"""Bring build/playtest-src up to the committed HEAD for scripts/Play-Clone.ps1.

Playtests run the last accepted commit, never the working tree, where queue workers keep
unreviewed edits and build their own binaries. Only files that changed since the last sync
are rewritten, with the current time, so the release build stays incremental.
"""
import io
import subprocess
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / 'build' / 'playtest-src'
MARKER = DEST / 'EXPORTED_FROM.txt'


def git(*args):
    return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True, check=True).stdout


def extract(commit, paths=()):
    data = git('archive', '--format=tar', commit, '--', *paths) if paths else git('archive', '--format=tar', commit)
    with tarfile.open(fileobj=io.BytesIO(data)) as archive:
        for member in archive.getmembers():
            if member.isfile():
                target = DEST / member.name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.extractfile(member).read())


def main():
    head = git('rev-parse', 'HEAD').decode().strip()
    last = MARKER.read_text().strip() if MARKER.exists() else ''
    if last == head:
        print(f'playtest source is current at {head[:7]}')
        return 0
    known = last and subprocess.run(['git', '-C', str(ROOT), 'cat-file', '-e', last + '^{commit}'],
                                    capture_output=True).returncode == 0
    if not known:
        extract(head)
    else:
        changed = []
        for line in git('diff', '--name-status', '--no-renames', last, head).decode().splitlines():
            status, path = line.split('\t', 1)
            if status == 'D':
                (DEST / path).unlink(missing_ok=True)
            else:
                changed.append(path)
        for start in range(0, len(changed), 200):
            extract(head, changed[start:start + 200])
    DEST.mkdir(parents=True, exist_ok=True)
    MARKER.write_text(head + '\n')
    print(f'playtest source synced to {head[:7]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
