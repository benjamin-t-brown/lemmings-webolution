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
- menu-pointer-001: **ready** — Menus highlight the button under the cursor and take one click: in-level menu, Options page

## Recently completed queue entries

- portrait-map-results-001: Phone portrait: level-select map with enlarged node touch targets, and portrait results screen
  Accepted: 2026-11-29T06:42:41.709965+00:00
  Verification evidence: `build/agent-runs/20261129T062442-58980-9acf50bc/verification.log`
  Verification evidence: `build\agent-runs\20261129T062442-58980-9acf50bc\verification.log`
- gl-web-001: OpenGL web: the finished GL renderer on WebGL2, with the parked presenter of gl-presenter-web-001
  Accepted: 2026-11-29T07:31:09.571483+00:00
  Verification evidence: `build/agent-runs/20261129T071635-58980-985f597e/verification.log`
  Verification evidence: `build\agent-runs\20261129T071635-58980-985f597e\verification.log`
- readme-shots-001: Refresh the README screenshots after the logo, GL and portrait work
  Accepted: 2026-11-29T07:44:22.368968+00:00
  Verification evidence: `build/agent-runs/20261129T073109-58980-d1971bef/verification.log`
  Verification evidence: `build\agent-runs\20261129T073109-58980-d1971bef\verification.log`
- web-gl-only-001: Web build always uses WebGL2: remove the Start page renderer choice
  Accepted: 2026-11-29T08:16:20.093475+00:00
  Verification evidence: `build/agent-runs/20261129T075822-66672-beae128d/verification.log`
  Verification evidence: `build\agent-runs\20261129T075822-66672-beae128d\verification.log`
- main-export-gl-001: Main export includes the OpenGL, WebGL2 and menu logo sources and builds standalone
  Accepted: 2026-11-29T08:25:56.667499+00:00
  Verification evidence: `build/agent-runs/20261129T081620-67420-552226ca/verification.log`
  Verification evidence: `build\agent-runs\20261129T081620-67420-552226ca\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-6037fa9054fb4980b9bf9d1494c5a795/result.json`
- Status: **blocked**
- Duration: 0h 14m 37s
- Completed in this invocation: web-gl-only-001, main-export-gl-001
- Reason: The latest authorized fixes are accepted. The next playable-v1 dependency is human playtest evidence on the remaining routes. On node 40, E17_KF_1, the five Playtest 30 attempts ended in Retry or return to map, with a best of 1/45 and no specific runtime failure identified. The retained idle sweep establishes that the level loads, renders and releases all 50 lemmings. A playtest that identifies the first failing action and its visible result would establish which production path needs repair. Th

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
