#pragma once

#include "app/CompositorShaders.h"
#include "app/FrameProfile.h"
#include "app/NativeGlApi.h"
#include "app/PreparedLevelLayers.h"
#include "app/PresentationBackend.h"
#include "app/PresentationShaders.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace webo::app {

class GlCompositor {
 public:
  explicit GlCompositor(const GlFunctions& gl) : gl_(gl) {}
  ~GlCompositor() {
    if (!context_.ownsCurrent()) return;
    releaseAssets();
    for (const auto& [screen, page] : pages_) gl_.DeleteTextures(1, &page.texture);
    if (target_) gl_.DeleteFramebuffers(1, &target_);
    if (vao_) gl_.DeleteVertexArrays(1, &vao_);
    if (program_) gl_.DeleteProgram(program_);
#ifndef __EMSCRIPTEN__
    if (hardwareProgram_) gl_.DeleteProgram(hardwareProgram_);
    if (hudTarget_) gl_.DeleteFramebuffers(1, &hudTarget_);
    if (hudTexture_) gl_.DeleteTextures(1, &hudTexture_);
#endif
    if (colour_) gl_.DeleteTextures(1, &colour_);
    if (scratch_) gl_.DeleteTextures(1, &scratch_);
    if (iconTaps_) gl_.DeleteTextures(1, &iconTaps_);
    if (hover_) gl_.DeleteTextures(1, &hover_);
    if (highlightOwners_) gl_.DeleteTextures(1, &highlightOwners_);
#ifdef __EMSCRIPTEN__
    gl_.DeleteTextures(1, &emptyColour_);
    gl_.DeleteTextures(1, &emptyInteger_);
#endif
  }

  std::expected<void, std::string> start() {
    location_ = WEBO_GL_ENTRY(GetUniformLocation, decltype(location_));
    one_ = WEBO_GL_ENTRY(Uniform1i, decltype(one_));
    four_ = WEBO_GL_ENTRY(Uniform4i, decltype(four_));
    depthWords_ = WEBO_GL_ENTRY(Uniform2ui, decltype(depthWords_));
    copy_ = WEBO_GL_ENTRY(CopyTexSubImage2D, decltype(copy_));
    blit_ = WEBO_GL_ENTRY(BlitFramebuffer, decltype(blit_));
#ifndef __EMSCRIPTEN__
    enable_ = WEBO_GL_ENTRY(Enable, decltype(enable_));
    blend_ = WEBO_GL_ENTRY(BlendFuncSeparate, decltype(blend_));
    equation_ = WEBO_GL_ENTRY(BlendEquationSeparate, decltype(equation_));
    clearBufferfv_ = WEBO_GL_ENTRY(ClearBufferfv, PFNGLCLEARBUFFERFVPROC);
    if (!enable_ || !blend_ || !equation_ || !clearBufferfv_)
      return std::unexpected("OpenGL compositor blending is unavailable");
#endif
    if (!location_ || !one_ || !four_ || !depthWords_ || !copy_ || !blit_)
      return std::unexpected("OpenGL compositor entry point is unavailable");
#ifdef __EMSCRIPTEN__
    if (auto linked = selectProgram(false); !linked) return linked;
#endif
    gl_.GenFramebuffers(1, &target_);
    gl_.GenVertexArrays(1, &vao_);
    for (auto* handle : {&colour_, &scratch_, &iconTaps_, &hover_, &highlightOwners_}) *handle = newTexture();
#ifndef __EMSCRIPTEN__
    gl_.GenFramebuffers(1, &hudTarget_);
    hudTexture_ = newTexture();
#endif
#ifdef __EMSCRIPTEN__
    emptyColour_ = newTexture();
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    emptyInteger_ = newTexture();
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, 1, 1, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT, nullptr);
    bind(3, iconTaps_);
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RG32I, 1, 1, 0, GL_RG_INTEGER, GL_INT, nullptr);
    bind(5, highlightOwners_);
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, 1, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, nullptr);
    gl_.ActiveTexture(GL_TEXTURE0);
#endif
    return status("initialize GL compositor");
  }

  std::expected<void, std::string> allocateTarget(int width, int height, GLuint borrowedColour = 0) {
#ifdef __EMSCRIPTEN__
    (void)borrowedColour;
    if (width == width_ && height == height_) return {};
    for (const auto texture : {colour_, scratch_}) {
      gl_.BindTexture(GL_TEXTURE_2D, texture);
      gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colour_, 0);
#else
    const auto output = borrowedColour ? borrowedColour : colour_;
    if (!borrowedColour && (width != colourWidth_ || height != colourHeight_)) {
      allocateColour(colour_, width, height);
      colourWidth_ = width;
      colourHeight_ = height;
    }
    if (!hardware_ && !textureBarrier_ && (width != scratchWidth_ || height != scratchHeight_)) {
      allocateColour(scratch_, width, height);
      scratchWidth_ = width;
      scratchHeight_ = height;
    }
    if (targetColour_ == output && width == width_ && height == height_) return {};
    gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, output, 0);
    targetColour_ = output;
#endif
    if (gl_.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      return std::unexpected("GL compositor logical RGBA8 framebuffer incomplete");
    width_ = width;
    height_ = height;
    return {};
  }

  void releaseAssets() {
    for (const auto& [image, texture] : assets_) gl_.DeleteTextures(1, &texture);
    assets_.clear();
    for (const auto& [key, texture] : iconTapCache_) gl_.DeleteTextures(1, &texture);
    iconTapCache_.clear();
    cachedHoverFragments_.clear();
    cachedHoverWidth_ = cachedHoverHeight_ = 0;
    cachedHighlightOwners_.clear();
#ifndef __EMSCRIPTEN__
    invalidateHudCache();
    if (targetColour_ && targetColour_ != colour_) {
      gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, target_);
      gl_.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
      gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
      targetColour_ = 0;
    }
#endif
  }

  std::expected<void, std::string> compose(const GlSceneImage& scene, const PreparedPage& page,
                                           const PreparedLevelLayers& layers, bool hardware = false) {
    if (scene.width <= 0 || scene.height <= 0 || (!scene.colour && !page.image))
      return std::unexpected("OpenGL composition requires a viewport and a scene or page");
    if (page.image && (page.image->width != scene.width || page.image->height != scene.height ||
                       page.image->rgba.size() != page.image->pixelCount() * 4))
      return std::unexpected("OpenGL page must match the logical viewport in packed RGBA8");
    if (auto linked = selectProgram(hardware); !linked) return linked;
    gl_.ActiveTexture(GL_TEXTURE0);
    // A level redraws its consumable colour texture before further use.
    const GLuint output = !page.image && scene.consumableColour ? scene.colour : 0;
    gl_.BindFramebuffer(GL_FRAMEBUFFER, target_);
    if (auto allocated = allocateTarget(scene.width, scene.height, output); !allocated) return allocated;
    bool drawBase = true;
#ifndef __EMSCRIPTEN__
    drawBase = !output;
    dirty_.clear();
    snapshotReady_ = false;
    previousBlend_ = -1;
#endif
    gl_.Disable(GL_DEPTH_TEST);
    gl_.Disable(GL_BLEND);
    gl_.Disable(GL_DITHER);
#ifndef __EMSCRIPTEN__
    gl_.Disable(GL_FRAMEBUFFER_SRGB);
#endif
    gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl_.ReadBuffer(GL_COLOR_ATTACHMENT0);
    gl_.BindVertexArray(vao_);
#ifdef __EMSCRIPTEN__
    bind(1, scratch_);
    bind(2, scene.depth ? scene.depth : emptyInteger_);
    bind(4, scene.highlights ? scene.highlights : emptyInteger_);
#else
    if (!hardware_) bind(1, textureBarrier_ ? targetColour_ : scratch_);
    bind(2, scene.depth);
    bind(4, scene.highlights);
#endif
    bind(3, iconTaps_);
    bind(5, highlightOwners_);
    boundUnit0_ = 0;
    boundUnit3_ = iconTaps_;
    hasUniformState_ = false;
    highlights_ = scene.highlights != 0;
    depth_ = scene.depth != 0;
    depth64_ = scene.depth64;
    depthMinimum_ = scene.depthMinimum;
    depthScale_ = scene.depthScale;
    const Rect full{0, 0, width_, height_};
    alpha_ = page.image ? page.image->alpha : AlphaMode::Opaque;
    if (page.image) {
      auto& cache = pages_[page.screen];
      if (!cache.texture || cache.image != page.image || cache.revision != page.revision) {
        gl_.ActiveTexture(GL_TEXTURE0);
        if (!cache.texture) cache.texture = newTexture();
        upload(cache.texture, *page.image);
        boundUnit0_ = cache.texture;
        cache.image = page.image;
        cache.revision = page.revision;
      }
      rect(full, Replace, Point, cache.texture, full);
    } else if (scene.colour && drawBase) {
      rect(full, Replace, Scene, scene.colour);
    }
#ifndef __EMSCRIPTEN__
    if (!(hardware_ && output && composeWithHudCache(layers)))
#endif
      for (const auto& layer : layers.draws) std::visit([this](const auto& item) { draw(item); }, layer);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl_.Disable(GL_BLEND);
#ifndef __EMSCRIPTEN__
    if (hardware_) equation_(GL_FUNC_ADD, GL_FUNC_ADD);
    if (hardware_) {
      if (hardwareValidated_) return {};
      hardwareValidated_ = true;
    }
#endif
    return status("compose OpenGL frame");
  }

  std::expected<void, std::string> read(Image& image) const {
    image = {width_, height_, alpha_, {}};
    image.rgba.resize(image.pixelCount() * 4);
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER, target_);
    gl_.ReadBuffer(GL_COLOR_ATTACHMENT0);
    gl_.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl_.ReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    const auto rowBytes = std::size_t(width_) * 4;
    for (int y = 0; y < height_ / 2; ++y) {
      auto row = image.rgba.begin() + y * rowBytes;
      std::swap_ranges(row, row + rowBytes, image.rgba.begin() + (height_ - 1 - y) * rowBytes);
    }
    return status("read OpenGL frame");
  }

  std::expected<void, std::string> copyToWindow(int width, int height) {
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER, target_);
    gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    blit_(0, 0, width_, height_, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
#ifndef __EMSCRIPTEN__
    if (hardware_) {
      if (hardwareBlitValidated_) return {};
      hardwareBlitValidated_ = true;
    }
#endif
    return status("scale OpenGL frame");
  }

 private:
  struct Rect { int left, top, width, height; };
  enum Blend { Replace, SolidRgb, IconAlpha, TruncateRgb, RoundRgb, GlyphAlpha, AddRgb, AddAlpha, Caption, Premult };
  enum Sample { Constant, Point, IconTaps, Scene, Plate, SceneHighlights };

  std::expected<void, std::string> selectProgram(bool hardware) {
    GLuint* program = &program_;
    Uniforms* uniforms = &exactUniforms_;
#ifndef __EMSCRIPTEN__
    if (hardware) {
      program = &hardwareProgram_;
      uniforms = &hardwareUniforms_;
    }
#endif
    hardware_ = hardware;
    if (!*program) {
      auto fragment = presentationShader(kSceneShaderDialect,
          hardware ? "#define HARDWARE_COMPOSITION\n" : "");
      fragment += kCompositorFragment;
      const auto linked = linkGlProgram(gl_, presentationShader(kSceneShaderDialect, kPresentationVertex), fragment);
      if (!linked) return std::unexpected(linked.error());
      *program = *linked;
      gl_.UseProgram(*program);
      const auto locate = [&](const char* name) { return location_(*program, name); };
      one_(locate("sourceImage"), 0);
      one_(locate("destinationImage"), 1);
      one_(locate("sceneDepth"), 2);
      one_(locate("iconTaps"), 3);
      one_(locate("sceneHighlights"), 4);
      one_(locate("highlightOwners"), 5);
      *uniforms = {locate("destinationRect"), locate("sourceRect"), locate("state"),
                   locate("ink"), locate("captionScale"), locate("labelDepth")};
#ifndef __EMSCRIPTEN__
      if (!hardware && SDL_GL_ExtensionSupported("GL_ARB_texture_barrier"))
        textureBarrier_ = WEBO_GL_ENTRY(TextureBarrier, PFNGLTEXTUREBARRIERPROC);
#endif
    } else {
      gl_.UseProgram(*program);
    }
    uniforms_ = *uniforms;
    return {};
  }

  std::expected<void, std::string> status(const char* operation) const {
    const auto error = gl_.GetError();
#ifndef __EMSCRIPTEN__
    if (error == GL_CONTEXT_LOST) return std::unexpected(kNativeGlContextLost);
#endif
    if (error != GL_NO_ERROR) return std::unexpected(std::format("{}: GL error 0x{:x}", operation, error));
    return {};
  }

  GLuint newTexture() const {
    GLuint texture = 0;
    gl_.GenTextures(1, &texture);
    gl_.BindTexture(GL_TEXTURE_2D, texture);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return texture;
  }

  void bind(int unit, GLuint texture) const {
    gl_.ActiveTexture(GL_TEXTURE0 + unit);
    gl_.BindTexture(GL_TEXTURE_2D, texture);
  }

#ifndef __EMSCRIPTEN__
  void allocateColour(GLuint texture, int width, int height) const {
    gl_.BindTexture(GL_TEXTURE_2D, texture);
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  }
#endif

  void upload(GLuint texture, const Image& image) const {
    gl_.BindTexture(GL_TEXTURE_2D, texture);
    gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
    profile::glGeometryUpload(profile::HudUpload, image.rgba.size());
  }

  GLuint texture(const Image& image) {
    auto [it, inserted] = assets_.try_emplace(&image, 0);
    if (inserted) {
      gl_.ActiveTexture(GL_TEXTURE0);
      it->second = newTexture();
      upload(it->second, image);
      boundUnit0_ = it->second;
    }
    return it->second;
  }

  static Rect bounds(const std::array<int, 4>& box) {
    return {box[0], box[1], box[2] - box[0], box[3] - box[1]};
  }

  void rect(Rect dest, Blend blend, Sample sample = Constant, GLuint source = 0, Rect from = {0, 0, 0, 0},
            shell::Rgb rgb = {}, int alpha = 255, int scale = 255, std::optional<double> depth = {}) {
    const int left = std::max(dest.left, 0), top = std::max(dest.top, 0);
    const int right = std::min(dest.left + dest.width, width_);
    const int bottom = std::min(dest.top + dest.height, height_);
    if (left >= right || top >= bottom) return;
    if (blend != Replace && !hardware_) {
#ifndef __EMSCRIPTEN__
      // Disjoint operations can share a destination snapshot. Overlapping
      // operations still see all preceding byte-rounded writes.
      if (!snapshotReady_ || std::ranges::any_of(dirty_, [&](const Rect& written) {
            return left < written.left + written.width && right > written.left &&
                   top < written.top + written.height && bottom > written.top;
          })) {
        if (textureBarrier_) {
          textureBarrier_();
        } else {
          bind(1, scratch_);
          copy_(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width_, height_);
        }
        dirty_.clear();
        snapshotReady_ = true;
      }
#else
      // Snapshot only the rectangle this draw can read. The source and destination
      // of a draw are distinct textures even when several glyphs overlap.
      bind(1, scratch_);
      copy_(GL_TEXTURE_2D, 0, left, height_ - bottom, left, height_ - bottom, right - left, bottom - top);
#endif
    }
#ifndef __EMSCRIPTEN__
    if (renderingHud_) {
      hudBounds_[0] = std::min(hudBounds_[0], left);
      hudBounds_[1] = std::min(hudBounds_[1], top);
      hudBounds_[2] = std::max(hudBounds_[2], right);
      hudBounds_[3] = std::max(hudBounds_[3], bottom);
    }
    if (hardware_ && blend != previousBlend_) {
      previousBlend_ = blend;
      if (blend == Replace) {
        gl_.Disable(GL_BLEND);
      } else if (renderingHud_) {
        enable_(GL_BLEND);
        equation_(GL_FUNC_ADD, GL_FUNC_ADD);
        if (blend == SolidRgb) blend_(GL_ONE, GL_ZERO, GL_ONE, GL_ZERO);
        else if (blend == AddRgb || blend == AddAlpha) blend_(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        else blend_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      } else {
        enable_(GL_BLEND);
        equation_(GL_FUNC_ADD, blend == IconAlpha ? GL_MAX : GL_FUNC_ADD);
        if (blend == Premult) blend_(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        else if (blend == SolidRgb) blend_(GL_ONE, GL_ZERO, GL_ZERO, GL_ONE);
        else if (blend == AddRgb || blend == AddAlpha) blend_(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        else blend_(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
      }
    } else if (!hardware_) {
      dirty_.push_back({left, top, right - left, bottom - top});
    }
#endif
#ifdef __EMSCRIPTEN__
    if (!source) source = emptyColour_;
#endif
    if (boundUnit0_ != source) {
      bind(0, source);
      boundUnit0_ = source;
    }
    gl_.Viewport(left, height_ - bottom, right - left, bottom - top);
    four_(uniforms_.dest, dest.left, dest.top, dest.width, dest.height);
    four_(uniforms_.source, from.left, from.top, from.width, from.height);
    const int depthMode = depth_ && depth ? (depth64_ ? 2 : 1) : 0;
    const int shaderBlend = blend == Premult ? Replace : blend;
    const std::array<int, 4> nextState{shaderBlend, sample, height_, depthMode};
    const std::array<int, 4> nextInk{rgb[0], rgb[1], rgb[2], alpha};
    if (!hasUniformState_ || nextState != lastState_) {
      four_(uniforms_.state, nextState[0], nextState[1], nextState[2], nextState[3]);
      lastState_ = nextState;
    }
    if (!hasUniformState_ || nextInk != lastInk_) {
      four_(uniforms_.ink, nextInk[0], nextInk[1], nextInk[2], nextInk[3]);
      lastInk_ = nextInk;
    }
    if (!hasUniformState_ || scale != lastCaption_) {
      one_(uniforms_.caption, scale);
      lastCaption_ = scale;
    }
    hasUniformState_ = true;
    if (depthMode) {
      const double value = hardware_ ? (*depth - depthMinimum_) * depthScale_ : *depth;
      auto stored = static_cast<float>(value);
      if (stored > value) stored = std::nextafter(stored, -std::numeric_limits<float>::infinity());
      const auto bits = depth64_ ? std::bit_cast<std::uint64_t>(*depth) : std::bit_cast<std::uint32_t>(stored);
      depthWords_(uniforms_.depth, GLuint(bits), GLuint(bits >> 32));
    }
    gl_.DrawArrays(GL_TRIANGLES, 0, 3);
    profile::glDraw();
  }

  void draw(const shell::ScreenRect& draw) {
    rect(bounds(draw.bounds), draw.opaqueAlpha ? Replace : SolidRgb, Constant, 0, {}, draw.colour);
  }

  void draw(const PreparedIconRegion& draw) {
    const auto& p = draw.placement;
    rect({p.destX, p.destY, p.width, p.height}, IconAlpha, Point, texture(*draw.texture),
         {p.srcX, p.srcY, p.width, p.height});
  }

  void glyphs(const Image& font, std::span<const shell::HudGlyph> glyphs) {
    if (glyphs.empty()) return;
    const auto sheet = texture(font);
    for (const auto& g : glyphs)
      rect({g.x, g.y, g.destWidth(), g.destHeight()}, GlyphAlpha, Point, sheet,
           {g.source.x, g.source.y, g.source.width, g.height}, g.colour, 255, 255, g.comparisonDepth);
  }

  void draw(const PreparedLevelLayers::Text& draw) { glyphs(*draw.font, draw.glyphs); }

  void draw(const PreparedLevelLayers::CachedText& draw) {
    if (draw.glyphs) glyphs(*draw.font, *draw.glyphs);
  }

  void draw(const std::shared_ptr<const PreparedSkillPanel>& panel) {
    if (panel) draw(*panel);
  }

  void draw(const PreparedSkillIcon& draw) {
    const auto& f = draw.frame;
    if (!f.width || !f.height) return;
    const auto& r = draw.rect;
    const auto& sheet = *draw.texture;
    const int left = int(std::ceil(r.left)), top = int(std::ceil(r.top));
    const int width = int(std::ceil(r.right)) - left, height = int(std::ceil(r.bottom)) - top;
    if (width <= 0 || height <= 0) return;
    const IconTapKey key{r.left, r.top, r.right, r.bottom, f.uLeft, f.uTop, f.uRight, f.uBottom,
                         f.left, f.top, f.right, f.bottom, sheet.width, sheet.height};
    GLuint tapTexture = 0;
    for (const auto& entry : iconTapCache_) {
      if (entry.first == key) { tapTexture = entry.second; break; }
    }
    if (!tapTexture) {
      // The SPR UV endpoints are binary64. Preserve the CPU floor at texel
      // boundaries with independent X/Y taps, leaving sampling and blend on GL.
      taps_.assign(std::max(width, height), {});
      for (int x = 0; x < width; ++x) {
        const double u = (left + x - r.left) / (r.right - r.left);
        taps_[x][0] = std::clamp(int(std::floor((f.uLeft + u * (f.uRight - f.uLeft)) * sheet.width)),
                                int(f.left), int(f.right) - 1);
      }
      for (int y = 0; y < height; ++y) {
        const double v = (top + y - r.top) / (r.bottom - r.top);
        taps_[y][1] = std::clamp(int(std::floor((f.uTop + v * (f.uBottom - f.uTop)) * sheet.height)),
                                int(f.top), int(f.bottom) - 1);
      }
      tapTexture = newTexture();
      bind(3, tapTexture);
      boundUnit3_ = tapTexture;
      gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RG32I, int(taps_.size()), 1, 0, GL_RG_INTEGER, GL_INT, taps_.data());
      profile::glGeometryUpload(profile::HudUpload, taps_.size() * sizeof(taps_[0]));
      iconTapCache_.emplace_back(key, tapTexture);
    } else if (boundUnit3_ != tapTexture) {
      bind(3, tapTexture);
      boundUnit3_ = tapTexture;
    }
    rect({left, top, width, height}, sheet.alpha == AlphaMode::Additive ? AddRgb : RoundRgb,
         IconTaps, texture(sheet));
  }

  void draw(const PreparedSkillPanel& panel) {
    for (const auto& p : panel.plates)
      rect({p.left, p.top, p.width, p.height}, TruncateRgb, Plate, texture(*p.texture),
           {0, 0, p.texture->width, p.texture->height});
    glyphs(*panel.font, panel.digits);
    for (const auto& icon : panel.icons) draw(icon);
  }

  void draw(const PreparedEntryCue& cue) {
    if (cue.glyphs.empty()) return;
    const auto font = texture(*cue.font);
    for (const auto& g : cue.glyphs)
      rect(bounds(g.destination), cue.additive ? AddAlpha : RoundRgb, Point, font,
           {g.source.x, g.source.y, g.source.width, shell::kLineHeight});
  }

  void draw(const shell::PreparedMenuRows& menu) {
    for (const auto& row : menu.rows) {
      draw(row.border);
      draw(row.fill);
      glyphs(*menu.font, row.glyphs);
    }
  }

  void draw(const SoundMenu::Prepared& menu) {
    for (const auto& row : menu.rows) {
      draw(row.label);
      for (const auto& arrow : row.arrows) draw(arrow);
      if (row.meter) for (const auto& bar : *row.meter) draw(bar);
    }
  }

  void draw(const shell::CaptionParams& panel) {
    const auto& r = panel.rect;
    const int scale = std::max(1, panel.alphaScale);
    rect({r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0}, Caption, Constant, 0, {}, panel.fill,
         std::clamp(panel.alpha, 0, scale), scale);
  }

  void draw(const Image* image) {
    const Rect full{0, 0, image->width, image->height};
    rect(full, Replace, Point, texture(*image), full);
    alpha_ = image->alpha;
  }

  void draw(const std::vector<HoverFragment>& fragments) {
    if (fragments.empty()) return;
    if (cachedHoverWidth_ != width_ || cachedHoverHeight_ != height_ || cachedHoverFragments_ != fragments) {
      int left = width_, top = height_, right = 0, bottom = 0;
      for (const auto& fragment : fragments) {
        const int x = int(fragment.pixel % width_), y = int(fragment.pixel / width_);
        left = std::min(left, x); top = std::min(top, y);
        right = std::max(right, x + 1); bottom = std::max(bottom, y + 1);
      }
      const int width = right - left, height = bottom - top;
      hoverBytes_.assign(std::size_t(width) * height * 4, 0);
      for (const auto& fragment : fragments) {
        const int x = int(fragment.pixel % width_) - left, y = int(fragment.pixel / width_) - top;
        addHoverRgb(hoverBytes_.data() + (std::size_t(y) * width + x) * 4, fragment.rgb.data());
      }
      bind(0, hover_);
      boundUnit0_ = hover_;
      gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, hoverBytes_.data());
      profile::glGeometryUpload(profile::HudUpload, hoverBytes_.size());
      cachedHoverRect_ = {left, top, width, height};
      cachedHoverWidth_ = width_;
      cachedHoverHeight_ = height_;
      cachedHoverFragments_ = fragments;
    }
    rect(cachedHoverRect_, AddRgb, Point, hover_, {0, 0, cachedHoverRect_.width, cachedHoverRect_.height});
  }

  void draw(const std::vector<SceneHighlightId>& owners) {
    if (!highlights_ || owners.empty()) return;
    if (cachedHighlightOwners_ != owners) {
      highlightIds_.clear();
      for (const auto owner : owners) highlightIds_.push_back(packSceneHighlight(owner));
      bind(5, highlightOwners_);
      gl_.TexImage2D(GL_TEXTURE_2D, 0, GL_R32UI, int(highlightIds_.size()), 1, 0,
                     GL_RED_INTEGER, GL_UNSIGNED_INT, highlightIds_.data());
      cachedHighlightOwners_ = owners;
    }
    rect({0, 0, width_, height_}, AddRgb, SceneHighlights);
  }

  const GlFunctions& gl_;
  CurrentGlContext context_;
  GLuint target_ = 0, vao_ = 0, program_ = 0, colour_ = 0, scratch_ = 0, iconTaps_ = 0, hover_ = 0;
  GLuint highlightOwners_ = 0;
#ifdef __EMSCRIPTEN__
  GLuint emptyColour_ = 0, emptyInteger_ = 0;
#endif
  int width_ = 0, height_ = 0;
  bool depth_ = false, depth64_ = false, highlights_ = false, hardware_ = false;
  float depthMinimum_ = 0, depthScale_ = 0;
  AlphaMode alpha_ = AlphaMode::Opaque;
  struct Page { const Image* image = nullptr; std::uint64_t revision = 0; GLuint texture = 0; };
  std::map<shell::Screen, Page> pages_;
  std::unordered_map<const Image*, GLuint> assets_;
  struct IconTapKey {
    double left, top, right, bottom, uLeft, uTop, uRight, uBottom;
    std::uint32_t fLeft, fTop, fRight, fBottom;
    int sheetW, sheetH;
    bool operator==(const IconTapKey&) const = default;
  };
  std::vector<std::pair<IconTapKey, GLuint>> iconTapCache_;
  GLuint boundUnit0_ = 0, boundUnit3_ = 0;
  bool hasUniformState_ = false;
  std::array<int, 4> lastState_{}, lastInk_{};
  int lastCaption_ = 0;
  std::vector<std::array<int, 2>> taps_;
  std::vector<std::uint8_t> hoverBytes_;
  std::vector<HoverFragment> cachedHoverFragments_;
  Rect cachedHoverRect_{};
  int cachedHoverWidth_ = 0, cachedHoverHeight_ = 0;
  std::vector<SceneHighlightId> cachedHighlightOwners_;
  std::vector<std::uint32_t> highlightIds_;
  struct Uniforms { GLint dest, source, state, ink, caption, depth; };
  Uniforms uniforms_{}, exactUniforms_{};
  PFNGLGETUNIFORMLOCATIONPROC location_ = nullptr;
  PFNGLUNIFORM1IPROC one_ = nullptr;
  PFNGLUNIFORM4IPROC four_ = nullptr;
  PFNGLUNIFORM2UIPROC depthWords_ = nullptr;
  decltype(&::glCopyTexSubImage2D) copy_ = nullptr;
  PFNGLBLITFRAMEBUFFERPROC blit_ = nullptr;
#ifndef __EMSCRIPTEN__
  using CachedHudKey = std::variant<std::shared_ptr<const PreparedSkillPanel>, PreparedIconRegion,
      shell::ScreenRect, PreparedLevelLayers::CachedText, PreparedLevelLayers::Text>;

  void invalidateHudCache() {
    hudCacheValid_ = false;
    hudCacheKeys_.clear();
    hudBounds_ = {};
  }

  static bool sameGlyph(const shell::HudGlyph& a, const shell::HudGlyph& b) {
    return a.source.x == b.source.x && a.source.y == b.source.y &&
           a.source.width == b.source.width && a.x == b.x && a.y == b.y &&
           a.colour == b.colour && a.height == b.height &&
           a.comparisonDepth == b.comparisonDepth &&
           a.scaledWidth == b.scaledWidth && a.scaledHeight == b.scaledHeight;
  }

  static bool noDepthComparison(std::span<const shell::HudGlyph> glyphs) {
    for (const auto& g : glyphs)
      if (g.comparisonDepth.has_value()) return false;
    return true;
  }

  static bool isCacheableHudItem(const PreparedLevelLayers::Draw& item) {
    if (const auto* panel = std::get_if<std::shared_ptr<const PreparedSkillPanel>>(&item))
      return !*panel || noDepthComparison((*panel)->digits);
    if (std::holds_alternative<PreparedIconRegion>(item) ||
        std::holds_alternative<shell::ScreenRect>(item))
      return true;
    if (const auto* cached = std::get_if<PreparedLevelLayers::CachedText>(&item))
      return !cached->glyphs || noDepthComparison(*cached->glyphs);
    if (const auto* text = std::get_if<PreparedLevelLayers::Text>(&item))
      return noDepthComparison(text->glyphs);
    return false;
  }

  static bool matchesHudKey(const CachedHudKey& key, const PreparedLevelLayers::Draw& item) {
    if (const auto* p = std::get_if<std::shared_ptr<const PreparedSkillPanel>>(&key)) {
      const auto* other = std::get_if<std::shared_ptr<const PreparedSkillPanel>>(&item);
      return other && *p == *other;
    }
    if (const auto* p = std::get_if<PreparedIconRegion>(&key)) {
      const auto* other = std::get_if<PreparedIconRegion>(&item);
      return other && p->texture == other->texture && p->placement == other->placement;
    }
    if (const auto* p = std::get_if<shell::ScreenRect>(&key)) {
      const auto* other = std::get_if<shell::ScreenRect>(&item);
      return other && p->bounds == other->bounds && p->colour == other->colour &&
             p->opaqueAlpha == other->opaqueAlpha;
    }
    if (const auto* p = std::get_if<PreparedLevelLayers::CachedText>(&key)) {
      const auto* other = std::get_if<PreparedLevelLayers::CachedText>(&item);
      return other && p->font == other->font && p->glyphs == other->glyphs;
    }
    if (const auto* p = std::get_if<PreparedLevelLayers::Text>(&key)) {
      const auto* other = std::get_if<PreparedLevelLayers::Text>(&item);
      if (!other || p->font != other->font || p->glyphs.size() != other->glyphs.size()) return false;
      for (std::size_t i = 0; i < p->glyphs.size(); ++i)
        if (!sameGlyph(p->glyphs[i], other->glyphs[i])) return false;
      return true;
    }
    return false;
  }

  bool matchesHudCache(std::span<const PreparedLevelLayers::Draw> slice) const {
    if (hudCacheKeys_.size() != slice.size()) return false;
    for (std::size_t i = 0; i < slice.size(); ++i)
      if (!matchesHudKey(hudCacheKeys_[i], slice[i])) return false;
    return true;
  }

  void storeHudCache(std::span<const PreparedLevelLayers::Draw> slice) {
    hudCacheKeys_.clear();
    hudCacheKeys_.reserve(slice.size());
    for (const auto& item : slice) {
      if (const auto* p = std::get_if<std::shared_ptr<const PreparedSkillPanel>>(&item))
        hudCacheKeys_.emplace_back(*p);
      else if (const auto* p = std::get_if<PreparedIconRegion>(&item))
        hudCacheKeys_.emplace_back(*p);
      else if (const auto* p = std::get_if<shell::ScreenRect>(&item))
        hudCacheKeys_.emplace_back(*p);
      else if (const auto* p = std::get_if<PreparedLevelLayers::CachedText>(&item))
        hudCacheKeys_.emplace_back(*p);
      else if (const auto* p = std::get_if<PreparedLevelLayers::Text>(&item))
        hudCacheKeys_.emplace_back(*p);
    }
  }

  bool composeWithHudCache(const PreparedLevelLayers& layers) {
    std::size_t hudStart = 0;
    for (std::size_t i = 0; i < layers.draws.size(); ++i) {
      if (std::holds_alternative<std::vector<HoverFragment>>(layers.draws[i]) ||
          std::holds_alternative<std::vector<SceneHighlightId>>(layers.draws[i]))
        hudStart = i + 1;
    }
    // Anchor at the skill panel so intermittent pre-panel hover/rate items
    // do not invalidate the cached panel+counters layer.
    for (std::size_t i = hudStart; i < layers.draws.size(); ++i) {
      if (std::holds_alternative<std::shared_ptr<const PreparedSkillPanel>>(layers.draws[i])) {
        hudStart = i;
        break;
      }
    }
    std::size_t hudEnd = hudStart;
    while (hudEnd < layers.draws.size() && isCacheableHudItem(layers.draws[hudEnd])) ++hudEnd;
    if (hudEnd - hudStart < 2 &&
        !(hudEnd > hudStart &&
          std::holds_alternative<std::shared_ptr<const PreparedSkillPanel>>(layers.draws[hudStart])))
      return false;

    for (std::size_t i = 0; i < hudStart; ++i)
      std::visit([this](const auto& item) { draw(item); }, layers.draws[i]);

    const std::span<const PreparedLevelLayers::Draw> hudSlice(
        layers.draws.data() + hudStart, hudEnd - hudStart);
    if (!hudCacheValid_ || hudWidth_ != width_ || hudHeight_ != height_ || !matchesHudCache(hudSlice)) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, hudTarget_);
      if (hudWidth_ != width_ || hudHeight_ != height_) {
        gl_.ActiveTexture(GL_TEXTURE0);
        allocateColour(hudTexture_, width_, height_);
        boundUnit0_ = hudTexture_;
        gl_.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hudTexture_, 0);
        hudWidth_ = width_;
        hudHeight_ = height_;
      }
      static constexpr std::array<GLfloat, 4> kClearZero{0.f, 0.f, 0.f, 0.f};
      clearBufferfv_(GL_COLOR, 0, kClearZero.data());
      previousBlend_ = -1;
      renderingHud_ = true;
      hudBounds_ = {width_, height_, 0, 0};
      for (const auto& item : hudSlice) std::visit([this](const auto& drawItem) { draw(drawItem); }, item);
      renderingHud_ = false;
      storeHudCache(hudSlice);
      hudCacheValid_ = true;
      gl_.BindFramebuffer(GL_FRAMEBUFFER, target_);
      previousBlend_ = -1;
    }

    if (hudBounds_[0] < hudBounds_[2] && hudBounds_[1] < hudBounds_[3]) {
      const Rect area{hudBounds_[0], hudBounds_[1], hudBounds_[2] - hudBounds_[0],
                      hudBounds_[3] - hudBounds_[1]};
      rect(area, Premult, Point, hudTexture_, area);
    }

    for (std::size_t i = hudEnd; i < layers.draws.size(); ++i)
      std::visit([this](const auto& item) { draw(item); }, layers.draws[i]);
    return true;
  }

  GLuint hardwareProgram_ = 0;
  bool hardwareValidated_ = false, hardwareBlitValidated_ = false;
  Uniforms hardwareUniforms_{};
  decltype(&::glEnable) enable_ = nullptr;
  PFNGLBLENDFUNCSEPARATEPROC blend_ = nullptr;
  PFNGLBLENDEQUATIONSEPARATEPROC equation_ = nullptr;
  PFNGLCLEARBUFFERFVPROC clearBufferfv_ = nullptr;
  int previousBlend_ = -1;
  GLuint targetColour_ = 0;
  GLuint hudTarget_ = 0, hudTexture_ = 0;
  int colourWidth_ = 0, colourHeight_ = 0, scratchWidth_ = 0, scratchHeight_ = 0;
  int hudWidth_ = 0, hudHeight_ = 0;
  bool snapshotReady_ = false, hudCacheValid_ = false, renderingHud_ = false;
  std::array<int, 4> hudBounds_{};
  std::vector<Rect> dirty_;
  std::vector<CachedHudKey> hudCacheKeys_;
  PFNGLTEXTUREBARRIERPROC textureBarrier_ = nullptr;
#endif
};

}  // namespace webo::app
