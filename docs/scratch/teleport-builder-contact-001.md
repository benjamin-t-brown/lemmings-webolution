# Teleporter capture during skills

Status **needs_review**. Playtest 33 L3 reports
that a Builder could build through the teleporter on Under and Up. (`M17_MT_1`, node 44).
The clone's `World::step` called `teleportAt` only for Walkers, so Builder strokes
could enter and cross the pad without evaluating contact. [Playtest 33](../playtest/2026-12-13-playtest-33.md)

## Static evidence

Ghidra inspected the registered x86 `Lemmings Revolution/Lemmings Revolution.exe`,
SHA-256 `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`.
The static session closed without snapshot arguments. [REA instructions, pseudocode and xrefs](../../build/teleport-builder-contact-001/static-rea.json)

| Instructions | Finding |
| --- | --- |
| `0x434474`, `0x4B1264` | The constructor installs vtable `0x4B1250`, whose `+0x14` slot points to the pad update at `0x434B0F`. |
| `0x435485–0x43550D` | Iterates the lemming list at `0x4C88D0` (hatch insertion at `0x425CDC–0x425CE1`). It passes actor `+8` to `0x430BA1` at `0x4354CB`, then skips an ID already registered at pad `+0x248`. There is no primary-state filter on intake. `0x430BA1` compares three doubles with inclusive min/max faces. |
| `0x435638`, `0x435675`, `0x4356A6` | The animated path calls `0x42E725` to leave and destroy the previous primary state (`+0x340`), constructs type `0x28`, then attaches it via `0x42E696`. Blocker type `3` (`0x40DFCB`) has a leave callback at `0x40E0DF` that clears its terrain field. |
| `0x434C64–0x434C8D` | The separate visit update drops visits for type `0x02` or `0x20`. `0x42ECC9` tests the primary state and the side-effect list. `0x41692B` identifies `0x20` as Flapper, represented by clone `Exploder`. The type `0x02` mapping remains unresolved. |
| `0x435467–0x435478`, `0x4350F9`, `0x43516D` | The first overlap call removes stale latch entries after leaving. The source registers the ID with its partner before copying the arrival pose. |

## Clone change and limits

`World::advanceElapsedMs` → `updateSegment` → `stepElapsed` → `World::step`
→ `teleportAt` now admits Walker, Builder, Shrugger, Basher, Miner, Digger,
Climber, Hoister, Faller, Floater, Bounce, AntiGrav and Blocker. `World::tick`
uses the same `step` path. Capture clears a Blocker's field, replaces the active
state and discards any pending movement budget. Laid bricks remain in the terrain.
`stepTeleporting` and the arrival state handle relocation and the existing pad latch.

The clone samples its projected, closed feet AABB before state movement at 5 Hz.
Terminal and transit precedence is provisional. Exploder and Teleporting skip
intake, while TeleportArrival, Drown, Splatter, Exited, Dead, nuke-owned states
and rat victims exit the update earlier. The shipped intake code does not resolve
the outcome of overlapping pads, hazards, or these special states in the same
update. This task exercised clone behavior and static analysis.

## Checks

- `smoke_tests` and `test_teleport_arrival` built with registered MinGW-w64 GCC.
  [Build log](../../build/teleport-builder-contact-001/build.log)
- Legacy `teleport_arrival` passed. The test assigns Builder one cell short of the
  pad and checks one departure, one arrival and a resumed walk without another
  brick or partner recapture. Starting five cells short clears the pad while still
  building. The Blocker case checks terrain-field cleanup.
  [CTest log](../../build/teleport-builder-contact-001/teleport-arrival.log)
- All 95 smoke-labelled main CTests passed, including the 102-level sweep and
  `teleportsoftlock_sweep`. The supervisor's separate main and recovery gate is pending.
  [Main smoke log](../../build/teleport-builder-contact-001/main-smoke.log)
- The fresh installed census found pads in 18 of 102 levels. The headers of all
  30 promoted recordings identify levels with zero pads, so there were no affected
  recordings to run. [Pad census](../../build/teleport-builder-contact-001/teleporter-census.csv)
  · [Recording audit](../../build/teleport-builder-contact-001/promoted-replays.log)

Review the production diff, static evidence and Builder contact test.  
Supervisor runs the main and recovery smoke gate.

For the next playtest on Under and Up., assign Builder late enough for its feet to enter
the teleporter and verify that it arrives at the partner and walks out. Assign
Builder earlier so its feet stay above the pad and verify that the stairs continue.
