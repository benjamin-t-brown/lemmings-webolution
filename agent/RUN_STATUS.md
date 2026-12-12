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
- gate-push-hitbox-001: **ready** — Lemmings passing the 2-lemming gate do not push the second lemming off the cylinder (playtest 32 K3)

## Recently completed queue entries

- web-download-ui-001: Web setup page: Basher faces right, centered layout, download shows only a progress bar
  Accepted: 2026-12-12T05:43:42.516299+00:00
  Verification evidence: `build/agent-runs/20261212T054135-33176-c323665d/verification.log`
  Verification evidence: `build\agent-runs\20261212T054135-33176-c323665d\verification.log`
- web-persist-storage-001: Web start page: request persistent storage on a click and offer a button when it was refused
  Accepted: 2026-12-12T05:47:26.820080+00:00
  Verification evidence: `build/agent-runs/20261212T054342-33176-9f4d54c1/verification.log`
  Verification evidence: `build\agent-runs\20261212T054342-33176-9f4d54c1\verification.log`
- web-persist-link-001: Web start page: storage notice offers a 'Grant Permissions: Persistent Data' link and names saves
  Accepted: 2026-12-12T06:43:04.153966+00:00
  Verification evidence: `build/agent-runs/20261212T063938-45048-dc4de967/verification.log`
  Verification evidence: `build\agent-runs\20261212T063938-45048-dc4de967\verification.log`
- web-save-upload-001: Web start page: upload and download a saved game (1504-byte SavedGame.dat) before starting
  Accepted: 2026-12-12T07:07:12.619012+00:00
  Verification evidence: `build/agent-runs/20261212T065744-7180-ceed6c18/verification.log`
  Verification evidence: `build\agent-runs\20261212T065744-7180-ceed6c18\verification.log`
- teleport-timing-001: Teleport sequence: walk in, caught, sucked in, delay, reverse out of the partner (playtest 32 K1)
  Accepted: 2026-12-12T18:53:20.413885+00:00
  Verification evidence: `build/agent-runs/20261212T183220-50324-1e6c442f/verification.log`
  Verification evidence: `build\agent-runs\20261212T183220-50324-1e6c442f\verification.log`

## Latest loop

- Result: `build/agent-runs/loop-523ad2baaf244045ab0358b5214c5e83/result.json`
- Status: **blocked**
- Duration: 0h 41m 18s
- Completed in this invocation: teleport-timing-001
- Reason: The revision fixes what the last review asked for. It removes the per-level M17_MT_1/ID 13..32 override (the only M17_MT_1 hits in src/ are now test files). It traces how the pool drains during play: placed rat 39 reaches pad 0 at about 4.06 s, all 20 sections get type-5 drain requests, and the pool falls at 0.5 per second until it is dry at about 22 s. The report says plainly that the installed data and the shipped reader at 0x42AEF6..0x42AF83 start this pool full, and it asks the lead for a de

## Documentation handoff

At each accepted milestone or priority change, reconcile IMPLEMENTATION_PLAN.md and
docs/STATUS.md with the accepted review and its verification log. Keep detailed
per-run reports historical; append corrections rather than replacing their evidence.
A generated ledger does not update narrative conclusions or historical fidelity gates.
