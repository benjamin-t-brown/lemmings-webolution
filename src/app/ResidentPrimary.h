#pragma once

#include "app/SceneRaster.h"

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace webo::app {

struct ResidentPrimaryTriangle {
  struct Corner {
    std::array<double, 3> world;
    std::array<double, 2> uv;
    std::array<double, 4> tint;
  };
  std::array<Corner, 3> corners;
  const SceneRgbaImage* texture;
  SceneRasterOptions material;
  double projectionBias = 0;
  std::array<double, 4> facingPlane{};
  bool testFacing = false;
  // Index into the stage's animated nodes. The corners and the facing plane are
  // then node-local and the node matrix places them. -1 means world space.
  int node = -1;
  // A branch-0 billboard has a world-space origin and source-space corner
  // offsets. Its native Y projection uses the opposite vertical corner.
  struct Billboard {
    std::array<double, 3> halfExtents;
    std::array<int, 3> slots;
  };
  std::optional<Billboard> billboard;
};

// World-space triangles of one non-Primary mesh stage. The generation changes
// whenever the scenery that feeds the stage may have changed.
struct ResidentStageMeshes {
  std::vector<ResidentPrimaryTriangle> triangles;
  std::uint64_t generation = 0;
  // Node-local bounds (low xyz, high xyz) of the animated nodes, in node order.
  std::vector<std::array<double, 6>> nodeBounds;
  // Secondary only: triangle index ranges (first, count) of each mesh node by source offset.
  // The camera sorts the nodes each frame, so the GPU draws them through an index list.
  std::map<std::uint64_t, std::vector<std::pair<std::uint32_t, std::uint32_t>>> nodeRanges;
  // Secondary only: branch-1 sprite nodes by source offset. The pose slot places the sprite's origin and
  // the vertex shader builds its screen quad from the camera, so a sprite is one instance per frame.
  struct SpriteSlot { int slot = 0; std::array<double, 3> halfExtents{}; };
  std::map<std::uint64_t, SpriteSlot> sprites;
};

// One camera-independent quad (counter-gate panels and digits, explosion decals). The hardware scene projects
// it in the vertex shader; a quad with any corner behind the camera draws nothing.
struct ResidentQuad {
  const SceneRgbaImage* texture = nullptr;
  SceneRasterOptions material{};
  std::array<std::array<double, 3>, 4> corners{};
  std::array<std::array<double, 2>, 4> uv{};
  std::array<std::uint8_t, 4> tint{255, 255, 255, 255};
  double bias = 0;
};

// Per-frame pose of one animated node: the node-to-world matrix (row-vector
// convention, three basis rows then translation), the camera eye in node space
// and whether the root is shown. Rebuilt every frame without touching meshes.
struct ResidentNode {
  std::array<double, 12> world{};
  std::array<double, 3> eyeLocal{};
  bool visible = true;
  // Secondary water materials scroll through this offset instead of rebuilt vertices.
  std::array<double, 2> uvOffset{};
};

// One world-space triangle of a FluidGate receiver. Wave displacement, top-surface
// colour, and kind-2 alpha are driven per receiver through a small state texture.
struct ResidentFluidTriangle {
  struct Corner {
    std::array<double, 3> basePos{};
    std::array<double, 3> posOff{};
    std::array<double, 3> amp{};
    std::array<double, 2> uv{};
    std::array<double, 4> tint{};
    int waveSlot = 0;  // 0 static, 1 lane1 (vertices 2,4), 2 lane2 (vertices 3,5)
  };
  std::array<Corner, 3> corners;
  SceneRasterOptions material{};
  double projectionBias = 0.0;
  std::array<double, 3> worldNormal{};
  int facingMode = 0;  // 0 none, 1 negate on height==0, 2 fixed
  std::uint32_t receiver = 0;
  int colorSlot = 0;   // 0 authored, 1 lane1 (top), 2 lane2 (top)
};

// Resident FluidGate mesh triangles and per-receiver parameters for GPU state updates.
struct ResidentFluid {
  std::vector<ResidentFluidTriangle> triangles;
  struct Receiver {
    std::size_t entityIndex = 0;
    std::uint32_t kind = 0;
    std::array<double, 3> baseColour{};
    std::array<std::array<double, 3>, 4> worldPosOff{};
    std::array<std::array<double, 3>, 4> worldAmp{};
    std::vector<std::array<double, 3>> staticCorners;
  };
  std::vector<Receiver> receivers;
};

}  // namespace webo::app
