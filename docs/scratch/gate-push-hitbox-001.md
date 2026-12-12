# gate-push-hitbox-001

**Needs review.** Playtest 32 K3, Under and Up. (`M17_MT_1`, node 44). The two-lemming gate is `CounterGate` id 12, mode 2. It starts open and paints X `[54,60)` and Y-up `[13,38)` when closed. The second walker triggered closure and was flagged at X 60, beyond the painted cells.

`World::updateSegment` advances the actors and gadget contacts, then calls `World::stepCounterGates`. The closing-contact check used an inclusive right edge and set `gateCrushed`. The next actor update called `World::consumeGateCrush`, which removed the actor and invoked the application's forced-death observer. That observer calls `TubeScene::emitForcedDeathFlight`, producing the apparent push off the cylinder. The checked actor was still a walker and the gate had yet to paint its collision cells. The trace showed no rat contact. The gate's own closing check set the flag without any walker contact, blocker turn, pad or occupancy check.

The fix uses the clone's half-open painted bounds on X for closing contact, including across the wrap seam. The bottom and top edge tests, quota counting, clearance delay, and gate animation stay as before. This is a **provisional clone-grid choice**. Retained static evidence for the registered reference (SHA-256 `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`) traces closing through `0x4270DC` and flag consumption at `0x42E340`. The earlier clone comment attributed a closed volume to `0x427654`. The mapping from that volume to the clone's integer feet positions was not established here. [Retained instruction notes](../../build/counter-gates-001/static/crosscheck.md)

## Clone World trace

No inputs, 20 ms updates, positions shown in Y-up grid coordinates. The trace begins with the gate open, observes two crossings and verifies closure. It does not exercise a later switch-driven reopen. [Before](../../build/gate-push-hitbox-001/observe.log) · [After](../../build/gate-push-hitbox-001/observe-fixed.log)

| Elapsed ms (update) | Before | After |
| --- | --- | --- |
| 15,960 (798) | Walker 1 enters at `(54,13)`, count 1 | Same |
| 17,940 (897) | Walker 2 enters at `(54,13)`, count 2 and close requested | Same |
| 19,140 (957) | Walker 2 reaches `(60,13)` | Same |
| 19,180 (959) | Progress 0.06, walker 2 flagged at `(60,13)` | Progress 0.06, walker 2 stays active |
| 19,200 (960) | Forced-death callback and removal at `(60,13)` | Walker 2 stays active |
| 19,340 (967) | Walker 2 already removed | Walker 2 advances to `(61,13)` |
| 19,500 (975) | Gate fully closed, count 2 | Same, then walker 2 reaches `(62,13)` at 19,540 ms |

The passive run still reaches two deaths by 60 seconds. With the fix the second walker dies downstream at `(93,27)` at 25,740 ms, following the first walker to that location.

## Checks

- Built `smoke_tests` and `test_counter_gates` with registered GCC. The legacy counter-gate test now checks an interior occupant and a right-edge occupant in the same close. It was built and reserved for milestone sign-off. Five smoke-labelled checks passed (`world`, `terrain`, `retaillevel`, `sharedtiming`, `levergates`). Full supervisor smoke and recovery are pending. [Build log](../../build/gate-push-hitbox-001/smoke-target-build.log) · [Focused smoke log](../../build/gate-push-hitbox-001/focused-smoke.log)
- `M08_MG_1-1795151326798381500-16.replay` passed at step 24,891 with 99/98 saved. [Replay log](../../build/gate-push-hitbox-001/M08_MG_1-1795151326798381500-16.replay.log)
- `MM_ALL_8_003-1795036800055905400-5.replay` (The Iron Curtain) diverged at step 15,214, clock 141,224 ms. It expected one death and observed zero. A scratch copy of the playback runner with additional logging located walker 2 at `(45,18)`, on the excluded right edge of gate 4 during closing contact. This is the same edge correction on a switch-only gate. The recording and production replay check were left intact for lead review. [Replay log](../../build/gate-push-hitbox-001/MM_ALL_8_003-1795036800055905400-5.replay.log) · [Replay World observation](../../build/gate-push-hitbox-001/observe-replay.log)
- No promoted recording exists for `M17_MT_1`. The two above are the promoted recordings on levels with counter-gate objects in the retained census. Runs used private app-data paths. Scratch executables were removed and diagnostic sources and logs were retained.

Handoff — Review `World::stepCounterGates`, the right-edge legacy assertion and the supervisor smoke result.  
Next — Review the intended Iron Curtain replay divergence and confirm K3 in the next human playtest.

**What to check** — On Under and Up. (node 44), let two walkers use the open quota gate. The counter reaches zero, the second walker stays on the cylinder and clears the right edge, and the gate closes behind it.
