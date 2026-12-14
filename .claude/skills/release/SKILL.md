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

This skill delegates to the canonical release runbook in
[`.agents/skills/release/SKILL.md`](../../../.agents/skills/release/SKILL.md).

Read `.agents/skills/release/SKILL.md` and follow its steps in order.
