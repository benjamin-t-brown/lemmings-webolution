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
- gl-perf-003: **ready** — OpenGL performance: resident scene pass 1, Primary stage and tube on the GPU
- gl-perf-004: **ready** — OpenGL performance: resident scene pass 2, remaining stages and animated scenery on the GPU
- gl-perf-005: **ready** — OpenGL performance: resident scene pass 3, layout sizing, queries, HUD and final limits
- menu-logo-001: **ready** — Menu logo reads WEBOLUTION instead of REVOLUTION in the same lettering
- portrait-map-results-001: **ready** — Phone portrait: level-select map with enlarged node touch targets, and portrait results screen
- gl-web-001: **ready** — OpenGL web: the finished GL renderer on WebGL2, with the parked presenter of gl-presenter-web-001
- readme-shots-001: **ready** — Refresh the README screenshots after the logo, GL and portrait work

## Recently completed queue entries

- gl-effects-001: OpenGL phase 6: explosion marks, drowning, debris and particles on GL
  Accepted: 2026-11-24T22:34:16.462364+00:00
  Verification evidence: `build/agent-runs/20261124T220128-9332-97a88ddf/verification.log`
  Verification evidence: `build\agent-runs\20261124T220128-9332-97a88ddf\verification.log`
- gl-2d-play-001: OpenGL phase 7: 2D compositor and ordinary play on the GL renderer
  Accepted: 2026-11-24T23:13:50.148535+00:00
  Verification evidence: `build/agent-runs/20261124T223416-9332-0e6f18d1/verification.log`
  Verification evidence: `build\agent-runs\20261124T223416-9332-0e6f18d1\verification.log`
- rate-button-fixture-001: frontendentry reference frame draws the spawner rate buttons that live play now shows
  Accepted: 2026-11-28T06:00:52.888656+00:00
  Verification evidence: `build/agent-runs/20261128T055045-61928-3f2c0afc/verification.log`
  Verification evidence: `build\agent-runs\20261128T055045-61928-3f2c0afc\verification.log`
- gl-default-001: OpenGL default: GL first on native, software only as a last-resort fallback
  Accepted: 2026-11-28T06:48:22.026068+00:00
  Verification evidence: `build/agent-runs/20261128T064213-25872-e0f596d7/verification.log`
  Verification evidence: `build\agent-runs\20261128T064213-25872-e0f596d7\verification.log`
- gl-perf-002: OpenGL performance: ordinary GL play on normal GPU drawing, exact path as comparison mode
  Accepted: 2026-11-28T08:07:28.315791+00:00
  Verification evidence: `build/agent-runs/20261128T074803-58536-fbe24e49/verification.log`
  Verification evidence: `build\agent-runs\20261128T074803-58536-fbe24e49\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-f8592b8d4b124d8ba0465132c3b39eb3/result.json`
- Status: **cancelled**
- Duration: 1h 18m 23s
- Completed in this invocation: none
- Reason: Worker cancelled

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
