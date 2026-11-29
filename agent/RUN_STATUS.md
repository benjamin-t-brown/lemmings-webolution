# Current run status (generated)

Derived from tasks.json and the latest loop result; do not edit manually.
Task acceptance is not project completion or proof of gameplay fidelity.
Read IMPLEMENTATION_PLAN.md for priorities and docs/STATUS.md for the fidelity ledger.

## Queue

- oracle-001: **blocked** — Propose a bounded original-game comparison
- native-006: **blocked** — Add expected-result coverage for texture pixel-format enumeration
- multi-hatch-release-001: **blocked** — Release lemmings per hatch on multi-hatch levels
- rat-hit-sound-002: **blocked** — A lemming punched off by a rat plays the original's sound, not Ohno
- gl-presenter-web-001: **blocked** — OpenGL phase 2b: WebGL2 presenter, Start-page renderer choice and software fallback
- gl-perf-001: **blocked** — OpenGL performance: native GL frame cost far below software, no per-frame GPU stalls
- teleport-spin-out-001: **ready** — Lemmings spin out of the arrival portal, not only into the departure portal

## Recently completed queue entries

- web-gl-only-001: Web build always uses WebGL2: remove the Start page renderer choice
  Accepted: 2026-11-29T08:16:20.093475+00:00
  Verification evidence: `build/agent-runs/20261129T075822-66672-beae128d/verification.log`
  Verification evidence: `build\agent-runs\20261129T075822-66672-beae128d\verification.log`
- main-export-gl-001: Main export includes the OpenGL, WebGL2 and menu logo sources and builds standalone
  Accepted: 2026-11-29T08:25:56.667499+00:00
  Verification evidence: `build/agent-runs/20261129T081620-67420-552226ca/verification.log`
  Verification evidence: `build\agent-runs\20261129T081620-67420-552226ca\verification.log`
- menu-pointer-001: Menus highlight the button under the cursor and take one click: in-level menu, Options page
  Accepted: 2026-11-29T09:06:16.251022+00:00
  Verification evidence: `build/agent-runs/20261129T085506-65272-d5deb472/verification.log`
  Verification evidence: `build\agent-runs\20261129T085506-65272-d5deb472\verification.log`
- hatch-rate-buttons-portrait-001: Spawner +/- rate buttons only in the portrait layout
  Accepted: 2026-11-29T16:08:47.793596+00:00
  Verification evidence: `build/agent-runs/20261129T155836-60748-52edadc1/verification.log`
  Verification evidence: `build\agent-runs\20261129T155836-60748-52edadc1\verification.log`
- counter-panel-flush-001: Lock In quota counter sits flush on the cylinder instead of floating outside it
  Accepted: 2026-11-29T16:34:36.187145+00:00
  Verification evidence: `build/agent-runs/20261129T161802-66784-9691e16e/verification.log`
  Verification evidence: `build\agent-runs\20261129T161802-66784-9691e16e\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-d188b0c7ce2f46a4b17666bac5b7a93d/result.json`
- Status: **blocked**
- Duration: 0h 18m 31s
- Completed in this invocation: counter-panel-flush-001
- Reason: No authorized production task is ready. The accepted menu, portrait hatch-control, and quota-counter fixes cover Playtest 31 H1–H4. The Lock In recording reproduces a return to the map with 0/11 saved and identifies no additional gameplay defect. Playtest 30 reached E17_KF_1 through the ordinary map route, with a best result of 1/45 across five attempts and no reproducible failed action. The next playable-v1 dependency is a human playtest on that route. A win followed by a restart and a check th

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
