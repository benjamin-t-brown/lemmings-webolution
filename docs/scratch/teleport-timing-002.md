# Teleport timing on Under and Up.

Playtest 32 K4 reports that the exit should mirror the entry on Under and Up. (node 44, `M17_MT_1`). The prior clone held the actor out of sight for 3.2 s, then grew its placement throughout the exit cartwheel. In hardware OpenGL the actor appeared full size as soon as it was submitted. The shader rebuilt the sprite rectangle from the atlas frame and received the default scale of 1, even when the prepared placement was only two pixels wide. [Playtest 32 K4](../playtest/2026-12-12-playtest-32.md#follow-up) · [OpenGL diagnostic before passing the scale](../../build/teleport-timing-002/gl-unscaled-diagnostic.png)

## Capture and clone timing

The user-supplied `lemmings-portal.gif` contains 195 frames over 12.92 s. The registered Python could not import Pillow, so I summed the GIF block delays directly and used the Windows GIF decoder for the crops. Frame indices start at zero. Relative times use frame 17, the first visible contact, as zero. The GIF's original-game provenance is assumed. [GIF](../../build/lead/pt32-portal/lemmings-portal.gif) · [Frame delays](../../build/teleport-timing-002/capture-frames.csv) · [Entry crops](../../build/teleport-timing-002/capture-entry.png) · [Exit crops](../../build/teleport-timing-002/capture-exit.png)

| Phase | GIF frame start and time since contact | Clone time since contact |
| --- | --- | --- |
| Entry tunnel and spin | Frame 16 at 1.04 s is still walking. Frame 17 at 1.12 s opens the tunnel and starts spinning. | 0.0–0.9 s |
| Pull and shrink | Frames 31–32 at 2.04–2.12 s show the start of inward travel, around +0.9–1.0 s. Frame 43 at 2.84 s is the first clearly hidden sample, +1.72 s. | 0.9–1.8 s |
| Limbo | Frame 43 through the opening at frame 91, 2.84–6.04 s. The actor is hidden for 3.20 s before the exit tunnel opens. The entry tunnel is dark by frame 46 at 3.04 s. | 1.8–4.8 s, a 3.0 s wait |
| Empty exit tunnel | Frame 90 at 5.96 s is dark. Frame 91 at 6.04 s is lit and empty, +4.92 s. | 4.8 s |
| Grow and spin out | First tiny sprite at frame 96, 6.36 s (+5.24 s). Near full size by frames 114–116 at 7.56–7.68 s (+6.44–6.56 s), followed by a short full-size spin. | Growth from 5.2 s, first nonzero submitted sample at 5.3 s, full size at 6.4 s |
| Walk | Frame 121 at 8.00 s (+6.88 s) is clearly walking. | 6.8 s |

In the clone, actor 0 enters at level time 8.6 s, disappears at 10.4 s, and walks at 15.4 s. The exit opens at 13.4 s and the tiny actor is discernible in the 14.0 s OpenGL frame. Actor 1 enters the same pad at 10.6 s while actor 0 is in limbo. Its exit phase starts at 15.4 s and it walks at 17.4 s. The probe used normal hatch releases and fixed cameras on the same timeline. [Combined frames](../../build/teleport-timing-002/clone-portal-sequence.png) · [Entry sequence](../../build/teleport-timing-002/frames/entry/sequence.csv) · [Exit sequence](../../build/teleport-timing-002/frames/exit/sequence.csv) · [Entry run](../../build/teleport-timing-002/probe-entry.log) · [Exit run](../../build/teleport-timing-002/probe-exit.log)

## Production paths and evidence

- `World::stepTeleporting` opens the partner at relocation after `teleportWaitTicks` rounds the authored wait up to a 5 Hz boundary. The four installed pads on this level store 3.0 s. The world latches partner contact at relocation and releases the actor into its incoming facing when `World::step` finishes `TeleportArrival`. Each actor keeps its own visit state. [World](../../src/sim/World.cpp) · [Installed wait evidence](../../build/teleport-timing-001/probe-dep-final.log)
- `LemmingMotionTracker::positionOf` grows and advances the actor from the partner, then holds full scale while restoring its walking height and lane. `LemmingAnimTracker::poseOf` samples the exit cartwheel in reverse. `injectedWalkersFromWorld` hides the actor during limbo and the empty tunnel while retaining its slot. `prepareInjectedWalker` applies the same scale to the rectangle and the OpenGL instance, and the vertex shader scales the body around its centre. [Motion](../../src/app/LemmingMotion.cpp) · [Animation](../../src/app/LemmingAnim.cpp) · [Actor preparation](../../src/app/TubeScene.cpp) · [Shader](../../src/app/HardwareSceneShaders.h)
- The gadget observer calls `BackdropScene::triggerGadget` at contact and at partner opening. It plays the authored sample at each of those events so an arrival cue accompanies the first visible exit effect. The tunnel stays open through its phase plus a provisional 0.2 s tail. An overlapping visit extends the active tunnel on that side. The GIF supplies visual timing only. [Gadget observer](../../src/app/main.cpp) · [Tunnel animation](../../src/app/BackdropScene.cpp)

Ghidra 12.1.4 inspected the registered x86 `Lemmings Revolution.exe`, SHA-256 `32675bdb49866e76502713251fdfd2b09078c2481c72ca22ff68ebf4b3737a2f`. The instructions in `0x434B0F` confirm the per-visit wait subtraction at `0x4350BB`, partner registration and occupancy increment at `0x4350E1–0x435149`, and the arrival cartwheel and FX branches starting at `0x43528C` and `0x4352E0`. Retained evidence identifies four nominal 1.92 s forward wraps on each side in the shipped code. The 5 Hz timings, reverse exit sampling, depth easing and tunnel tail implement the requested mirror and are provisional clone choices. The authored wait drives each installed pad. The capture does not establish a distance law. The REA session closed without a snapshot. [Ghidra evidence](../../build/teleport-timing-002/static-rea.json) · [Retained clock and phase evidence](teleport-timing-001.md)

## Checks

- `smoke_tests` and `webolution` built. All 95 smoke-labelled CTests passed, including the 102-level sweep. The installed teleport sweep measured zero immediate re-entries on Lock In (`M16_MG_1`) and Under and Up. The four directed Lock In visits and eight directed Under and Up visits all left their partner without bouncing. [Build log](../../build/teleport-timing-002/smoke-target-final-build.log) · [CTest log](../../build/teleport-timing-002/ctest-smoke.log) · [Natural visits](../../build/teleport-timing-002/visits.csv) · [Directed visits](../../build/teleport-timing-002/directed.csv)
- The 30 promoted replay headers had zero overlap with the 18 installed linked-pad levels, so no replay qualified for execution. The frame probe ran with SDL dummy audio and private LocalAppData. Its executable and object files were removed. [Replay inventory](../../build/teleport-timing-002/replays.tsv) · [Frame probe source](../../build/teleport-timing-002/frames.cpp)

**Handoff** `teleport-timing-002` is ready for independent review (`needs_review`).  
**Next action** The supervisor smoke profile, including recovery, is pending. Human playtest acceptance follows.

**What to check** On Under and Up. (node 44), let two lemmings enter the first pad. Watch the first spin and shrink away, then turn the camera to the linked lower pad. Expect the second lemming to enter during the first one's wait, and the lower tunnel to light before each lemming grows into a cartwheel and walks on in order without bouncing back.
