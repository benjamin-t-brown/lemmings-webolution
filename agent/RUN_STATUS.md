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
- acid-pool-start-001: **blocked** — Under and Up: the large central acid pool starts not filled (playtest 32 K2)
- export-scan-teleport-comment-001: **ready** — Reword the teleport timing comment in World.h so the main export scan passes

## Recently completed queue entries

- web-save-upload-001: Web start page: upload and download a saved game (1504-byte SavedGame.dat) before starting
  Accepted: 2026-12-12T07:07:12.619012+00:00
  Verification evidence: `build/agent-runs/20261212T065744-7180-ceed6c18/verification.log`
  Verification evidence: `build\agent-runs\20261212T065744-7180-ceed6c18\verification.log`
- teleport-timing-001: Teleport sequence: walk in, caught, sucked in, delay, reverse out of the partner (playtest 32 K1)
  Accepted: 2026-12-12T18:53:20.413885+00:00
  Verification evidence: `build/agent-runs/20261212T183220-50324-1e6c442f/verification.log`
  Verification evidence: `build\agent-runs\20261212T183220-50324-1e6c442f\verification.log`
- gate-push-hitbox-001: Lemmings passing the 2-lemming gate do not push the second lemming off the cylinder (playtest 32 K3)
  Accepted: 2026-12-12T19:24:41.701338+00:00
  Verification evidence: `build/agent-runs/20261212T191436-20852-93657868/verification.log`
  Verification evidence: `build\agent-runs\20261212T191436-20852-93657868\verification.log`
- teleport-timing-002: Teleport: spin in, about 3 s limbo, spin out of the partner the same way (playtest 32 K4)
  Accepted: 2026-12-12T20:07:48.175267+00:00
  Verification evidence: `build/agent-runs/20261212T195246-44664-f78db15e/verification.log`
  Verification evidence: `build\agent-runs\20261212T195246-44664-f78db15e\verification.log`
- teleport-facing-001: A lemming keeps its facing when it hits a teleporter (playtest 32 K5)
  Accepted: 2026-12-12T20:23:58.102770+00:00
  Verification evidence: `build/agent-runs/20261212T200951-49648-859a13ed/verification.log`
  Verification evidence: `build\agent-runs\20261212T200951-49648-859a13ed\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-47b1c7f65d6e4a71a3e84932a58ec46a/result.json`
- Status: **milestone_reached**
- Duration: 0h 14m 06s
- Completed in this invocation: teleport-facing-001
- Reason: Accepted teleport-facing-001; stopped at the requested review boundary

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
