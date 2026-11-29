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
- counter-panel-flush-001: **ready** — Lock In quota counter sits flush on the cylinder instead of floating outside it

## Recently completed queue entries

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
- menu-pointer-001: Menus highlight the button under the cursor and take one click: in-level menu, Options page
  Accepted: 2026-11-29T09:06:16.251022+00:00
  Verification evidence: `build/agent-runs/20261129T085506-65272-d5deb472/verification.log`
  Verification evidence: `build\agent-runs\20261129T085506-65272-d5deb472\verification.log`
- hatch-rate-buttons-portrait-001: Spawner +/- rate buttons only in the portrait layout
  Accepted: 2026-11-29T16:08:47.793596+00:00
  Verification evidence: `build/agent-runs/20261129T155836-60748-52edadc1/verification.log`
  Verification evidence: `build\agent-runs\20261129T155836-60748-52edadc1\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-0698212d546a4b04baf69ed47df1e4b7/result.json`
- Status: **blocked**
- Duration: 0h 12m 50s
- Completed in this invocation: hatch-rate-buttons-portrait-001
- Reason: No authorized production task is ready. Playtest 31 H1 and H2 were addressed by menu-pointer-001, and H3 was addressed by hatch-rate-buttons-portrait-001. The current level loop uses the same portrait condition for drawing and hit-testing the hatch buttons. The next playable-v1 dependency is a human playtest of E17_KF_1 through the ordinary map route. Playtest 30 recorded four retries and one return to the map, with a best result of 1/45 and no reproducible gameplay defect identified. A win foll

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
