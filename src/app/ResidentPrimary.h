#pragma once

#include "app/SceneRaster.h"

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
  // A branch-0 billboard has a world-space origin and source-space corner
  // offsets. Its native Y projection uses the opposite vertical corner.
  struct Billboard {
    std::array<double, 3> halfExtents;
    std::array<int, 3> slots;
  };
  std::optional<Billboard> billboard;
};

}  // namespace webo::app
