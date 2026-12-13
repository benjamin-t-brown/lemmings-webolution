# Playtest 33 L2 · Under and Up.

**Needs review.** The installed level is node 44, `COMPILED\M17_MT_1.LVL`. Its
type-0 pad 0 starts armed near column 126, row 80. The model at `0x17A3B3` has
four `face2*cut` beam nodes and eight `face4*cut` glow nodes. The opaque housing
is `cube4` at `0x17A5F6`. [Playtest entry](../playtest/2026-12-13-playtest-33.md)
· [Installed model census](../../build/laser-switch-blend-001/census.tsv)

## Cause and fix

`World::stepGadgetContacts` latches the pad to state 1 on actor contact.
`runApplicationLeg::prepareScene` supplies that state to
`BackdropScene::setPressurePadStates`. Previously the presentation restarted
the clip and waited one cycle before pruning the beam subtrees. The software
path continued drawing them during that interval. Pruning then shortened the
resident pose list, so `HardwareLevelScene::syncResidentNodes` rejected the
size mismatch and GL kept the last uploaded red pose. The resident stage
also packed the first sampled UVs into its mesh, so later UV scroll reached
software only.

Static Ghidra 12.1.4 evidence on the registered x86 EXE, SHA-256
`32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`, matched
the retained pad and mesh traces. The reader at `0x431B30` collects `cut` nodes.
On first activation, `0x431984–0x4319A7` latches and dispatches, then
`0x4319E5` clears each collected node's visibility byte. The draw gate at
`0x46C56B–0x46C573` bypasses that subtree. The finished-clip branch at
`0x431A1C–0x431A50` restarts the clip without setting visibility. The
static session closed without a snapshot. [Reader and draw entry](../../build/laser-switch-sheen-001/rea-static.json)
· [Activation](../../build/laser-switch-sheen-001/rea-activation.json)
· [Draw gate and clip loop](../../build/laser-switch-sheen-001/rea-visibility.json)

The presenter now marks the `cut` subtrees hidden on the first frame that
sees state 1. `BackdropScene::prepareStage` uses `buildSceneMeshSource` to
skip hidden geometry in software, and the hover bounds skip it too.
`prepareResidentStageMeshes` keeps the mesh and pose slots stable, including
when built while spent. `residentStageNodes` supplies visibility and material
UV offsets to the existing GL/WebGL pose upload. The same authored UV track
feeds the software path. The installed census has 45 instances of this
one-shot type-0 laser model across 23 levels. Repeatable levers, occupancy
sensors and other gadget types use separate bindings. The clone still
samples the latch at frame preparation. Exact original frame timing and
browser WebGL output remain unverified. [Pad state and clip](../../src/app/BackdropScene.cpp#L903)
· [Resident poses](../../src/app/BackdropScene.cpp#L1823)

## Checks

The clone framebuffer probe uses the installed level at yaw 144. After
frame 3 it places a live lemming in the pad's trigger volume and advances
the normal contact path. State 1 first appears in frame 4. GL retained 98
red pixels in the switch region at frame 22 before the change. Software
had already cleared them by then. After the change both paths animate
while armed and have zero red pixels from frame 4 through the later
samples, with the metal posts retained. [Pixel counts](../../build/laser-switch-sheen-001/frame-summary.txt)
· [Before GL run](../../build/laser-switch-sheen-001/before-gl.log)
· [Before software run](../../build/laser-switch-sheen-001/before-software.log)
· [After GL run](../../build/laser-switch-sheen-001/after-gl.log)
· [After software run](../../build/laser-switch-sheen-001/after-software.log)

| Renderer | Before, armed | Before, spent | After, armed | After, first spent frame |
| --- | --- | --- | --- | --- |
| Software | [02](../../build/laser-switch-sheen-001/before/software-144-02.png) | [04](../../build/laser-switch-sheen-001/before/software-144-04.png) | [02](../../build/laser-switch-sheen-001/after/software-144-02.png), [03](../../build/laser-switch-sheen-001/after/software-144-03.png) | [04](../../build/laser-switch-sheen-001/after/software-144-04.png) |
| Native GL | [02](../../build/laser-switch-sheen-001/before/gl-144-02.png) | [22](../../build/laser-switch-sheen-001/before/gl-144-22.png) | [02](../../build/laser-switch-sheen-001/after/gl-144-02.png), [03](../../build/laser-switch-sheen-001/after/gl-144-03.png) | [04](../../build/laser-switch-sheen-001/after/gl-144-04.png) |

- The resident probe kept all 14 gadget pose slots on Under and Up. and
  hid all 24 laser triangles. On Designed with love (`M11_KF_1`), latching
  one of the three switches hid exactly its 24 triangles. Rebuilding the
  buffers while spent preserved their layout, and supplying a fresh armed
  state restored visibility in both cases. [Resident probe](../../build/laser-switch-sheen-001/resident-after.log)
- The registered UCRT64 build of `smoke_tests` passed. All 11 focused
  smoke-labelled scene, level and gadget tests passed. The full supervisor
  smoke and recovery gate is pending. [Smoke build](../../build/laser-switch-sheen-001/smoke-target-build.log)
  · [Focused CTest run](../../build/laser-switch-sheen-001/focused-smoke.log)
- None of the 30 current promoted replay files covers any of the 23
  affected levels. Frame probes used task-local app data, and their
  executables and object files were removed. [Replay scope](../../build/laser-switch-sheen-001/replay-scope.txt)

Changed `BackdropScene.cpp/.h`, `SceneMeshSource.cpp/.h`, `SceneNode.h` and
this report.

Handoff — `needs_review`. Review the stable resident slots and sampled pad state.  
Next — Supervisor smoke and recovery, then the user playtest.

**What to check.** On Under and Up. (node 44), rotate to the upper tunnel
around column 126 and watch the red switch while armed. Send a lemming or
weasel through it. The animation should disappear immediately and both
metal posts should stay visible.
