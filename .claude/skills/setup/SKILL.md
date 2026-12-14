---
name: setup
description: >-
  Set up this Lemmings Webolution repository for building and testing on the
  current platform (Windows MSYS2 UCRT64, Linux, macOS, or WebAssembly/Emscripten).
  Use when the user invokes /setup or asks to configure a new machine or build environment.
---

# Platform Build Setup

This skill delegates to the canonical setup runbook in
[`.agents/skills/setup/SKILL.md`](../../../.agents/skills/setup/SKILL.md) and its
probe script [`.agents/skills/setup/scripts/probe_env.py`](../../../.agents/skills/setup/scripts/probe_env.py).

Read `.agents/skills/setup/SKILL.md` and follow its steps starting with:

```sh
python .agents/skills/setup/scripts/probe_env.py --text
```
