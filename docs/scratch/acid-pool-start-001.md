# acid-pool-start-001

**Status `needs_review`.** Playtest 32 K2 on Under and Up. (`M17_MT_1`, node 44) reported that the central pool should start dry. The installed data and shipped reader start it full. The placed rat trips the upper pressure pad in the clone, which empties the pool about 22 seconds into play. The revision removes the level-specific startup override and restores the fluid-pixel assertion. [Playtest 32](../playtest/2026-12-12-playtest-32.md)

## Installed data and static evidence

The registered x86 `Lemmings Revolution.exe` SHA-256 is `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`. Ghidra 12.1.4 pseudocode was checked against the instructions. The static session closed without a snapshot. [Receiver reader](../../build/acid-pool-start-001/static-trace.json) · [Pad scan, latch and receiver update](../../build/acid-pool-start-001/revision-static.json)

- Reader `0x42ACAC` stores the request in object `+0x18C` at `0x42AE5D`. The receiver payload stores kind at request-relative `+0x04`, the high endpoint at `+0x28`, an initial serialized height at `+0x30`, and the low endpoint at `+0x38`. Instructions `0x42AEF6..0x42AF1D` select low when request equals 1. The other branch at `0x42AF65..0x42AF83` loads high. Both branches overwrite the serialized height that was read at `0x42AED6`.
- Pool IDs 13–32 are kind 1, covering columns `[48,208)` at original Y 42–51. All store request 0, high 9, serialized 9, and low 0. Pad 0 stores latch 0 and bounds `[125,127] × [80,86] × [0,1]`, with one type-5 message per section. The tagged lists contain no type-4 raise request to those IDs. Receiver 31 carries `pipe_drainage.a3d`. [Installed records](../../build/acid-pool-start-001/records.txt) · [Pad bounds](../../build/pressure-pad-drain-001/census.txt)
- The hatch record projects to (9,66), facing right. The pad starts 14 vertical units above it, on a separate walkway. Rat 39 starts at (105,80,0.5), facing right, with continuous support at Y 79 along the approach. Shipped instructions `0x44498C..0x4449A3` insert placed rats into the common actor list. The pad scan at `0x431A59` checks that list with the actor point from `0x42F22E` and the closed XYZ bounds at `0x430BA1`, with no species filter. This supports the rat as the authored early trigger. Original contact time remains unobserved. [Rat registration](../../build/rat-drown-001/static/crosscheck.md) · [Installed placement and terrain](../../build/acid-pool-start-001/revision-check.log)
- `0x431984..0x4319A7` latches the pad and sends the list. The type-5 handler writes request 1 at `0x42C8EA`. The step at `0x42B42F..0x42B44E` subtracts elapsed seconds times the kind-1 rate, 0.5 at `0x4BF740`, giving 18 seconds from height 9 to 0 plus the settling update. This mechanism explains a pool seen empty later in play. The original level loader still selects the full endpoint.

## Production path and checks

`loadRetailLevelReport → linkLevelGates → FluidGate::initialise → World` now uses the serialized request directly on node 44 again. The existing `World::updateSegment → stepRats → stepGadgetContacts → dispatchLeverMessages → FluidGate::step` path already drains all sections from the rat's contact. `main.cpp` passes live height to `BackdropScene`. `World::groundAt` and `World::attachFluidHazard` use the same height. No pad, fluid rate or timing change was needed. [RetailLevel.cpp](../../src/sim/RetailLevel.cpp) · [World.cpp](../../src/sim/World.cpp)

- In a passive World check at 20 ms per update, the first lemming reached Y 53 at 2.70 s, outside the pool footprint at x=9. At 4.06 s the rat reached (125,80), the pad delivered all 20 requests, and height fell to 8.99 that update. All 20 settled at zero at 22.08 s. The first lemming teleported from (27,52) to (36,13). No rescue actor reached the pad or entered the pool footprint near its surface during 60 s without input. Direct contacts at Y 47 caused 20/20 drown states with the loaded full pool and 20/20 fall states after drainage. [World check and census](../../build/acid-pool-start-001/revision-check.log)
- The production clone shows the full yellow ring in the startup frame with simulation enabled and exposes the walkway after an untouched 3,800-frame run. Both views use yaw 128 and the private task save environment. [Startup frame](../../build/acid-pool-start-001/revision-initial-world-yaw-128.png) · [Drained frame](../../build/acid-pool-start-001/revision-drained-yaw-128.png)
- The registered UCRT64 `smoke_tests` target built. The focused smoke-labelled `retaillevel`, `levergates` and `backdropscene` checks passed 3/3. The previous revision's full run passed 95 main and 84 recovery checks. The full supervisor smoke gate for this revision is pending. [Build](../../build/acid-pool-start-001/revision-smoke-build.log) · [Focused CTest](../../build/acid-pool-start-001/revision-focused-smoke.log) · [Previous supervisor run](../../build/agent-runs/20261212T185320-50324-4326c6dd/verification.log)

## Installed receiver heights

The production-loader census checked all 102 installed levels. These 77 levels contain 520 receivers. Each cell gives height × section count. Before is the incoming worker version, including its rejected override. After is this revision. Every revised height matches its authored endpoint. [Per-receiver census](../../build/acid-pool-start-001/revision-check.log)

| Installed level | Before | After |
| --- | --- | --- |
| `E06_KF_1` | 15.5 × 4 | 15.5 × 4 |
| `E10_KF_2` | 7.5 × 4 | 7.5 × 4 |
| `E11_KF_1` | 15.5 × 6 | 15.5 × 6 |
| `E14_KF_1` | 7.5 × 2, 11 × 2, 11.5 × 3 | 7.5 × 2, 11 × 2, 11.5 × 3 |
| `E16_KF_1` | 19.5 × 4 | 19.5 × 4 |
| `E18_KF_2` | 10.5 × 11 | 10.5 × 11 |
| `E19_KF_2` | 7.5 × 5, 11.5 × 1 | 7.5 × 5, 11.5 × 1 |
| `E20_MG_1` | 11.5 × 11 | 11.5 × 11 |
| `E22_KF_1` | 9.5 × 5 | 9.5 × 5 |
| `E23_JC_1` | 19 × 25 | 19 × 25 |
| `E25_JC_1` | 19 × 6 | 19 × 6 |
| `H01_KF_1` | 7.5 × 5 | 7.5 × 5 |
| `H02_JC_1` | 19.75 × 5 | 19.75 × 5 |
| `H05_KF_1` | 11.5 × 4 | 11.5 × 4 |
| `H06_MT_1` | 9.5 × 4 | 9.5 × 4 |
| `H08_MT_1` | 9.5 × 2 | 9.5 × 2 |
| `H09_KF_1` | 14.5 × 4 | 14.5 × 4 |
| `H10_MT_1` | 0 × 3 | 0 × 3 |
| `H13_MT_1` | 15.5 × 3 | 15.5 × 3 |
| `H15_MT_1` | 0 × 4 | 0 × 4 |
| `H16_MT_1` | 0 × 2, 14.5 × 2 | 0 × 2, 14.5 × 2 |
| `H17_MG_1` | 15 × 2 | 15 × 2 |
| `H18_MG_1` | 11.5 × 3 | 11.5 × 3 |
| `H22_MT_1` | 19.5 × 4 | 19.5 × 4 |
| `H23_MG_1` | 19.5 × 3, 19.75 × 3 | 19.5 × 3, 19.75 × 3 |
| `H24_KF_1` | 7.5 × 3, 9.75 × 2 | 7.5 × 3, 9.75 × 2 |
| `M01_KF_1` | 6.5 × 7 | 6.5 × 7 |
| `M02_JC` | 9.5 × 2 | 9.5 × 2 |
| `M02_MG_1` | 11.5 × 4 | 11.5 × 4 |
| `M03_MG_1` | 7.5 × 6, 9.5 × 7, 19.5 × 5 | 7.5 × 6, 9.5 × 7, 19.5 × 5 |
| `M03_MT_1` | 12.5 × 5 | 12.5 × 5 |
| `M06_KF_1` | 5.5 × 4 | 5.5 × 4 |
| `M07_MG_1` | 6.5 × 6 | 6.5 × 6 |
| `M08_MG_1` | 4.75 × 3 | 4.75 × 3 |
| `M11_KF_1` | 19.5 × 3 | 19.5 × 3 |
| `M12_MT_1` | 4 × 3 | 4 × 3 |
| `M16_MG_1` | 19 × 6 | 19 × 6 |
| `M17_MT_1` | 0 × 20 | 9 × 20 |
| `M18_MT_1` | 7 × 7, 19 × 2 | 7 × 7, 19 × 2 |
| `M19_MT_1` | 16 × 3 | 16 × 3 |
| `M20_MT_1` | 15.75 × 4, 42 × 6 | 15.75 × 4, 42 × 6 |
| `M21_KF_1` | 7 × 2 | 7 × 2 |
| `MM_ALL_8_001` | 25.75 × 1 | 25.75 × 1 |
| `MM_ALL_8_002` | 13.5 × 1, 23.5 × 1, 29.5 × 1 | 13.5 × 1, 23.5 × 1, 29.5 × 1 |
| `MM_ALL_8_003` | 14.5 × 3 | 14.5 × 3 |
| `MM_BASH_DIG_001_A` | 59.5 × 6 | 59.5 × 6 |
| `MM_BASH_MINE_WLR1` | 11.5 × 12 | 11.5 × 12 |
| `MM_BLOCK_001_A` | 14.5 × 8 | 14.5 × 8 |
| `MM_BLOCK_BOMB_A` | 11.5 × 12 | 11.5 × 12 |
| `MM_BLOCK_BUILD_BASH` | 10.5 × 5 | 10.5 × 5 |
| `MM_BUILD_BLOCK_A` | 24.5 × 17 | 24.5 × 17 |
| `MM_E1_3_SKILLS` | 14.5 × 4 | 14.5 × 4 |
| `MM_E1_5_SKILLS` | 14.5 × 4, 19.75 × 4 | 14.5 × 4, 19.75 × 4 |
| `MM_E4_4_SKILLS` | 9.5 × 6, 11.5 × 2 | 9.5 × 6, 11.5 × 2 |
| `MM_FLOAT` | 19.5 × 4 | 19.5 × 4 |
| `MM_H_003` | 11.5 × 10, 31.5 × 2 | 11.5 × 10, 31.5 × 2 |
| `MM_MINE` | 29.5 × 7 | 29.5 × 7 |
| `MM_TELE_003` | 28.75 × 5 | 28.75 × 5 |
| `MM_W_012` | 0 × 16, 22.5 × 3 | 0 × 16, 22.5 × 3 |
| `SHOW_KF3` | 5.5 × 3, 6.5 × 2, 9.5 × 5 | 5.5 × 3, 6.5 × 2, 9.5 × 5 |
| `SHOW_MT3` | 10.5 × 5, 11.5 × 3 | 10.5 × 5, 11.5 × 3 |
| `VH01_JC1` | 19.5 × 2 | 19.5 × 2 |
| `VH04_JC1` | 9.5 × 2 | 9.5 × 2 |
| `VH05_JC1` | 13.5 × 2, 19.5 × 2, 25.5 × 6 | 13.5 × 2, 19.5 × 2, 25.5 × 6 |
| `VH06_MT` | 7.5 × 20 | 7.5 × 20 |
| `VH07_MT` | 9.5 × 4 | 9.5 × 4 |
| `VH09_MT` | 0 × 8 | 0 × 8 |
| `VH11_MT` | 0 × 5 | 0 × 5 |
| `VH12_KF1` | 4.5 × 4, 4.75 × 3, 7.75 × 4, 11.5 × 3, 14.75 × 1 | 4.5 × 4, 4.75 × 3, 7.75 × 4, 11.5 × 3, 14.75 × 1 |
| `VH13_MT` | 0 × 5 | 0 × 5 |
| `VH15_KF_1` | 9.5 × 2 | 9.5 × 2 |
| `VH16_MT` | 27.5 × 6 | 27.5 × 6 |
| `VH18_JC` | 5.5 × 2, 9.5 × 2, 13.5 × 4 | 5.5 × 2, 9.5 × 2, 13.5 × 4 |
| `VH19_JC` | 9.5 × 16 | 9.5 × 16 |
| `VH21_JC` | 0 × 3 | 0 × 3 |
| `VH22_JC` | 13.5 × 2, 19.5 × 6 | 13.5 × 2, 19.5 × 6 |
| `VH22_KF1` | 8.5 × 2 | 8.5 × 2 |

## Promoted human replays

Under and Up has no promoted recording. The prior worker ran the 22 promoted recordings listed below through the public `webolution --game-dir "Lemmings Revolution" --replay <file>` path. All finished with `won=1` and `completed=1`. The revision changes only node 44 behavior, so those results are retained from the earlier run. [Exact recordings and results](../../build/acid-pool-start-001/replays.json)

| Level | Saved / required | Result |
| --- | ---: | --- |
| `E06_KF_1` | 6/5 | PASS |
| `E11_KF_1` | 43/40 | PASS |
| `E16_KF_1` | 46/45 | PASS |
| `E19_KF_2` | 24/20 | PASS |
| `E20_MG_1` | 7/5 | PASS |
| `E22_KF_1` | 49/49 | PASS |
| `M02_MG_1` | 20/20 | PASS |
| `M03_MG_1` | 100/99 | PASS |
| `M06_KF_1` | 91/50 | PASS |
| `M08_MG_1` | 99/98 | PASS |
| `MM_ALL_8_001` | 46/40 | PASS |
| `MM_ALL_8_002` | 19/10 | PASS |
| `MM_ALL_8_003` | 21/20 | PASS |
| `MM_BASH_DIG_001_A` | 20/10 | PASS |
| `MM_BASH_MINE_WLR1` | 20/10 | PASS |
| `MM_BLOCK_001_A` | 24/15 | PASS |
| `MM_BLOCK_BOMB_A` | 12/10 | PASS |
| `MM_BUILD_BLOCK_A` | 15/10 | PASS |
| `MM_E1_3_SKILLS` | 10/5 | PASS |
| `MM_FLOAT` | 10/1 | PASS |
| `MM_MINE` | 20/10 | PASS |
| `MM_W_012` | 16/10 | PASS |

Handoff. The authored full start and rat-triggered drain are ready for review. A dry first frame remains unmet.  
Next. Run supervisor smoke and ask the lead whether the automatic early drain resolves K2 or the milestone requires a dry first frame despite the authored data.

**What to check**. Start Under and Up. (node 44), rotate to the middle ring and leave the game running without assigning skills. The pool should open full, lower after the upper rat crosses the red pad, and be dry around 22 seconds of level time. An ordinary lemming entering the drained footprint should fall without drowning there.
