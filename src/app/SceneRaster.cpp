#include "app/FrameProfile.h"
#include "app/SceneRaster.h"
#include "app/ActorDepth.h"
#include "app/RasterRows.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace webo::app {
namespace {

bool dimensionsValid(int w, int h, std::size_t channels, std::size_t size) {
  if (w <= 0 || h <= 0) return false;
  const auto uw = static_cast<std::size_t>(w), uh = static_cast<std::size_t>(h);
  return uw <= std::numeric_limits<std::size_t>::max() / uh &&
         uw * uh <= std::numeric_limits<std::size_t>::max() / channels &&
         size == uw * uh * channels;
}

bool validFactor(SceneBlendFactor f) {
  return f == SceneBlendFactor::One || f == SceneBlendFactor::SrcAlpha ||
         f == SceneBlendFactor::InvSrcAlpha;
}

std::uint8_t unorm8(double v) {
  if (!(v > 0.0)) return 0;
  if (v >= 255.0) return 255;
  return static_cast<std::uint8_t>(v + 0.5);
}

int addressIndex(std::int64_t i, int n, SceneAddress mode) {
  if (mode == SceneAddress::Clamp)
    return static_cast<int>(std::clamp<std::int64_t>(i, 0, n - 1));
  // Power-of-two textures (including the 1x1 null material) need no divide.
  // Unsigned conversion is modulo 2^64, so this also preserves negative wrap.
  if ((n & (n - 1)) == 0)
    return static_cast<int>(static_cast<std::uint64_t>(i) & static_cast<std::uint64_t>(n - 1));
  auto r = i % n;
  if (r < 0) r += n;
  return static_cast<int>(r);
}

std::array<double, 4> sample(const SceneRgbaImage& image, double u, double v,
                             SceneFilter filter, SceneAddress address) {
  if (filter == SceneFilter::Point) {
    const int x = addressIndex(static_cast<std::int64_t>(std::floor(u * image.width)), image.width, address);
    const int y = addressIndex(static_cast<std::int64_t>(std::floor(v * image.height)), image.height, address);
    const auto at = (static_cast<std::size_t>(y) * image.width + x) * 4;
    return {double(image.rgba[at]), double(image.rgba[at + 1]),
            double(image.rgba[at + 2]), double(image.rgba[at + 3])};
  }
  const double fx = u * image.width - 0.5, fy = v * image.height - 0.5;
  const double floorX = std::floor(fx), floorY = std::floor(fy);
  // Bounded UVs (+/-1e6) keep texel floors below 2.15e15 for INT_MAX dimensions.
  // Integer modulo preserves negative wrap.
  const auto x0 = static_cast<std::int64_t>(floorX);
  const auto y0 = static_cast<std::int64_t>(floorY);
  const double tx = fx - floorX, ty = fy - floorY;
  // Resolve the four texel addresses once and reuse them across channels.
  const int xs[]{addressIndex(x0, image.width, address), addressIndex(x0 + 1, image.width, address)};
  const int ys[]{addressIndex(y0, image.height, address), addressIndex(y0 + 1, image.height, address)};
  std::array<double, 4> out{};
  for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
    const int x = xs[i], y = ys[j];
    const auto at = (static_cast<std::size_t>(y) * image.width + x) * 4;
    const double weight = (i ? tx : 1.0 - tx) * (j ? ty : 1.0 - ty);
    for (int c = 0; c < 4; ++c) out[c] += image.rgba[at + c] * weight;
  }
  return out;
}

double factorValue(SceneBlendFactor f, double sourceAlpha) {
  if (f == SceneBlendFactor::One) return 1.0;
  const double a = sourceAlpha / 255.0;
  return f == SceneBlendFactor::SrcAlpha ? a : 1.0 - a;
}

bool depthPass(SceneDepthFunction f, double source, double destination) {
  switch (f) {
    case SceneDepthFunction::Never: return false;
    case SceneDepthFunction::Less: return source < destination;
    case SceneDepthFunction::LessEqual: return source <= destination;
    case SceneDepthFunction::Equal: return source == destination;
    case SceneDepthFunction::GreaterEqual: return source >= destination;
    case SceneDepthFunction::Greater: return source > destination;
    case SceneDepthFunction::NotEqual: return source != destination;
    case SceneDepthFunction::Always: return true;
  }
  return false;
}

}  // namespace

std::expected<void, std::string> rasterizeSceneTriangle(
    SceneRgbaFramebuffer& target, std::vector<double>& depth,
    const SceneRgbaImage& texture, const std::array<SceneRasterVertex, 3>& p,
    const SceneRasterOptions& o, const SceneRasterObserver* observer) {
  const auto query = target.depthQueryClip;
  if (query && !o.depthWrite) return {};
  if (query) {
    // Prepared draws are already validated while being projected. Cull a
    // disjoint triangle before repeating the material and vertex checks.
    const auto& [a, b, c] = p;
    if (std::max({a.screenX, b.screenX, c.screenX}) < query->left + o.sampleOffsetX ||
        std::min({a.screenX, b.screenX, c.screenX}) > query->right - 1 + o.sampleOffsetX ||
        std::max({a.screenY, b.screenY, c.screenY}) < query->top + o.sampleOffsetY ||
        std::min({a.screenY, b.screenY, c.screenY}) > query->bottom - 1 + o.sampleOffsetY) return {};
  }
  profile::Scope profileRaster(profile::active ? profile::active->sceneRaster : profile::BackdropRaster);
  const bool rgb = !target.rgb.empty();
  if (!(rgb ? dimensionsValid(target.width, target.height, 3, target.rgb.size()) :
              dimensionsValid(target.width, target.height, 4, target.rgba.size())) ||
      depth.size() != static_cast<std::size_t>(target.width) * target.height)
    return std::unexpected("invalid target image/depth dimensions or storage");
  if (observer && (rgb || !observer->mask || observer->mask->size() != depth.size() || !observer->accepted))
    return std::unexpected("invalid masked raster observer");
  if (!o.depthOutput.empty() && o.depthOutput.size() != depth.size())
    return std::unexpected("invalid depth output dimensions");
  if (!target.highlights.empty() && target.highlights.size() != depth.size())
    return std::unexpected("invalid highlight output dimensions");
  if (!dimensionsValid(texture.width, texture.height, 4, texture.rgba.size()))
    return std::unexpected("invalid RGBA8 texture dimensions or storage");
  if ((o.filter != SceneFilter::Point && o.filter != SceneFilter::Linear) ||
      (o.address != SceneAddress::Wrap && o.address != SceneAddress::Clamp) ||
      (o.alphaFunction != SceneAlphaFunction::Disabled && o.alphaFunction != SceneAlphaFunction::StrictGreater) ||
      !validFactor(o.sourceBlend) || !validFactor(o.destinationBlend) ||
      (o.depthFunction < SceneDepthFunction::Never || o.depthFunction > SceneDepthFunction::Always) ||
      (o.shade != SceneShade::Flat && o.shade != SceneShade::Gouraud) ||
      o.rgbOperation != SceneRgbOperation::Modulate ||
      (o.alphaOperation != SceneAlphaOperation::SelectTexture && o.alphaOperation != SceneAlphaOperation::Modulate) ||
      !std::isfinite(o.sampleOffsetX) || !std::isfinite(o.sampleOffsetY) ||
      o.sampleOffsetX < 0 || o.sampleOffsetX >= 1 || o.sampleOffsetY < 0 || o.sampleOffsetY >= 1)
    return std::unexpected("invalid/unsupported raster state");
  for (const auto& v : p) {
    if (!std::isfinite(v.screenX) || !std::isfinite(v.screenY) || !std::isfinite(v.screenZ) ||
        !std::isfinite(v.rhw) || v.rhw <= 0 || !std::isfinite(v.u) || !std::isfinite(v.v) ||
        std::abs(v.u) > 1.0e6 || std::abs(v.v) > 1.0e6)
      return std::unexpected("non-finite, non-positive RHW, or unbounded vertex input");
    for (double c : v.diffuse) if (!std::isfinite(c) || c < 0 || c > 255)
      return std::unexpected("diffuse channel outside finite 0..255 range");
  }
  const auto& a = p[0]; const auto& b = p[1]; const auto& c = p[2];
  const double area = (b.screenX - a.screenX) * (c.screenY - a.screenY) -
                      (b.screenY - a.screenY) * (c.screenX - a.screenX);
  if (!std::isfinite(area)) return std::unexpected("non-finite triangle area");
  if (std::abs(area) < 1e-12) return {};

  const double minX = std::min({a.screenX, b.screenX, c.screenX});
  const double maxX = std::max({a.screenX, b.screenX, c.screenX});
  const double minY = std::min({a.screenY, b.screenY, c.screenY});
  const double maxY = std::max({a.screenY, b.screenY, c.screenY});
  const auto clip = query.value_or(PickBox{0, 0, target.width, target.height});
  if (maxX < clip.left + o.sampleOffsetX || maxY < clip.top + o.sampleOffsetY ||
      minX > clip.right - 1 + o.sampleOffsetX || minY > clip.bottom - 1 + o.sampleOffsetY) return {};
  const int xmin = static_cast<int>(std::max(double(clip.left), std::ceil(minX - o.sampleOffsetX)));
  const int xmax = static_cast<int>(std::min(double(clip.right - 1), std::floor(maxX - o.sampleOffsetX)));
  const int ymin = static_cast<int>(std::max(double(clip.top), std::ceil(minY - o.sampleOffsetY)));
  const int ymax = static_cast<int>(std::min(double(clip.bottom - 1), std::floor(maxY - o.sampleOffsetY)));
  const auto drawRows = [&target, &depth, &texture, p, o, observer, area, xmin, xmax, rgb](int first, int last) -> std::expected<void, std::string> {
    const auto& a = p[0]; const auto& b = p[1]; const auto& c = p[2];
    for (int y = first; y <= last; ++y) for (int x = xmin; x <= xmax; ++x) {
      const double sx = x + o.sampleOffsetX, sy = y + o.sampleOffsetY;
      const double w0 = ((b.screenX - sx) * (c.screenY - sy) - (b.screenY - sy) * (c.screenX - sx)) / area;
      const double w1 = ((c.screenX - sx) * (a.screenY - sy) - (c.screenY - sy) * (a.screenX - sx)) / area;
      const double w2 = 1.0 - w0 - w1;
      if (std::min({w0, w1, w2}) < 0) continue;
      const double q = w0*a.rhw + w1*b.rhw + w2*c.rhw;
      if (!(q > 0) || !std::isfinite(q)) continue;
      const double z = w0*a.screenZ + w1*b.screenZ + w2*c.screenZ;
      const std::size_t pos = static_cast<std::size_t>(y) * target.width + x;
      if (!depthPass(o.depthFunction, z, depth[pos])) continue;
      if (o.actorDepth && !(z < o.actorDepth->depthAt(pos))) continue;
      if (target.depthQueryClip && o.alphaFunction == SceneAlphaFunction::Disabled) {
        depth[pos] = z;
        if (!o.depthOutput.empty()) o.depthOutput[pos] = z;
        continue;
      }
      const double u = (w0*a.u*a.rhw + w1*b.u*b.rhw + w2*c.u*c.rhw) / q;
      const double v = (w0*a.v*a.rhw + w1*b.v*b.rhw + w2*c.v*c.rhw) / q;
      if (!std::isfinite(u) || !std::isfinite(v) || std::abs(u) > 1.0e6 || std::abs(v) > 1.0e6)
        return std::unexpected("interpolated UV outside supported range");
      const auto texel = sample(texture, u, v, o.filter, o.address);
      std::array<double, 4> diffuse = a.diffuse;
      if (o.shade == SceneShade::Gouraud)
        for (int k=0;k<4;++k) diffuse[k] = (w0*a.diffuse[k]*a.rhw + w1*b.diffuse[k]*b.rhw + w2*c.diffuse[k]*c.rhw) / q;
      std::array<double, 4> src{};
      for (int k=0;k<3;++k) src[k] = texel[k] * diffuse[k] / 255.0;
      src[3] = o.alphaOperation == SceneAlphaOperation::SelectTexture ? texel[3] : texel[3] * diffuse[3] / 255.0;
      if (o.alphaFunction == SceneAlphaFunction::StrictGreater && !(src[3] > o.alphaReference)) continue;
      if (target.depthQueryClip) {
        depth[pos] = z;
        if (!o.depthOutput.empty()) o.depthOutput[pos] = z;
        continue;
      }
      // Mask membership precedes all diagnostic event construction/storage.
      const bool observe = observer && (*observer->mask)[pos] != 0;
      SceneRasterWriteEvent event{};
      if (observe) {
        event.source=observer->source; event.triangle=observer->triangle; event.pixel=pos;
        for (int k=0;k<4;++k) event.colorBefore[k]=target.rgba[pos*4+k];
        event.depthBefore=depth[pos];
      }
      const int channels = rgb ? 3 : 4;
      auto* color = rgb ? target.rgb.data() : target.rgba.data();
      const auto at = pos * channels;
      const double sourceFactor = o.blendEnabled ? factorValue(o.sourceBlend, src[3]) : 1.0;
      const double destinationFactor = o.blendEnabled ? factorValue(o.destinationBlend, src[3]) : 0.0;
      bool visible = destinationFactor != 1.0;
      for (int k=0;k<channels;++k) {
        const auto before = color[at+k];
        const double out = o.blendEnabled ? src[k] * sourceFactor + before * destinationFactor : src[k];
        color[at+k] = unorm8(out);
        if (k < 3) visible |= color[at+k] != before;
      }
      // Zero-alpha and black additive texels leave the prior owner intact.
      if (!target.highlights.empty() && visible) {
        auto& pixel = target.highlights[pos];
        pixel.owner = o.highlight;
        if (pixel.owner.kind != SceneHighlightKind::None) {
          const auto& sample = o.highlightTextureRgb ? texel : src;
          for (int k = 0; k < 3; ++k) pixel.rgb[k] = unorm8(sample[k] * sourceFactor);
        }
      }
      if (o.depthWrite) {
        depth[pos] = z;
        if (!o.depthOutput.empty()) o.depthOutput[pos] = z;
      }
      if (observe) {
        for (int k=0;k<4;++k) event.colorAfter[k]=target.rgba[at+k];
        event.depthAfter=depth[pos]; event.depthAssigned=o.depthWrite;
        observer->accepted(event);
      }
    }
    return {};
  };
  if (!observer && detail::commandBatch) {
    // Nonnegative barycentric weights interpolate UV as a weighted average.
    // In this ordinary range the positive denominator and all products are
    // finite, with ample margin from the sampler's +/-1e6 rejection limit.
    // Keep partial-write behavior even for valid but extreme API inputs.
    if (std::ranges::any_of(p, [](const auto& v) {
      return v.rhw < 1e-10 || v.rhw > 1e10 || std::abs(v.u) > 1e5 || std::abs(v.v) > 1e5;
    })) detail::commandBatch->preserveErrorRanges();
    detail::commandBatch->add(ymin, ymax, [drawRows, ymin, ymax](int first, int last, std::size_t&, std::string& error) {
      const auto result = drawRows(std::max(first, ymin), std::min(last, ymax));
      if (!result) error = result.error();
    });
    return {};
  }
  // Observers retain synchronous, ordered callbacks on the calling thread.
  return drawRows(ymin, ymax);
}

}  // namespace webo::app
