# Public export scan for the teleport timing comment

The public export rejected `src/sim/World.h:710: development-history text 'Playtest'`. The comment cited entry 32 K4 for Under and Up. (`M17_MT_1`, node 44), which reported that the exit cartwheel should mirror entry. The new wording credits the recorded teleporter sequence and keeps the nominal 1.92 s timing and the clone's 5 Hz phase timings. The earlier timing report records that the supplied GIF's original-game provenance was assumed. [Playtest ledger](../playtest/2026-12-12-playtest-32.md#follow-up) · [Timing evidence](teleport-timing-002.md) · [Saved HEAD header](../../build/export-scan-teleport-comment-001/git-show-HEAD-World.h.txt)

`World::step` dispatches departure to `World::stepTeleporting`, which reads `teleportPullTicks` and the pad wait. `World::step` then uses `teleportArrivalTicks` to end arrival. The source diff contains two comment lines above those constants. [World.cpp](../../src/sim/World.cpp#L1219) · [Departure logic](../../src/sim/World.cpp#L451) · [Source diff](../../build/export-scan-teleport-comment-001/World.h.diff)

`python scripts/export_main.py` exited 0 and reported `Export scan passed (264 files).` The full export had zero hits. `git diff --check` passed and `World.h` has LF line endings. The edit has no affected replay routes. Smoke build and tests are pending the supervisor gate. [Export log](../../build/export-scan-teleport-comment-001/export-main.log)

**Handoff** `needs_review` for `export-scan-teleport-comment-001`.  
Review the comment diff and export log, then check the supervisor smoke result.

**What to check** On Under and Up. (`M17_MT_1`), send a lemming through a linked teleporter. Expect the usual entry cartwheel and exit sequence with the empty tunnel opening before the lemming appears.
