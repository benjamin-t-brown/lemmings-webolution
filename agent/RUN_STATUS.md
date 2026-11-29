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
- hatch-rate-buttons-portrait-001: **ready** — Spawner +/- rate buttons only in the portrait layout

## Recently completed queue entries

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
- menu-pointer-001: Menus highlight the button under the cursor and take one click: in-level menu, Options page
  Accepted: 2026-11-29T09:06:16.251022+00:00
  Verification evidence: `build/agent-runs/20261129T085506-65272-d5deb472/verification.log`
  Verification evidence: `build\agent-runs\20261129T085506-65272-d5deb472\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-0f51ce1bd50c4c2ab4beb16da4e51dd9/result.json`
- Status: **blocked**
- Duration: 0h 34m 53s
- Completed in this invocation: menu-pointer-001
- Reason: No documented, unparked defect supports a new production task. The accepted menu-pointer-001 fix covers Playtest 31 H1 and H2 on Just Climb. Live browser confirmation is still pending. The level table records 39 of 102 human wins, and the recorded losses on How do we get up there! and Build 'em up ....then bring em down identify no new defect to fix. A reproducible failure on the current clone would unblock a scoped production task. For the parked Now You're Stalking seam, a frame or camera pose

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
