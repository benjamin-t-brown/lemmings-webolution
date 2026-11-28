// CPU triangle rasterizer with linear view depth (smaller is nearer),
// perspective-correct UVs and bilinear sampling. RGB uses 8-bit triplets.
// One terrain cell is one world unit.

#pragma once

#include "app/ActorDepth.h"
#include "app/SceneRaster.h"

#include <array>
#include <cstdint>
#include <vector>

namespace webo::app {

struct Texture {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> rgb;  // 3 bytes per pixel, top-down

  bool empty() const { return rgb.empty(); }
};

struct Framebuffer {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> rgb;
};

class Raster {
 public:
  Raster(int width, int height);

  void clear(std::uint8_t r, std::uint8_t g, std::uint8_t b);
  // Query pixels use the same coverage and depth tests as a full draw.
  void setDepthQueryClip(PickBox clip) { clip_ = clip; }
  const std::optional<PickBox>& clip() const { return clip_; }
  void trackSceneHighlights(bool on) { highlights_.assign(on ? depth_.size() : 0, {}); }
  std::span<const SceneHighlightPixel> highlightPixels() const { return highlights_; }
  std::span<SceneHighlightPixel> highlightPixels() { return highlights_; }
  void coverSceneHighlight(std::size_t pixel) {
    if (!highlights_.empty()) highlights_[pixel].owner = {};
  }
  void setDepthEnabled(bool on) { depthEnabled_ = on; }
  // Merge an opaque, depth-tested geometry layer rendered against infinity.
  // Equal depth keeps the earlier destination, as in triangle().
  void compositeOpaque(const Raster& layer);
  // Cached layers reuse storage but count only their current geometry build.
  void resetDrawCounts() { triangles_ = pixels_ = 0; }

  struct DrawOwners {
    std::span<std::uint32_t> pixels{};
    std::uint32_t id = 0;
  };

  // p[i] = {screenX, screenY, viewDepth - context, 1 / viewDepth}.
  // uv[i] = texture coordinates in tile units.
  // An actor owner uses the shared actor coverage after the strict scenery
  // test, retaining per-face physical depth without writing scenery depth.
  // An active RasterCommandBatch borrows texture; keep it alive and unchanged
  // until the batch is flushed. Scene geometry uses its owning Tile's texture.
  void triangle(const std::array<std::array<double, 4>, 3>& p,
                const std::array<std::array<double, 2>, 3>& uv, const Texture& texture,
                const std::array<double, 3>& modulate,
                std::size_t actorOwner = ActorDepth::noOwner,
                SceneAddress address = SceneAddress::Wrap, SceneHighlightId highlight = {},
                DrawOwners drawOwners = DrawOwners{{}, 0});
  // Reject temporaries even in synchronous calls so the same caller is safe
  // when enclosed in a deferred batch.
  void triangle(const std::array<std::array<double, 4>, 3>& p,
                const std::array<std::array<double, 2>, 3>& uv, const Texture&& texture,
                const std::array<double, 3>& modulate,
                std::size_t actorOwner = ActorDepth::noOwner,
                SceneAddress address = SceneAddress::Wrap, SceneHighlightId highlight = {},
                DrawOwners drawOwners = DrawOwners{{}, 0}) = delete;

  const Framebuffer& framebuffer() const { return color_; }
  Framebuffer& mutableFramebuffer() { return color_; }
  const std::vector<double>& depthBuffer() const { return depth_; }
  std::vector<double>& mutableDepthBuffer() { return depth_; }
  const ActorDepth& actorDepth() const { return actorDepth_; }
  ActorDepth& mutableActorDepth() { return actorDepth_; }
  std::size_t drawnTriangles() const { return triangles_; }
  std::size_t drawnPixels() const { return pixels_; }

 private:
  int width_ = 0;
  int height_ = 0;
  bool depthEnabled_ = true;
  Framebuffer color_;
  std::vector<double> depth_;
  ActorDepth actorDepth_;
  std::vector<SceneHighlightPixel> highlights_;
  std::optional<PickBox> clip_;
  std::size_t triangles_ = 0;
  std::size_t pixels_ = 0;
};

// Projected RGB geometry. A texture handle borrows a leg-owned tile.
struct PreparedRasterTriangle {
  std::array<std::array<double, 4>, 3> vertices;
  std::array<std::array<double, 2>, 3> uv;
  const Texture* texture;
  std::array<double, 3> diffuse;
  std::size_t actorOwner = ActorDepth::noOwner;
  SceneAddress address = SceneAddress::Wrap;
  SceneHighlightId highlight{};

  void draw(Raster& target) const {
    target.triangle(vertices, uv, *texture, diffuse, actorOwner, address, highlight);
  }
};

}  // namespace webo::app
