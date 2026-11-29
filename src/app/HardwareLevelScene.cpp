#define SDL_MAIN_HANDLED
#include "app/HardwareLevelScene.h"

#include "app/ActorOcclusion.h"
#include "app/ActorVisibility.h"
#include "app/HardwareSceneShaders.h"
#include "app/NativeGlApi.h"
#include "app/OpaqueSceneComparison.h"
#include "app/PresentationShaders.h"

#include <cstring>
#include <bit>
#include <cstddef>
#include <format>
#include <map>
#include <unordered_map>

namespace webo::app {
namespace {

#define HARDWARE_GL_FUNCTIONS(X) \
  X(Enable, decltype(&::glEnable)) \
  X(BlendFuncSeparate, PFNGLBLENDFUNCSEPARATEPROC) \
  X(DepthMask, decltype(&::glDepthMask)) \
  X(DepthFunc, decltype(&::glDepthFunc)) \
  X(Scissor, decltype(&::glScissor)) \
  X(DrawBuffers, PFNGLDRAWBUFFERSPROC) \
  X(ClearBufferfv, PFNGLCLEARBUFFERFVPROC) \
  X(ClearBufferuiv, PFNGLCLEARBUFFERUIVPROC) \
  X(BlitFramebuffer, PFNGLBLITFRAMEBUFFERPROC) \
  X(GenBuffers, PFNGLGENBUFFERSPROC) \
  X(DeleteBuffers, PFNGLDELETEBUFFERSPROC) \
  X(BindBuffer, PFNGLBINDBUFFERPROC) \
  X(BufferData, PFNGLBUFFERDATAPROC) \
  X(BufferSubData, PFNGLBUFFERSUBDATAPROC) \
  X(BindBufferBase, PFNGLBINDBUFFERBASEPROC) \
  X(GetUniformBlockIndex, PFNGLGETUNIFORMBLOCKINDEXPROC) \
  X(UniformBlockBinding, PFNGLUNIFORMBLOCKBINDINGPROC) \
  X(DrawElements, decltype(&::glDrawElements)) \
  X(DrawArraysInstanced, PFNGLDRAWARRAYSINSTANCEDPROC) \
  X(VertexAttribDivisor, PFNGLVERTEXATTRIBDIVISORPROC) \
  X(EnableVertexAttribArray, PFNGLENABLEVERTEXATTRIBARRAYPROC) \
  X(VertexAttribPointer, PFNGLVERTEXATTRIBPOINTERPROC) \
  X(GenSamplers, PFNGLGENSAMPLERSPROC) \
  X(DeleteSamplers, PFNGLDELETESAMPLERSPROC) \
  X(SamplerParameteri, PFNGLSAMPLERPARAMETERIPROC) \
  X(BindSampler, PFNGLBINDSAMPLERPROC) \
  X(GetUniformLocation, PFNGLGETUNIFORMLOCATIONPROC) \
  X(Uniform1i, PFNGLUNIFORM1IPROC) \
  X(Uniform1f, PFNGLUNIFORM1FPROC) \
  X(Uniform2f, PFNGLUNIFORM2FPROC) \
  X(Uniform3f, PFNGLUNIFORM3FPROC) \
  X(Uniform4f, PFNGLUNIFORM4FPROC) \
  X(Uniform4i, PFNGLUNIFORM4IPROC)

struct HardwareGl : GlFunctions {
#define DECLARE(name, type) type name = nullptr;
  HARDWARE_GL_FUNCTIONS(DECLARE)
#undef DECLARE

  std::expected<void, std::string> load() {
    if (auto loaded = GlFunctions::load(); !loaded) return loaded;
#define LOAD(name, type) \
    name = WEBO_GL_ENTRY(name, type); \
    if (!name) return std::unexpected("OpenGL entry point missing: gl" #name);
    HARDWARE_GL_FUNCTIONS(LOAD)
#undef LOAD
    return {};
  }
};
#undef HARDWARE_GL_FUNCTIONS

using Pass = LevelScenePass;
constexpr std::array kScenePasses{Pass::Primary, Pass::LegacyUnattributed, Pass::Tube,
    Pass::GadgetEffects, Pass::Pipes, Pass::Fluid, Pass::Secondary, Pass::CounterGates,
    Pass::ExplosionMarks, Pass::TeleportEffects};

struct Vertex {
  std::array<float, 4> position;
  std::array<float, 2> uv;
  std::array<float, 4> tint;
};

// Camera-built stream vertices quantize the tint to bytes: 28 B instead of 40 B per vertex.
struct StreamVertex {
  std::array<float, 4> position;
  std::array<float, 2> uv;
  std::array<std::uint8_t, 4> tint;
};

struct ResidentVertex {
  Vertex vertex;
  std::array<float, 4> peer0;
  std::array<float, 3> peer1, peer2;
  std::array<float, 4> plane;
  float node = -1.0f;  // Animated node slot, or -1 for world-space vertices
};

struct FluidVertex {
  std::array<float, 4> v0Base;
  std::array<float, 4> v0Off;
  std::array<float, 4> v0Amp;
  std::array<float, 3> v1Base;
  std::array<float, 4> v1Off;
  std::array<float, 3> v1Amp;
  std::array<float, 3> v2Base;
  std::array<float, 4> v2Off;
  std::array<float, 3> v2Amp;
  std::array<float, 4> uvAndMeta;
  std::array<float, 4> tint;
  std::array<float, 4> facingNormal;
};

struct ActorInstance {
  std::array<float, 4> world, frame, atlasUv, frameBox, state, tint, occlusion;
};

struct BrickUniforms {
  std::array<std::array<float, 4>, 8> corners;
  std::array<float, 4> packWorld, actorWorld, actorFrame, actorFlags, tintAndLift, uvBox, verticalDir;
};

enum Projection { Screen, PrimaryMesh, TubeQuad, PrimaryBillboard };

struct Material {
  GLuint texture;
  unsigned sampler;
  SceneDepthFunction depthFunction;
  bool depthWrite, pipeWrite, selectTextureAlpha;
  int alphaReference;
  GLenum sourceBlend, destinationBlend;
  bool blend;
  bool operator==(const Material&) const = default;
};

struct Batch {
  Material material;
  GLint first;
  GLsizei count;
  Projection projection = Screen;
  bool indexed = false;  // `first` counts elements of the stage's index buffer
};

struct Geometry {
  GLuint buffer = 0, vao = 0;
  std::vector<Batch> batches;
  std::shared_ptr<const void> key;
  float minimum = std::numeric_limits<float>::infinity();
  float maximum = -minimum;

  void include(float z) {
    minimum = std::min(minimum, z);
    maximum = std::max(maximum, z);
  }
};

struct WorldBounds {
  std::array<double, 3> low{}, high{};
  double billboardHalfWidth = 0;
  double meshBias = 0, tubeBias = 0;

  void include(const std::array<double, 3>& point) {
    for (int axis = 0; axis < 3; ++axis) {
      low[axis] = std::min(low[axis], point[axis]);
      high[axis] = std::max(high[axis], point[axis]);
    }
  }

  double maxDepth(const CameraBasis& camera, double meshScale, double billboardScale) const {
    const auto& m = camera.worldToView;
    double maximum = m[11];
    for (int axis = 0; axis < 3; ++axis) {
      const double component = m[axis * 3 + 2];
      maximum += component * (component < 0 ? low[axis] : high[axis]);
    }
    return maximum + std::max({meshBias / meshScale, tubeBias, billboardHalfWidth / billboardScale});
  }
};

struct TubePage {
  GLuint buffer = 0, indices = 0, vao = 0;
  std::size_t capacity, used = 0, indexCapacity = 0;
};

struct TubeCellDraw {
  std::size_t page = 0, slot = 0, capacity = 0;
  TubeScene::RouteTexture outer{}, inner{};
  GLuint outerImage = 0, innerImage = 0;
  std::vector<GLuint> insideIndices, leftIndices, rightIndices, centre0Indices, centre4Indices;
};

struct TubeBucketRun {
  std::size_t page = 0;
  GLuint image = 0;
  SceneAddress address = SceneAddress::Clamp;
  int filter = 0;
  std::size_t first = 0;
  GLsizei count = 0;
};

using CameraUniforms = std::array<std::array<float, 4>, 10>;

struct MeshUniforms {
  GLint viewport, depth, occlusion, textureAlpha, alpha, projection, centreSide, centreColumn;
};

class HardwareScene final : public HardwareLevelScene {
 public:
  explicit HardwareScene(GlProgramCache& programs) : programs_(programs) {}

  ~HardwareScene() override {
    if (!context_.ownsCurrent()) return;
    for (const auto& mesh : passes_) release(mesh);
    for (const auto& stage : residentStages_) {
      release(stage.geometry);
      if (stage.indices) gl_.DeleteBuffers(1, &stage.indices);
      if (stage.nodeTexture) gl_.DeleteTextures(1, &stage.nodeTexture);
    }
    release(fluidGeometry_);
    if (fluidStateTexture_) gl_.DeleteTextures(1, &fluidStateTexture_);
    if (actorInstanceVao_) gl_.DeleteVertexArrays(1, &actorInstanceVao_);
    if (actorInstanceBuffer_) gl_.DeleteBuffers(1, &actorInstanceBuffer_);
    if (particleInstanceVao_) gl_.DeleteVertexArrays(1, &particleInstanceVao_);
    if (particleInstanceBuffer_) gl_.DeleteBuffers(1, &particleInstanceBuffer_);
    if (brickBuffer_) gl_.DeleteBuffers(1, &brickBuffer_);
    if (spriteInstanceVao_) gl_.DeleteVertexArrays(1, &spriteInstanceVao_);
    if (spriteInstanceBuffer_) gl_.DeleteBuffers(1, &spriteInstanceBuffer_);
    for (const auto& pass : quadPasses_) release(pass.geometry);
    release(effect_);
    for (const auto& page : tubePages_) {
      gl_.DeleteVertexArrays(1, &page.vao);
      gl_.DeleteBuffers(1, &page.buffer);
      gl_.DeleteBuffers(1, &page.indices);
    }
    if (cameraBuffer_) gl_.DeleteBuffers(1, &cameraBuffer_);
    for (const auto& [key, name] : textures_) gl_.DeleteTextures(1, &name);
    gl_.DeleteTextures(images_.size(), images_.data());
    gl_.DeleteSamplers(samplers_.size(), samplers_.data());
    gl_.DeleteFramebuffers(targets_.size(), targets_.data());
    if (emptyVao_) gl_.DeleteVertexArrays(1, &emptyVao_);
  }

  std::expected<void, std::string> start() {
    if (!context_.current()) return std::unexpected("hardware scene requires a current context");
    if (auto loaded = gl_.load(); !loaded) return loaded;
    auto mesh = link(kHardwareMeshVertex, kHardwareMeshFragment);
    if (!mesh) return std::unexpected(mesh.error());
    meshProgram_ = *mesh;
    mesh_ = meshUniforms(meshProgram_);
    auto resident = link(kHardwareResidentMeshVertex, kHardwareMeshFragment);
    if (!resident) return std::unexpected(resident.error());
    residentProgram_ = *resident;
    residentMesh_ = meshUniforms(residentProgram_);
    gl_.UniformBlockBinding(residentProgram_, gl_.GetUniformBlockIndex(residentProgram_, "Camera"), 0);
    gl_.UseProgram(residentProgram_);
    gl_.Uniform1i(gl_.GetUniformLocation(residentProgram_, "nodeMatrices"), 2);
    auto sprites = link(kHardwareSpriteInstanceVertex, kHardwareMeshFragment);
    if (!sprites) return std::unexpected(sprites.error());
    spriteInstanceProgram_ = *sprites;
    spriteInstance_ = meshUniforms(spriteInstanceProgram_);
    gl_.UniformBlockBinding(spriteInstanceProgram_, gl_.GetUniformBlockIndex(spriteInstanceProgram_, "Camera"), 0);
    gl_.UseProgram(spriteInstanceProgram_);
    gl_.Uniform1i(gl_.GetUniformLocation(spriteInstanceProgram_, "nodeMatrices"), 2);
    gl_.GenBuffers(1, &spriteInstanceBuffer_);
    gl_.GenVertexArrays(1, &spriteInstanceVao_);
    gl_.BindVertexArray(spriteInstanceVao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, spriteInstanceBuffer_);
    for (GLuint i = 0; i < 3; ++i) {
      gl_.EnableVertexAttribArray(i);
      gl_.VertexAttribDivisor(i, 1);
    }
    gl_.GenBuffers(1, &cameraBuffer_);
    gl_.BindBuffer(GL_UNIFORM_BUFFER, cameraBuffer_);
    gl_.BufferData(GL_UNIFORM_BUFFER, sizeof(CameraUniforms), nullptr, GL_DYNAMIC_DRAW);
    // Core scene/actor shaders compile here; fluid, sky, visibility and brick
    // compile on first reach so levels without them avoid unused links.
    if (auto sprites = startSprites(); !sprites) return sprites;

    gl_.GenTextures(images_.size(), images_.data());
    gl_.GenFramebuffers(targets_.size(), targets_.data());
    gl_.GenVertexArrays(1, &emptyVao_);
    gl_.GenSamplers(samplers_.size(), samplers_.data());
    for (unsigned i = 0; i < samplers_.size(); ++i) {
      const auto filter = i & 1 ? GL_LINEAR : GL_NEAREST;
      const auto address = i & 2 ? GL_REPEAT : GL_CLAMP_TO_EDGE;
      gl_.SamplerParameteri(samplers_[i], GL_TEXTURE_MIN_FILTER, filter);
      gl_.SamplerParameteri(samplers_[i], GL_TEXTURE_MAG_FILTER, filter);
      gl_.SamplerParameteri(samplers_[i], GL_TEXTURE_WRAP_S, address);
      gl_.SamplerParameteri(samplers_[i], GL_TEXTURE_WRAP_T, address);
    }
    gl_.ActiveTexture(GL_TEXTURE0);
    constexpr std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    textureImage(images_[White], 1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, white.data());
    return status("initialize hardware scene");
  }

  GlSceneImage image() const override {
    return {images_[colour_], images_[SceneDepth], width_, height_, false, 0, true,
            minimum_, scale_};
  }

  std::expected<void, std::string> draw(const PreparedLevelScene& frame) override {
    if (!context_.current()) return std::unexpected("hardware scene lost its OpenGL context");
    if ((!frame.tube && !frame.residentTube) || std::ranges::find(frame.passes, Pass::Tube) == frame.passes.end())
      return std::unexpected("hardware scene requires the ordinary tube pass");
    struct Restore {
      HardwareScene& scene;
      ~Restore() { scene.end(); }
    } restore{*this};
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const int targetWidth = frame.layout.portrait() ? frame.layout.width() : frame.camera.width;
    const int targetHeight = frame.layout.portrait() ? frame.layout.height() : frame.camera.height;
    if (targetWidth != width_ || targetHeight != height_) {
      if (auto allocated = resize(targetWidth, targetHeight); !allocated) return allocated;
    }
    const bool hasFluidGeometry = !frame.fluid.draws.empty() ||
        (frame.residentFluid && !frame.residentFluid->triangles.empty());
    const bool hasFluidDraws = !frame.fluid.draws.empty() ||
        (frame.residentFluid && !frame.residentFluid->triangles.empty() && frame.hasResidentFluidState);
    const bool hasBlueSky = std::ranges::find(frame.passes, Pass::BlueSky) != frame.passes.end();
    const bool hasActors = !frame.actors.draws.empty() &&
        std::ranges::find(frame.passes, Pass::Actors) != frame.passes.end();
    const bool hasBricks = std::ranges::any_of(frame.actors.draws, [](const auto& actor) {
      return actor.hasAttachment || !actor.attachment.empty();
    });
    const bool hasParticles = !frame.particles.draws.empty();
    colour_ = SceneColour;
    if (warm_) {
      if (auto warmed = warmUp(hasFluidDraws, hasBlueSky, hasBricks); !warmed) return warmed;
      warm_ = false;
    }
    prepare(frame);
    if (hasFluidGeometry && !fluidProgram_) {
      if (auto fluidReady = startFluid(); !fluidReady) return fluidReady;
    }
    if (hasBlueSky && !skyProgram_) {
      if (auto skyReady = startSky(); !skyReady) return skyReady;
    }
    if (hasFluidDraws && !visibilityProgram_) {
      if (auto visReady = startVisibility(); !visReady) return visReady;
    }
    if (hasBricks && !brickProgram_) {
      if (auto brickReady = startBrick(); !brickReady) return brickReady;
    }
    if (!drowningProgramWarmed_ && hasFluidDraws) warmDrowning(frame);
    if (hasActors || hasParticles) {
      if (auto effects = prepareEffects(frame.actors); !effects) return effects;
    }
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
    attachSceneColour();
    viewport();
    gl_.Enable(GL_DEPTH_TEST);
    gl_.Disable(GL_BLEND);
    gl_.DepthMask(GL_TRUE);
    if (frame.hasPipes) {
      gl_.DrawBuffers(2, kColourAndPipe.data());
      gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
      gl_.ClearBufferuiv(GL_COLOR, 1, kClearPipe.data());
    } else {
      gl_.DrawBuffers(1, &kColourOnly);
      gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
    }
    gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    const bool fluid = frame.hasFluidDrowning && hasFluidDraws;
    for (const auto pass : frame.passes) {
      switch (pass) {
        case Pass::BlueSky:
          if (auto sky = fillSky(); !sky) return sky;
          break;
        case Pass::Tube:
          if (frame.residentTube) drawResidentTube(frame.camera, *frame.residentTube);
          else drawGeometry(geometry(pass));
          break;
        case Pass::Actors:
          if (hasActors) {
            if (auto drawn = drawActors(frame.camera, frame.actors, fluid); !drawn) return drawn;
          }
          break;
        case Pass::Particles:
          if (hasParticles) drawParticles(frame.camera, frame.particles);
          break;
        case Pass::TeleportEffects:
          if (!geometry(pass).batches.empty() || !residentStages_[3].geometry.batches.empty()) {
            gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
            attachSceneColour();
            drawGeometry(residentStages_[3].geometry, actorDepthReady_ ? images_[ActorDepthImage] : 0, false,
                         residentStages_[3].nodeTexture);
            drawGeometry(geometry(pass), actorDepthReady_ ? images_[ActorDepthImage] : 0);
          }
          break;
        case Pass::Fluid:
          if (fluid) {
            if (auto ready = prepareFluidDepth(); !ready) return ready;
            snapshotDepth(BeforeFluid);
          }
          if (frame.residentFluid) drawFluid();
          else drawGeometry(geometry(pass));
          if (fluid) snapshotDepth(AfterFluid);
          break;
        case Pass::CompleteDrowningDepth:
          // The sprite samples pre-fluid depth only where the scene's last
          // depth write still belongs to the fluid pass.
          break;
        case Pass::Secondary:
          if (secondaryResident_) drawSecondary();
          else drawGeometry(geometry(pass));
          break;
        default:
          if (pass == Pass::CounterGates || pass == Pass::ExplosionMarks)
            drawGeometry(quadPasses_[pass == Pass::CounterGates ? 0 : 1].geometry);
          if (std::getenv("WEBO_QUAD_DEBUG") && pass == Pass::ExplosionMarks) std::fprintf(stderr, "DBGDRAW batches %zu err %x\n", quadPasses_[1].geometry.batches.size(), unsigned(gl_.GetError()));
          if (pass == Pass::LegacyUnattributed || pass == Pass::GadgetEffects || pass == Pass::Pipes)
            drawGeometry(residentStages_[stageSlot(pass)].geometry, 0, pass == Pass::Pipes,
                         residentStages_[stageSlot(pass)].nodeTexture);
          drawGeometry(geometry(pass), 0, pass == Pass::Pipes);
          break;
      }
    }
    if (drawValidated_) return {};
    drawValidated_ = true;
    return status("draw hardware scene");
  }

 private:
  enum ImageSlot {
    SceneColour, SceneDepth, Pipe, ActorDepthImage, CarriedColour, CarriedDepth, Before, After,
    SkyColour, White, Rings, Collision, StreamAtlas, ProbeCoverage, ProbeVisible, ImageCount
  };
  enum Target { Scene, Actors, Brick, BeforeFluid, AfterFluid, Sky, Probe, Visibility, TargetCount };
  enum class SpriteMode { Body, Drowning, Bubble, Origin, Axe, DrowningProbe };
  static constexpr std::array<GLenum, 2> kColourAndPipe{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  static constexpr GLenum kColourOnly = GL_COLOR_ATTACHMENT0;
  static constexpr std::array<float, 4> kBlack{0, 0, 0, 1};
  static constexpr std::array<float, 4> kClear{1, 1, 1, 1};
  static constexpr std::array<GLuint, 4> kClearPipe{std::bit_cast<GLuint>(1.0f)};

  std::expected<GLuint, std::string> link(std::string_view vs, std::string_view fs) {
    return programs_.link(presentationShader(kSceneShaderDialect, vs),
                          presentationShader(kSceneShaderDialect, fs));
  }

  GLint location(GLuint program, const char* name) const { return gl_.GetUniformLocation(program, name); }

  MeshUniforms meshUniforms(GLuint program) const {
    gl_.UseProgram(program);
    const auto m = [&](const char* name) { return location(program, name); };
    gl_.Uniform1i(m("surfaceImage"), 0);
    gl_.Uniform1i(m("occlusionDepth"), 1);
    return {m("viewportScale"), m("depthMap"), m("checkOcclusion"), m("selectTextureAlpha"),
            m("alphaReference"), m("projectionKind"), m("centreSide"), m("centreColumn")};
  }

  std::expected<void, std::string> status(const char* message) const {
    const GLenum error = gl_.GetError();
#ifndef __EMSCRIPTEN__
    if (error == GL_CONTEXT_LOST) return std::unexpected(kNativeGlContextLost);
#endif
    if (error != GL_NO_ERROR) return std::unexpected(std::format("{} (GL 0x{:x})", message, error));
    return {};
  }

  void viewport() const { gl_.Viewport(0, 0, width_, height_); }

  void bind(int unit, GLuint image) const {
    gl_.ActiveTexture(GL_TEXTURE0 + unit);
    gl_.BindTexture(GL_TEXTURE_2D, image);
  }

  void textureImage(GLuint name, int width, int height, GLint internal, GLenum layout,
                    GLenum type, const void* data = nullptr) const {
    gl_.BindTexture(GL_TEXTURE_2D, name);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl_.TexImage2D(GL_TEXTURE_2D, 0, internal, width, height, 0, layout, type, data);
  }

  GLuint texture(const void* key, int width, int height, bool rgba, const std::uint8_t* bytes) {
    auto [entry, created] = textures_.try_emplace(key, 0);
    if (created) {
      gl_.GenTextures(1, &entry->second);
      textureImage(entry->second, width, height, rgba ? GL_RGBA8 : GL_RGB8,
                   rgba ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE, bytes);
      profile::glUpload(std::size_t(width) * height * (rgba ? 4 : 3));
    }
    return entry->second;
  }

  void attach(GLenum attachment, ImageSlot image) const {
    gl_.FramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, images_[image], 0);
  }

  void attachSceneColour() {
    if (sceneColour_ != colour_) {
      attach(GL_COLOR_ATTACHMENT0, colour_);
      sceneColour_ = colour_;
    }
  }

  void attachActorsColour() {
    if (actorsColour_ != colour_) {
      attach(GL_COLOR_ATTACHMENT0, colour_);
      actorsColour_ = colour_;
    }
  }

  bool complete() const { return gl_.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; }

  void allocate(ImageSlot image, GLint internal, GLenum layout, GLenum type) const {
    textureImage(images_[image], width_, height_, internal, layout, type);
  }

  void allocateDepth(ImageSlot image) const {
    allocate(image, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT);
  }

  std::expected<void, std::string> resize(int width, int height) {
    width_ = width;
    height_ = height;
    fluidDepthReady_ = skyReady_ = brickReady_ = actorsReady_ = probeReady_ = false;
    drowningProgramWarmed_ = false;
    warm_ = true;
    sceneColour_ = SceneColour;
    actorsColour_ = ImageCount;
    allocate(SceneColour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    allocateDepth(SceneDepth);
    // Unsigned integer attachments bypass blending, while the scene colour
    // attachment still follows the material's blend state. Preserve float bits.
    allocate(Pipe, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT);
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
    attach(GL_COLOR_ATTACHMENT0, SceneColour);
    attach(GL_COLOR_ATTACHMENT1, Pipe);
    attach(GL_DEPTH_ATTACHMENT, SceneDepth);
    if (!complete()) return std::unexpected("hardware scenery framebuffer is incomplete");
    gl_.DrawBuffers(2, kColourAndPipe.data());
    gl_.ClearBufferuiv(GL_COLOR, 1, kClearPipe.data());
    gl_.DrawBuffers(1, &kColourOnly);
    return {};
  }

  // Allocates and touches targets reachable in the current level once per size, so a drowning,
  // carried brick, blue sky or particle batch never pays for driver allocation mid-play.
  std::expected<void, std::string> warmUp(bool needFluid, bool needSky, bool needBricks) {
    if (needFluid) {
      if (auto ready = prepareFluidDepth(); !ready) return ready;
    }
    if (needSky) {
      if (auto ready = prepareSky(); !ready) return ready;
    }
    if (auto ready = prepareEffects({}, needBricks, needFluid); !ready) return ready;
    gl_.Disable(GL_SCISSOR_TEST);
    gl_.DepthMask(GL_TRUE);
    if (needSky) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Sky]);
      gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
    }
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Actors]);
    gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
    gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    if (needBricks) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Brick]);
      gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
      gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    }
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
    attachSceneColour();
    gl_.DrawBuffers(1, &kColourOnly);
    gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
    gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    if (needFluid) {
      snapshotDepth(BeforeFluid);
      snapshotDepth(AfterFluid);
    }
    {
      startActors();
      reset(effect_);
      vertices_.assign(3, StreamVertex{{0, 0, 0, 1}, {0, 0}, {0, 0, 0, 0}});
      effect_.batches.push_back({materialFor({}, images_[White]), 0, 3, Screen});
      upload(effect_, GL_STREAM_DRAW);
      drawGeometry(effect_, images_[SceneDepth]);
      reset(effect_);
      gl_.ClearBufferfv(GL_COLOR, 0, kBlack.data());
      gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
      actorDepthReady_ = false;
    }
    return {};
  }

  std::expected<void, std::string> prepareSky() {
    if (skyReady_) return {};
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Sky]);
    allocate(SkyColour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
    attach(GL_COLOR_ATTACHMENT0, SkyColour);
    if (!complete()) return std::unexpected("hardware sky framebuffer is incomplete");
    skyReady_ = true;
    return {};
  }

  std::expected<void, std::string> prepareFluidDepth() {
    if (fluidDepthReady_) return {};
    gl_.ActiveTexture(GL_TEXTURE0);
    for (const auto& [target, image] : {std::pair{BeforeFluid, Before}, std::pair{AfterFluid, After}}) {
      allocateDepth(image);
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[target]);
      attach(GL_DEPTH_ATTACHMENT, image);
      gl_.DrawBuffers(0, nullptr);
      gl_.ReadBuffer(GL_NONE);
      if (!complete()) return std::unexpected("hardware fluid depth framebuffer is incomplete");
    }
    fluidDepthReady_ = true;
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
    return {};
  }

  void snapshotDepth(Target target) const {
    gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, targets_[target]);
    gl_.BlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, targets_[Scene]);
  }

  Geometry& geometry(Pass pass) { return passes_[std::size_t(pass)]; }

  Material materialFor(const SceneRasterOptions& state, GLuint image, bool writePipe = false) const {
    constexpr std::array<GLenum, 3> factors{GL_ONE, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
    return {image,
        unsigned(state.filter == SceneFilter::Linear) + 2u * unsigned(state.address == SceneAddress::Wrap),
        state.depthFunction, state.depthWrite, writePipe,
        state.alphaOperation == SceneAlphaOperation::SelectTexture,
        state.alphaFunction == SceneAlphaFunction::StrictGreater ? int(state.alphaReference) : -1,
        factors[std::size_t(state.sourceBlend)], factors[std::size_t(state.destinationBlend)], state.blendEnabled};
  }

  static std::uint8_t quantize(double unit) {
    return std::uint8_t(std::lround(std::clamp(unit, 0.0, 1.0) * 255.0));
  }

  void append(Geometry& geometry, const OpaqueDraw& draw, bool pipe) {
    const auto& state = draw.material;
    const auto& v = draw.vertices;
    if (std::ranges::any_of(v, [](const SceneRasterVertex& corner) { return !(corner.rhw > 0.0); }))
      return;
    GLuint image = images_[White];
    if (draw.tube) {
      const auto* tile = draw.tube->texture;
      image = texture(tile, tile->width, tile->height, false, tile->rgb.data());
    } else if (const auto* surface = draw.backdrop) {
      image = texture(surface, surface->width, surface->height, true, surface->rgba.data());
    }
    const auto material = materialFor(state, image, pipe && state.depthWrite && !draw.sprite);
    if (geometry.batches.empty() || geometry.batches.back().material != material)
      geometry.batches.push_back({material, GLint(vertices_.size()), 0});
    geometry.batches.back().count += 3;
    for (const auto& p : v) {
      const auto& tint = state.shade == SceneShade::Flat ? v.front().diffuse : p.diffuse;
      const double divisor = draw.tube ? 1.0 : 255.0;
      geometry.include(float(p.screenZ));
      vertices_.push_back({
          {float(p.screenX + (0.5 - state.sampleOffsetX)), float(p.screenY + (0.5 - state.sampleOffsetY)),
           float(p.screenZ), float(p.rhw)},
          {float(p.u), float(p.v)},
          {quantize(tint[0] / divisor), quantize(tint[1] / divisor),
           quantize(tint[2] / divisor), quantize(tint[3] / divisor)}});
    }
  }

  void append(Geometry& geometry, const PreparedSceneTriangle& t, bool pipe = false, bool sprite = false) {
    // Pipes publish only accepted mesh depth. Sprite submissions share the
    // same draw stream but do not write that auxiliary depth.
    append(geometry, {t.vertices, t.material, t.texture, nullptr, 0, 0, {}, {}}, pipe && !sprite);
  }

  void reset(Geometry& geometry) {
    geometry.batches.clear();
    geometry.minimum = std::numeric_limits<float>::infinity();
    geometry.maximum = -geometry.minimum;
    vertices_.clear();
  }

  static profile::GeometryUpload uploadCategory(Pass pass) {
    switch (pass) {
      case Pass::GadgetEffects: return profile::GadgetGeometry;
      case Pass::Pipes: return profile::PipeGeometry;
      case Pass::Fluid: return profile::FluidGeometry;
      case Pass::Secondary: return profile::SecondaryGeometry;
      case Pass::CounterGates: return profile::CounterGateGeometry;
      case Pass::ExplosionMarks: return profile::DecalGeometry;
      case Pass::TeleportEffects: return profile::TeleportGeometry;
      case Pass::Primary: return profile::PrimaryGeometry;
      case Pass::Tube: return profile::TubeGeometry;
      case Pass::Actors: return profile::ActorGeometry;
      default: return profile::LegacyGeometry;
    }
  }

  void upload(Geometry& geometry, GLenum usage, Pass pass = Pass::Actors) {
    if (vertices_.empty()) return;
    if (!geometry.buffer) {
      gl_.GenBuffers(1, &geometry.buffer);
      gl_.GenVertexArrays(1, &geometry.vao);
      gl_.BindVertexArray(geometry.vao);
      gl_.BindBuffer(GL_ARRAY_BUFFER, geometry.buffer);
      gl_.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(StreamVertex),
                              reinterpret_cast<const void*>(offsetof(StreamVertex, position)));
      gl_.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(StreamVertex),
                              reinterpret_cast<const void*>(offsetof(StreamVertex, uv)));
      gl_.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(StreamVertex),
                              reinterpret_cast<const void*>(offsetof(StreamVertex, tint)));
      for (GLuint i = 0; i < 3; ++i) gl_.EnableVertexAttribArray(i);
    } else {
      gl_.BindBuffer(GL_ARRAY_BUFFER, geometry.buffer);
    }
    const auto bytes = vertices_.size() * sizeof(StreamVertex);
    gl_.BufferData(GL_ARRAY_BUFFER, bytes, vertices_.data(), usage);
    profile::glGeometryUpload(uploadCategory(pass), bytes);
  }

  void release(const Geometry& geometry) {
    if (geometry.vao) gl_.DeleteVertexArrays(1, &geometry.vao);
    if (geometry.buffer) gl_.DeleteBuffers(1, &geometry.buffer);
  }

  void residentAttributes(GLuint vao, GLuint buffer) const {
    gl_.BindVertexArray(vao);
    gl_.BindBuffer(GL_ARRAY_BUFFER, buffer);
    const auto attribute = [&](GLuint index, GLint components, std::size_t offset) {
      gl_.EnableVertexAttribArray(index);
      gl_.VertexAttribPointer(index, components, GL_FLOAT, GL_FALSE, sizeof(ResidentVertex),
                              reinterpret_cast<const void*>(offset));
    };
    attribute(0, 4, offsetof(ResidentVertex, vertex) + offsetof(Vertex, position));
    attribute(1, 2, offsetof(ResidentVertex, vertex) + offsetof(Vertex, uv));
    attribute(2, 4, offsetof(ResidentVertex, vertex) + offsetof(Vertex, tint));
    attribute(3, 4, offsetof(ResidentVertex, peer0));
    attribute(4, 3, offsetof(ResidentVertex, peer1));
    attribute(5, 3, offsetof(ResidentVertex, peer2));
    attribute(6, 4, offsetof(ResidentVertex, plane));
    attribute(7, 1, offsetof(ResidentVertex, node));
  }

  static std::array<float, 3> xyz(const std::array<double, 3>& point) {
    return {float(point[0]), float(point[1]), float(point[2])};
  }

  // Pack world-space triangles into resident vertices and material batches.
  void packResident(Geometry& mesh, std::vector<ResidentVertex>& out,
                    std::span<const ResidentPrimaryTriangle> triangles, bool pipe = false) {
    out.reserve(triangles.size() * 3);
    for (const auto& triangle : triangles) {
      const auto* surface = triangle.texture;
      const auto image = texture(surface, surface->width, surface->height, true, surface->rgba.data());
      const auto material = materialFor(triangle.material, image, pipe && triangle.material.depthWrite);
      const auto projection = triangle.billboard ? PrimaryBillboard : PrimaryMesh;
      if (mesh.batches.empty() || mesh.batches.back().material != material ||
          mesh.batches.back().projection != projection)
        mesh.batches.push_back({material, GLint(out.size()), 0, projection});
      mesh.batches.back().count += 3;
      for (std::size_t i = 0; i < triangle.corners.size(); ++i) {
        const auto& corner = triangle.corners[i];
        const auto pos = xyz(corner.world);
        const auto first = xyz(triangle.corners[(i + 1) % 3].world);
        const auto second = xyz(triangle.corners[(i + 2) % 3].world);
        const auto& rgba = triangle.material.shade == SceneShade::Flat ? triangle.corners[0].tint : corner.tint;
        ResidentVertex draw{
            {{pos[0], pos[1], pos[2], float(triangle.projectionBias)},
             {float(corner.uv[0]), float(corner.uv[1])},
             {float(rgba[0] / 255), float(rgba[1] / 255), float(rgba[2] / 255), float(rgba[3] / 255)}},
            {first[0], first[1], first[2], 0}, second, pos, {0, 0, 0, 1}};
        if (triangle.testFacing) {
          for (int axis = 0; axis < 4; ++axis) draw.plane[axis] = float(triangle.facingPlane[axis]);
        }
        draw.node = float(triangle.node);
        if (triangle.billboard) {
          const auto& [a, b, h] = triangle.billboard->halfExtents;
          const int slot = triangle.billboard->slots[i];
          const bool top = slot == 1 || slot == 2;
          draw.vertex.position[3] = float((slot < 2 ? -1 : 1) * (top ? b : a));
          draw.peer0 = {float(a), float(b), float(h), float(top)};
          residentBounds_.billboardHalfWidth = std::max({residentBounds_.billboardHalfWidth, std::abs(a), std::abs(b)});
        }
        residentBounds_.meshBias = std::max(residentBounds_.meshBias, std::abs(triangle.projectionBias));
        // Node-local corners are bounded per frame through their node matrices.
        if (triangle.node < 0) residentBounds_.include(corner.world);
        out.push_back(draw);
      }
    }
  }

  void prepareResidentPrimary(std::span<const ResidentPrimaryTriangle> triangles) {
    auto& mesh = geometry(Pass::Primary);
    gl_.GenBuffers(1, &mesh.buffer);
    gl_.GenVertexArrays(1, &mesh.vao);
    residentAttributes(mesh.vao, mesh.buffer);
    packResident(mesh, residentVertices_, triangles);
    const auto bytes = residentVertices_.size() * sizeof(ResidentVertex);
    gl_.BufferData(GL_ARRAY_BUFFER, bytes, residentVertices_.data(), GL_STATIC_DRAW);
    profile::glGeometryUpload(profile::PrimaryGeometry, bytes);
    residentVertices_.clear();
  }

  // Resident mesh stages keep world-space triangles on the GPU. A new
  // generation repacks them, and only the byte range that differs from the
  // previous contents is uploaded. Camera moves never reach this path.
  static std::size_t stageSlot(Pass pass) {
    switch (pass) {
      case Pass::LegacyUnattributed: return 0;
      case Pass::GadgetEffects: return 1;
      case Pass::Pipes: return 2;
      case Pass::Secondary: return 4;
      default: return 3;
    }
  }

  // Five RGBA32F texels per animated node: three basis rows, translation and
  // visibility, then the eye in node space. The texture is replaced only when a
  // pose changes, and the node-local bounds extend the depth range.
  void syncResidentNodes(std::size_t slot, const ResidentStageMeshes& meshes,
                         const std::vector<ResidentNode>& nodes) {
    auto& stage = residentStages_[slot];
    if (nodes.empty() || nodes.size() != meshes.nodeBounds.size()) return;
    auto& data = nodeDataScratch_;
    data.clear();
    data.reserve(nodes.size() * 24);
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      const auto& node = nodes[i];
      for (int row = 0; row < 3; ++row)
        data.insert(data.end(), {float(node.world[3 * row]), float(node.world[3 * row + 1]),
                                 float(node.world[3 * row + 2]), 0.0f});
      data.insert(data.end(), {float(node.world[9]), float(node.world[10]), float(node.world[11]),
                               node.visible ? 1.0f : 0.0f});
      data.insert(data.end(), {0.0f, 0.0f, 0.0f, 0.0f});  // The shader derives the node-space eye from the camera
      data.insert(data.end(), {float(node.uvOffset[0]), float(node.uvOffset[1]), 0.0f, 0.0f});
      const auto& box = meshes.nodeBounds[i];
      if (!node.visible || box[0] > box[3]) continue;
      for (int corner = 0; corner < 8; ++corner) {
        std::array<double, 3> local{box[(corner & 1) ? 3 : 0], box[(corner & 2) ? 4 : 1], box[(corner & 4) ? 5 : 2]};
        std::array<double, 3> world{node.world[9], node.world[10], node.world[11]};
        for (int axis = 0; axis < 3; ++axis)
          for (int row = 0; row < 3; ++row) world[axis] += local[row] * node.world[3 * row + axis];
        residentBounds_.include(world);
      }
    }
    if (data == stage.nodeData) return;
    constexpr std::size_t rowFloats = 24;
    if (stage.nodeTexture && stage.nodeData.size() == data.size()) {
      // Same node count: upload only the rows whose pose changed.
      gl_.BindTexture(GL_TEXTURE_2D, stage.nodeTexture);
      std::size_t bytes = 0;
      for (std::size_t row = 0; row < nodes.size();) {
        const auto* now = data.data() + row * rowFloats;
        if (std::equal(now, now + rowFloats, stage.nodeData.data() + row * rowFloats)) { ++row; continue; }
        std::size_t end = row + 1;
        while (end < nodes.size() && !std::equal(data.data() + end * rowFloats, data.data() + (end + 1) * rowFloats,
                                                 stage.nodeData.data() + end * rowFloats)) ++end;
        gl_.TexSubImage2D(GL_TEXTURE_2D, 0, 0, int(row), 6, int(end - row), GL_RGBA, GL_FLOAT, now);
        bytes += (end - row) * rowFloats * sizeof(float);
        row = end;
      }
      gl_.BindTexture(GL_TEXTURE_2D, 0);
      profile::glGeometryUpload(profile::PoseTexture, bytes);
    } else {
      if (!stage.nodeTexture) gl_.GenTextures(1, &stage.nodeTexture);
      textureImage(stage.nodeTexture, 6, int(nodes.size()), GL_RGBA32F, GL_RGBA, GL_FLOAT, data.data());
      gl_.BindTexture(GL_TEXTURE_2D, 0);
      profile::glGeometryUpload(profile::PoseTexture, data.size() * sizeof(float));
    }
    stage.nodeData.swap(data);
  }

  void syncResidentStage(std::size_t slot, const ResidentStageMeshes& meshes) {
    auto& stage = residentStages_[slot];
    if (stage.generation == meshes.generation) return;
    stage.generation = meshes.generation;
    constexpr std::array passes{Pass::LegacyUnattributed, Pass::GadgetEffects, Pass::Pipes, Pass::TeleportEffects,
                                Pass::Secondary};
    const auto pass = passes[slot];
    auto& mesh = stage.geometry;
    mesh.batches.clear();
    std::vector<ResidentVertex> vertices;
    packResident(mesh, vertices, meshes.triangles, pass == Pass::Pipes);
    if (!mesh.buffer) {
      gl_.GenBuffers(1, &mesh.buffer);
      gl_.GenVertexArrays(1, &mesh.vao);
      residentAttributes(mesh.vao, mesh.buffer);
    } else {
      gl_.BindBuffer(GL_ARRAY_BUFFER, mesh.buffer);
    }
    static_assert(std::is_trivially_copyable_v<ResidentVertex>);
    const auto bytes = [](const std::vector<ResidentVertex>& v) {
      return std::as_bytes(std::span(v));
    };
    const auto next = bytes(vertices), old = bytes(stage.vertices);
    if (vertices.size() != stage.vertices.size() || vertices.size() > stage.capacity) {
      stage.capacity = std::max<std::size_t>(vertices.size(), 1);
      gl_.BufferData(GL_ARRAY_BUFFER, stage.capacity * sizeof(ResidentVertex), nullptr, GL_DYNAMIC_DRAW);
      if (!vertices.empty()) gl_.BufferSubData(GL_ARRAY_BUFFER, 0, next.size(), vertices.data());
      profile::glGeometryUpload(uploadCategory(pass), next.size());
    } else {
      // Upload each run of changed triangles, joining runs closer than a page.
      constexpr std::size_t triangle = 3 * sizeof(ResidentVertex), gap = 4096;
      const auto changed = [&](std::size_t t) {
        return std::memcmp(next.data() + t * triangle, old.data() + t * triangle, triangle) != 0;
      };
      const std::size_t count = vertices.size() / 3;
      for (std::size_t t = 0; t < count;) {
        if (!changed(t)) { ++t; continue; }
        std::size_t end = t + 1, probe = end;
        while (probe < count && (probe - end) * triangle < gap) {
          if (changed(probe)) end = probe + 1;
          ++probe;
        }
        gl_.BufferSubData(GL_ARRAY_BUFFER, t * triangle, (end - t) * triangle, vertices.data() + t * 3);
        profile::glGeometryUpload(uploadCategory(pass), (end - t) * triangle);
        t = end;
      }
    }
    stage.vertices = std::move(vertices);
    for (const auto& [node, sprite] : meshes.sprites)
      residentBounds_.billboardHalfWidth = std::max({residentBounds_.billboardHalfWidth,
          std::abs(sprite.halfExtents[0]), std::abs(sprite.halfExtents[1])});
    if (slot == 4) {
      stage.triangleBatch.assign(stage.vertices.size() / 3, 0);
      for (std::size_t b = 0; b < mesh.batches.size(); ++b)
        for (GLint v = mesh.batches[b].first; v < mesh.batches[b].first + mesh.batches[b].count; v += 3)
          stage.triangleBatch[std::size_t(v) / 3] = std::uint32_t(b);
      stage.indexData.clear();
    }
  }

  // Secondary draws its resident meshes through an index list in dispatch order,
  // interleaved with the camera built billboards and sprites. The list is the only
  // per-frame mesh data and is uploaded when the order or the visible set changes.
  void buildSecondarySteps(const PreparedLevelScene& frame, const std::vector<GLint>& starts) {
    auto& stage = residentStages_[4];
    const auto& meshes = *frame.residentStages[4];
    secondarySteps_.clear();
    secondaryIndices_.clear();
    spriteInstances_.clear();
    std::size_t cpuDone = 0;
    const auto flush = [&](std::size_t upTo) {
      upTo = std::min(upTo, starts.size() - 1);
      if (upTo <= cpuDone) return;
      if (starts[upTo] > starts[cpuDone])
        secondarySteps_.push_back({0, starts[cpuDone], starts[upTo] - starts[cpuDone], 0});
      cpuDone = upTo;
    };
    for (const auto& item : frame.secondary.residentOrder) {
      flush(item.cpuDraws);
      if (item.sprite) {
        const auto& sprite = frame.secondary.residentSprites[item.spriteIndex];
        const auto slot = meshes.sprites.find(sprite.node);
        if (slot == meshes.sprites.end() || !sprite.texture) continue;
        const auto image = texture(sprite.texture, sprite.texture->width, sprite.texture->height, true,
                                   sprite.texture->rgba.data());
        const auto material = materialFor(sprite.state, image);
        const auto& half = slot->second.halfExtents;
        if (secondarySteps_.empty() || secondarySteps_.back().kind != 2 || secondarySteps_.back().material != material)
          secondarySteps_.push_back({2, GLint(spriteInstances_.size()), 0, 0, material});
        ++secondarySteps_.back().count;
        spriteInstances_.push_back({{float(slot->second.slot), float(half[0]), float(half[1]), float(half[2])},
                                    sprite.image, sprite.uv});
        continue;
      }
      const auto found = meshes.nodeRanges.find(item.node);
      if (found == meshes.nodeRanges.end()) continue;
      for (const auto& [first, count] : found->second) {
        for (std::uint32_t t = first; t < first + count && t < stage.triangleBatch.size(); ++t) {
          const auto batch = stage.triangleBatch[t];
          if (secondarySteps_.empty() || secondarySteps_.back().kind != 1 || secondarySteps_.back().batch != batch)
            secondarySteps_.push_back({1, GLint(secondaryIndices_.size()), 0, batch});
          secondarySteps_.back().count += 3;
          secondaryIndices_.insert(secondaryIndices_.end(), {3 * t, 3 * t + 1, 3 * t + 2});
        }
      }
    }
    flush(frame.secondary.draws.size());
    if (std::getenv("WEBO_SPRITE_DEBUG") && !spriteInstances_.empty() && spriteInstances_ != spriteInstanceData_)
      std::fprintf(stderr, "DBGSPRITE %zu\n", spriteInstances_.size());
    uploadSpriteInstances();
    if (secondaryIndices_ == stage.indexData) return;
    // 16-bit indices halve the per-frame list whenever the stage's vertices fit.
    secondaryIndexWide_ = stage.vertices.size() > 65535;
    const std::size_t width = secondaryIndexWide_ ? sizeof(GLuint) : sizeof(GLushort);
    const auto bytes = secondaryIndices_.size() * width;
    if (!secondaryIndexWide_) secondaryNarrowScratch_.assign(secondaryIndices_.begin(), secondaryIndices_.end());
    const void* source = secondaryIndexWide_ ? static_cast<const void*>(secondaryIndices_.data())
                                             : secondaryNarrowScratch_.data();
    if (!stage.indices) gl_.GenBuffers(1, &stage.indices);
    gl_.BindVertexArray(stage.geometry.vao);
    gl_.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, stage.indices);
    if (secondaryIndices_.size() > stage.indexCapacity) {
      stage.indexCapacity = std::bit_ceil(std::max<std::size_t>(secondaryIndices_.size(), 1024));
      gl_.BufferData(GL_ELEMENT_ARRAY_BUFFER, stage.indexCapacity * sizeof(GLuint), nullptr, GL_DYNAMIC_DRAW);
    }
    if (bytes) gl_.BufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, bytes, source);
    profile::glGeometryUpload(profile::SecondaryGeometry, bytes);
    stage.indexData = secondaryIndices_;
  }

  // Counter gates and explosion decals are camera-independent quads. The vertex shader projects them as tube
  // quads, so the buffer is replaced only when a gate digit changes or a decal appears, fades a step or expires.
  void syncQuads(std::size_t index, Pass pass, std::span<const ResidentQuad> quads) {
    auto& state = quadPasses_[index];
    if (std::getenv("WEBO_QUAD_DEBUG")) std::fprintf(stderr, "DBGQUAD %zu quads=%zu\n", index, quads.size());
    auto& mesh = state.geometry;
    mesh.batches.clear();
    std::vector<ResidentVertex> vertices;
    vertices.reserve(quads.size() * 6);
    for (const auto& quad : quads) {
      if (!quad.texture || quad.texture->rgba.empty()) continue;
      const auto image = texture(quad.texture, quad.texture->width, quad.texture->height, true,
                                 quad.texture->rgba.data());
      auto material = materialFor(quad.material, image);
      if (std::getenv("WEBO_QUAD_ALWAYS")) material.depthFunction = SceneDepthFunction::Always;
      if (mesh.batches.empty() || mesh.batches.back().material != material)
        mesh.batches.push_back({material, GLint(vertices.size()), 0, TubeQuad});
      mesh.batches.back().count += 6;
      residentBounds_.tubeBias = std::max(residentBounds_.tubeBias, quad.bias);
      std::array<std::array<float, 3>, 4> corners;
      for (int i = 0; i < 4; ++i) {
        corners[i] = xyz(quad.corners[i]);
        residentBounds_.include(quad.corners[i]);
      }
      const std::array<float, 4> tint{quad.tint[0] / 255.0f, quad.tint[1] / 255.0f, quad.tint[2] / 255.0f,
                                      quad.tint[3] / 255.0f};
      for (const auto ids : {std::array{0, 1, 2}, std::array{0, 2, 3}})
        for (const int id : ids) {
          const auto& p = corners[id];
          const auto& a = corners[(id + 1) % 4];
          vertices.push_back({{{p[0], p[1], p[2], float(quad.bias)},
                               {float(quad.uv[id][0]), float(quad.uv[id][1])}, tint},
                              {a[0], a[1], a[2], 0}, corners[(id + 2) % 4], corners[(id + 3) % 4], {}});
        }
    }
    const auto bytes = [](const std::vector<ResidentVertex>& v) { return std::as_bytes(std::span(v)); };
    const auto next = bytes(vertices), old = bytes(state.vertices);
    if (next.size() == old.size() && std::memcmp(next.data(), old.data(), next.size()) == 0) return;
    if (!mesh.buffer) {
      gl_.GenBuffers(1, &mesh.buffer);
      gl_.GenVertexArrays(1, &mesh.vao);
      residentAttributes(mesh.vao, mesh.buffer);
    } else {
      gl_.BindBuffer(GL_ARRAY_BUFFER, mesh.buffer);
    }
    if (vertices.size() > state.capacity) {
      state.capacity = std::bit_ceil(std::max<std::size_t>(vertices.size(), 64));
      gl_.BufferData(GL_ARRAY_BUFFER, state.capacity * sizeof(ResidentVertex), nullptr, GL_DYNAMIC_DRAW);
    }
    if (!vertices.empty()) gl_.BufferSubData(GL_ARRAY_BUFFER, 0, next.size(), vertices.data());
    profile::glGeometryUpload(uploadCategory(pass), next.size());
    if (std::getenv("WEBO_QUAD_DEBUG") && !vertices.empty()) { const auto& v = vertices[0].vertex; std::fprintf(stderr, "DBGV pos %f %f %f bias %f uv %f %f tint %f batches %zu verts %zu\n", v.position[0], v.position[1], v.position[2], v.position[3], v.uv[0], v.uv[1], v.tint[0], mesh.batches.size(), vertices.size()); }
    state.vertices = std::move(vertices);
  }

  // Sprite instances change only when a sprite appears, animates or reorders; the camera never touches them.
  void uploadSpriteInstances() {
    if (spriteInstances_ == spriteInstanceData_ || !spriteInstanceBuffer_) return;
    static_assert(std::is_trivially_copyable_v<SpriteInstance>);
    const auto bytes = spriteInstances_.size() * sizeof(SpriteInstance);
    gl_.BindVertexArray(spriteInstanceVao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, spriteInstanceBuffer_);
    if (spriteInstances_.size() > spriteInstanceCapacity_) {
      spriteInstanceCapacity_ = std::bit_ceil(std::max<std::size_t>(spriteInstances_.size(), 64));
      gl_.BufferData(GL_ARRAY_BUFFER, spriteInstanceCapacity_ * sizeof(SpriteInstance), nullptr, GL_DYNAMIC_DRAW);
    }
    if (bytes) gl_.BufferSubData(GL_ARRAY_BUFFER, 0, bytes, spriteInstances_.data());
    profile::glGeometryUpload(profile::SecondaryGeometry, bytes);
    spriteInstanceData_ = spriteInstances_;
  }

  void drawSpriteInstances(std::size_t begin, std::size_t end) {
    beginMesh(spriteInstanceProgram_, spriteInstance_);
    bind(2, residentStages_[4].nodeTexture);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindVertexArray(spriteInstanceVao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, spriteInstanceBuffer_);
    const Material* previous = nullptr;
    for (const auto& step : std::span(secondarySteps_).subspan(begin, end - begin)) {
      // ES 3.0 has no base-instance draw, so each run starts at a byte offset in the attributes.
      const auto base = std::size_t(step.first) * sizeof(SpriteInstance);
      for (GLuint i = 0; i < 3; ++i)
        gl_.VertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
                                reinterpret_cast<const void*>(base + i * sizeof(std::array<float, 4>)));
      setMaterial(step.material, spriteInstance_, previous);
      previous = &step.material;
      gl_.DrawArraysInstanced(GL_TRIANGLES, 0, 6, step.count);
      profile::glDraw();
    }
    gl_.BindSampler(0, 0);
  }

  void drawSecondary() {
    auto& stage = residentStages_[4];
    const auto& cpu = geometry(Pass::Secondary);
    for (std::size_t i = 0; i < secondarySteps_.size();) {
      if (secondarySteps_[i].kind == 2) {
        std::size_t end = i;
        while (end < secondarySteps_.size() && secondarySteps_[end].kind == 2) ++end;
        drawSpriteInstances(i, end);
        i = end;
        continue;
      }
      const bool resident = secondarySteps_[i].kind == 1;
      secondaryRun_.batches.clear();
      secondaryRun_.vao = resident ? stage.geometry.vao : cpu.vao;
      for (; i < secondarySteps_.size() && secondarySteps_[i].kind == (resident ? 1 : 0); ++i) {
        const auto& step = secondarySteps_[i];
        if (resident) {
          secondaryRun_.batches.push_back({stage.geometry.batches[step.batch].material, step.first, step.count,
                                           stage.geometry.batches[step.batch].projection, true});
          continue;
        }
        for (const auto& batch : cpu.batches) {
          const GLint first = std::max(step.first, batch.first);
          const GLint end = std::min(step.first + step.count, batch.first + batch.count);
          if (first < end) secondaryRun_.batches.push_back({batch.material, first, end - first, Screen, false});
        }
      }
      drawGeometry(secondaryRun_, 0, false, resident ? stage.nodeTexture : 0);
    }
  }

  // Give each editable cell an independently sized slot in a shared buffer.
  // If the cell outgrows its slot, append a larger one. Other ranges keep
  // their addresses and never need to be reuploaded.
  void reserveTubeCell(TubeCellDraw& draw, std::size_t quads) {
    if (quads <= draw.capacity) return;
    const auto size = std::bit_ceil(quads);
    if (tubePages_.empty() || tubePages_.back().capacity - tubePages_.back().used < size) {
      const auto cap = std::max(std::size_t{2048}, size);
      auto& page = tubePages_.emplace_back(TubePage{0, 0, 0, cap, 0, cap * 12});
      gl_.GenBuffers(1, &page.buffer);
      gl_.GenBuffers(1, &page.indices);
      gl_.GenVertexArrays(1, &page.vao);
      residentAttributes(page.vao, page.buffer);
      gl_.BufferData(GL_ARRAY_BUFFER, page.capacity * 4 * sizeof(ResidentVertex), nullptr, GL_DYNAMIC_DRAW);
      gl_.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, page.indices);
      gl_.BufferData(GL_ELEMENT_ARRAY_BUFFER, page.indexCapacity * sizeof(GLuint), nullptr, GL_DYNAMIC_DRAW);
    }
    auto& page = tubePages_.back();
    draw.page = tubePages_.size() - 1;
    draw.slot = page.used;
    draw.capacity = size;
    page.used += size;
  }

  void uploadTubeCell(const TubeScene::ResidentRoute& route, const CellMeshCell& cell, TubeCellDraw& draw) {
    draw.outer = route.tube->routeTexture(cell.material, false);
    draw.inner = route.tube->routeTexture(cell.material, true);
    const auto image = [&](const Texture* tile) {
      return tile ? texture(tile, tile->width, tile->height, false, tile->rgb.data()) : 0;
    };
    draw.outerImage = image(draw.outer.image);
    draw.innerImage = image(draw.inner.image);
    const std::size_t quads = cell.mesh0.size() + cell.mesh4.size() + std::size_t(cell.hasInner);
    reserveTubeCell(draw, quads);
    residentVertices_.clear();
    const auto positions = std::span(route.tube->terrainMesh().surface);
    const auto addQuad = [&](const CellMeshQuad& quad, double bias, std::vector<GLuint>& starts) {
      if (std::ranges::any_of(quad.index, [&](auto index) { return index >= positions.size(); })) return;
      starts.push_back(GLuint(draw.slot * 4 + residentVertices_.size()));
      std::array<std::array<float, 3>, 4> corners;
      for (int i = 0; i < 4; ++i) {
        const auto& p = positions[quad.index[i]];
        residentBounds_.include({p.x, p.y, p.z});
        corners[i] = {float(p.x), float(p.y), float(p.z)};
      }
      const auto colour = float(std::clamp(quad.colour / 255.0, 0.0, 1.0));
      for (int i = 0; i < 4; ++i) {
        const auto& p = corners[i];
        const auto& other = corners[(i + 1) % 4];
        residentVertices_.push_back({
            {{p[0], p[1], p[2], float(bias)}, {float(quad.uv[i][0]), float(quad.uv[i][1])},
             {colour, colour, colour, 1}},
            {other[0], other[1], other[2], float(quad.coord)},
            corners[(i + 2) % 4], corners[(i + 3) % 4], {}});
      }
    };
    const auto buildIndices = [](std::vector<GLuint>& out, const std::vector<GLuint>& starts, bool reverse) {
      out.clear();
      out.reserve(starts.size() * 6);
      const auto append = [&](GLuint first) {
        out.insert(out.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
      };
      if (reverse) std::for_each(starts.rbegin(), starts.rend(), append);
      else std::for_each(starts.begin(), starts.end(), append);
    };
    tubeQuadStarts_.clear();
    if (draw.innerImage && cell.hasInner) addQuad(cell.inner, route.innerBias, tubeQuadStarts_);
    buildIndices(draw.insideIndices, tubeQuadStarts_, false);
    tubeQuadStarts_.clear();
    if (draw.outerImage)
      for (const auto& quad : cell.mesh0) addQuad(quad, route.outerBias, tubeQuadStarts_);
    buildIndices(draw.leftIndices, tubeQuadStarts_, true);
    buildIndices(draw.centre0Indices, tubeQuadStarts_, false);
    tubeQuadStarts_.clear();
    if (draw.outerImage)
      for (const auto& quad : cell.mesh4) addQuad(quad, route.outerBias, tubeQuadStarts_);
    buildIndices(draw.rightIndices, tubeQuadStarts_, true);
    buildIndices(draw.centre4Indices, tubeQuadStarts_, false);

    if (residentVertices_.empty()) return;
    const auto& page = tubePages_[draw.page];
    gl_.BindVertexArray(page.vao);
    gl_.BindBuffer(GL_ARRAY_BUFFER, page.buffer);
    const auto vertices = residentVertices_.size() * sizeof(ResidentVertex);
    gl_.BufferSubData(GL_ARRAY_BUFFER, draw.slot * 4 * sizeof(ResidentVertex), vertices, residentVertices_.data());
    profile::glGeometryUpload(profile::TubeGeometry, vertices);
  }

  void rebuildTubeDrawIndices(int bands) {
    tubePageIndices_.resize(tubePages_.size());
    for (auto& v : tubePageIndices_) v.clear();
    const auto appendCell = [&](std::vector<TubeBucketRun>& runs, const TubeCellDraw& cell,
                                const std::vector<GLuint>& idx, GLuint img, SceneAddress addr, int filter) {
      if (idx.empty()) return;
      auto& buf = tubePageIndices_[cell.page];
      const std::size_t first = buf.size();
      buf.insert(buf.end(), idx.begin(), idx.end());
      if (!runs.empty()) {
        auto& back = runs.back();
        if (back.page == cell.page && back.image == img && back.address == addr && back.filter == filter &&
            back.first + std::size_t(back.count) == first) {
          back.count += GLsizei(idx.size());
          return;
        }
      }
      runs.push_back({cell.page, img, addr, filter, first, GLsizei(idx.size())});
    };
    for (int bucket = 0; bucket < 32; ++bucket) {
      insideRuns_[bucket].clear();
      rightRuns_[bucket].clear();
      leftRuns_[bucket].clear();
      centreRuns_[bucket].clear();
      for (int band = 0; band < bands; ++band) {
        const auto& cell = tubeCells_[std::size_t(bucket) * bands + band];
        appendCell(insideRuns_[bucket], cell, cell.insideIndices, cell.innerImage, cell.inner.address, 0);
      }
      for (int band = 0; band < bands; ++band) {
        const auto& cell = tubeCells_[std::size_t(bucket) * bands + band];
        appendCell(rightRuns_[bucket], cell, cell.rightIndices, cell.outerImage, cell.outer.address, 0);
      }
      for (int band = 0; band < bands; ++band) {
        const auto& cell = tubeCells_[std::size_t(bucket) * bands + band];
        appendCell(leftRuns_[bucket], cell, cell.leftIndices, cell.outerImage, cell.outer.address, 0);
      }
      for (int band = 0; band < bands; ++band) {
        const auto& cell = tubeCells_[std::size_t(bucket) * bands + band];
        appendCell(centreRuns_[bucket], cell, cell.centre0Indices, cell.outerImage, cell.outer.address, -1);
        appendCell(centreRuns_[bucket], cell, cell.centre4Indices, cell.outerImage, cell.outer.address, 1);
      }
    }
    for (std::size_t p = 0; p < tubePages_.size(); ++p) {
      auto& page = tubePages_[p];
      const auto& idx = tubePageIndices_[p];
      if (idx.empty()) continue;
      gl_.BindVertexArray(page.vao);
      gl_.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, page.indices);
      if (idx.size() > page.indexCapacity) {
        page.indexCapacity = idx.size();
        gl_.BufferData(GL_ELEMENT_ARRAY_BUFFER, page.indexCapacity * sizeof(GLuint), nullptr, GL_DYNAMIC_DRAW);
      }
      const auto bytes = idx.size() * sizeof(GLuint);
      gl_.BufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, bytes, idx.data());
      profile::glGeometryUpload(profile::TubeGeometry, bytes);
    }
  }

  void syncResidentTube(const TubeScene::ResidentRoute& route) {
    const auto revision = route.tube->routeRevision();
    if (tubeRevision_ == revision) return;
    const auto& cells = route.tube->cellMeshes().cells;
    const auto revisions = route.tube->routeCellRevisions();
    const bool firstUpload = !tubeRevision_.has_value();
    if (firstUpload) tubeCells_.resize(cells.size());
    residentBounds_.tubeBias = std::max({0.0, -route.outerBias, -route.innerBias});
    for (std::size_t i = 0; i < cells.size(); ++i)
      if (firstUpload || revisions[i] > *tubeRevision_) uploadTubeCell(route, cells[i], tubeCells_[i]);
    rebuildTubeDrawIndices(int(route.tube->cellMeshes().bands));
    tubeRevision_ = revision;
  }

  void updateResidentCamera(const CameraBasis& camera) {
    const auto chain = buildBillboardCameraChain(camera);
    const auto& m = camera.worldToView;
    const auto meshScale = chain.projectionTransform[10];
    const auto billboardScale = chain.sourceTransform[10] * meshScale;
    CameraUniforms values{};
    for (int axis = 0; axis < 3; ++axis) {
      values[axis] = {float(m[axis]), float(m[3 + axis]), float(m[6 + axis]), float(m[9 + axis])};
      for (int column = 0; column < 4; ++column)
        values[5 + axis][column] = float(chain.sourceTransform[5 * axis] * chain.parentCamera[4 * axis + column]);
      values[8][axis] = float(chain.projectionTransform[5 * axis]);
    }
    values[3] = {float(camera.focalX), float(camera.focalY), float(camera.cx), float(camera.cy)};
    values[4] = {float(camera.eyeWorld[0]), float(camera.eyeWorld[1]), float(camera.eyeWorld[2]), float(meshScale)};
    values[8][3] = float(billboardScale * meshScale);
    values[9] = {float(width_), float(height_), float(camera.defaultZoomDepthOffset), 0.0f};
    if (cameraUniforms_ != values) {
      gl_.BindBuffer(GL_UNIFORM_BUFFER, cameraBuffer_);
      gl_.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(values), &values);
      profile::glUpload(sizeof(values));
      cameraUniforms_ = values;
    }
    residentFar_ = float(residentBounds_.maxDepth(camera, meshScale, billboardScale));
  }

  void prepareResidentFluid(const ResidentFluid& fluid) {
    fluidPrepared_ = true;
    if (fluid.triangles.empty()) return;
    auto& mesh = fluidGeometry_;
    mesh.batches.clear();
    std::vector<FluidVertex> vertices;
    vertices.reserve(fluid.triangles.size() * 3);
    const GLuint white = images_[White];
    for (const auto& tri : fluid.triangles) {
      const auto material = materialFor(tri.material, white);
      if (mesh.batches.empty() || mesh.batches.back().material != material)
        mesh.batches.push_back({material, GLint(vertices.size()), 0, PrimaryMesh});
      mesh.batches.back().count += 3;
      residentBounds_.meshBias = std::max(residentBounds_.meshBias, std::abs(tri.projectionBias));
      for (const auto& c : tri.corners) residentBounds_.include(c.basePos);
      const auto& c0 = tri.corners[0];
      const auto& c1 = tri.corners[1];
      const auto& c2 = tri.corners[2];
      const auto p0 = xyz(c0.basePos), o0 = xyz(c0.posOff), a0 = xyz(c0.amp);
      const auto p1 = xyz(c1.basePos), o1 = xyz(c1.posOff), a1 = xyz(c1.amp);
      const auto p2 = xyz(c2.basePos), o2 = xyz(c2.posOff), a2 = xyz(c2.amp);
      const auto wn = xyz(tri.worldNormal);
      for (int i = 0; i < 3; ++i) {
        const auto& c = tri.corners[i];
        vertices.push_back({
            {p0[0], p0[1], p0[2], float(tri.projectionBias)},
            {o0[0], o0[1], o0[2], float(c0.waveSlot)},
            {a0[0], a0[1], a0[2], float(i)},
            p1, {o1[0], o1[1], o1[2], float(c1.waveSlot)}, a1,
            p2, {o2[0], o2[1], o2[2], float(c2.waveSlot)}, a2,
            {float(c.uv[0]), float(c.uv[1]), float(tri.receiver), float(tri.colorSlot)},
            {float(c.tint[0]), float(c.tint[1]), float(c.tint[2]), float(c.tint[3])},
            {wn[0], wn[1], wn[2], float(tri.facingMode)}});
      }
    }
    gl_.GenBuffers(1, &mesh.buffer);
    gl_.GenVertexArrays(1, &mesh.vao);
    gl_.BindVertexArray(mesh.vao);
    gl_.BindBuffer(GL_ARRAY_BUFFER, mesh.buffer);
    const auto attr = [&](GLuint index, GLint comps, std::size_t offset) {
      gl_.EnableVertexAttribArray(index);
      gl_.VertexAttribPointer(index, comps, GL_FLOAT, GL_FALSE, sizeof(FluidVertex),
                              reinterpret_cast<const void*>(offset));
    };
    attr(0, 4, offsetof(FluidVertex, v0Base));
    attr(1, 4, offsetof(FluidVertex, v0Off));
    attr(2, 4, offsetof(FluidVertex, v0Amp));
    attr(3, 3, offsetof(FluidVertex, v1Base));
    attr(4, 4, offsetof(FluidVertex, v1Off));
    attr(5, 3, offsetof(FluidVertex, v1Amp));
    attr(6, 3, offsetof(FluidVertex, v2Base));
    attr(7, 4, offsetof(FluidVertex, v2Off));
    attr(8, 3, offsetof(FluidVertex, v2Amp));
    attr(9, 4, offsetof(FluidVertex, uvAndMeta));
    attr(10, 4, offsetof(FluidVertex, tint));
    attr(11, 4, offsetof(FluidVertex, facingNormal));
    const auto bytes = vertices.size() * sizeof(FluidVertex);
    gl_.BufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STATIC_DRAW);
    profile::glGeometryUpload(profile::FluidGeometry, bytes);
  }

  void syncFluidStates(const ResidentFluid& fluid, std::span<const BackdropScene::FluidGateState> states,
                       bool hasState) {
    if (fluid.receivers.empty()) return;
    std::vector<float> data;
    data.reserve(fluid.receivers.size() * 12);
    for (const auto& rec : fluid.receivers) {
      for (const auto& p : rec.staticCorners) residentBounds_.include(p);
      const bool valid = hasState && rec.entityIndex < states.size();
      if (!valid) {
        data.insert(data.end(), 12, 0.0f);
        continue;
      }
      const auto& st = states[rec.entityIndex];
      const auto metrics = BackdropScene::fluidReceiverMetrics(rec.kind, rec.baseColour, st);
      if (st.animated) {
        for (std::size_t k = 0; k < 4; ++k) {
          const double hw = (k == 0 || k == 3) ? metrics.hw1 : metrics.hw2;
          residentBounds_.include({rec.worldPosOff[k][0] + hw * rec.worldAmp[k][0],
                                   rec.worldPosOff[k][1] + hw * rec.worldAmp[k][1],
                                   rec.worldPosOff[k][2] + hw * rec.worldAmp[k][2]});
        }
      }
      const auto q = [](double v) { return float(quantize(v / 255.0) / 255.0); };
      data.insert(data.end(), {1.0f, st.animated ? 1.0f : 0.0f, st.height == 0.0 ? -1.0f : 1.0f, float(metrics.hw1)});
      data.insert(data.end(), {float(metrics.hw2), q(metrics.c1[0]), q(metrics.c1[1]), q(metrics.c1[2])});
      data.insert(data.end(), {q(metrics.c2[0]), q(metrics.c2[1]), q(metrics.c2[2]),
                               metrics.alpha >= 0.0 ? q(metrics.alpha) : -1.0f});
    }
    if (data == fluidStateData_) return;
    constexpr std::size_t rowFloats = 12;
    if (fluidStateTexture_ && fluidStateData_.size() == data.size()) {
      gl_.BindTexture(GL_TEXTURE_2D, fluidStateTexture_);
      std::size_t bytes = 0;
      for (std::size_t row = 0; row < fluid.receivers.size();) {
        const auto* now = data.data() + row * rowFloats;
        if (std::equal(now, now + rowFloats, fluidStateData_.data() + row * rowFloats)) { ++row; continue; }
        std::size_t end = row + 1;
        while (end < fluid.receivers.size() &&
               !std::equal(data.data() + end * rowFloats, data.data() + (end + 1) * rowFloats,
                           fluidStateData_.data() + end * rowFloats)) ++end;
        gl_.TexSubImage2D(GL_TEXTURE_2D, 0, 0, int(row), 3, int(end - row), GL_RGBA, GL_FLOAT, now);
        bytes += (end - row) * rowFloats * sizeof(float);
        row = end;
      }
      gl_.BindTexture(GL_TEXTURE_2D, 0);
      profile::glGeometryUpload(profile::PoseTexture, bytes);
    } else {
      if (!fluidStateTexture_) gl_.GenTextures(1, &fluidStateTexture_);
      textureImage(fluidStateTexture_, 3, int(fluid.receivers.size()), GL_RGBA32F, GL_RGBA, GL_FLOAT, data.data());
      gl_.BindTexture(GL_TEXTURE_2D, 0);
      profile::glGeometryUpload(profile::PoseTexture, data.size() * sizeof(float));
    }
    fluidStateData_ = std::move(data);
  }

  void drawFluid() {
    if (fluidGeometry_.batches.empty()) return;
    beginMesh(fluidProgram_, fluidMesh_);
    if (fluidStateTexture_) {
      bind(2, fluidStateTexture_);
      gl_.ActiveTexture(GL_TEXTURE0);
    }
    gl_.BindVertexArray(fluidGeometry_.vao);
    const Material* previous = nullptr;
    for (const auto& batch : fluidGeometry_.batches) {
      setMaterial(batch.material, fluidMesh_, previous);
      previous = &batch.material;
      gl_.DrawArrays(GL_TRIANGLES, batch.first, batch.count);
      profile::glDraw();
    }
    gl_.BindSampler(0, 0);
  }

  void prepare(const PreparedLevelScene& frame) {
    const auto stage = [&](Pass pass, const BackdropScene::PreparedStage& stage,
                           std::shared_ptr<const void> key = {}) {
      auto& data = geometry(pass);
      if (key && key == data.key) return;
      reset(data);
      for (const auto& draw : stage.draws)
        append(data, draw.triangle, pass == Pass::Pipes, draw.submission.has_value());
      upload(data, key ? GL_STATIC_DRAW : GL_STREAM_DRAW, pass);
      data.key = std::move(key);
    };
    if (frame.residentPrimary) {
      if (!geometry(Pass::Primary).buffer) prepareResidentPrimary(*frame.residentPrimary);
    } else if (frame.primary) stage(Pass::Primary, *frame.primary, frame.primary);
    else {
      auto& primary = geometry(Pass::Primary);
      reset(primary);
      primary.key.reset();
    }
    auto& tube = geometry(Pass::Tube);
    if (frame.residentTube) {
      syncResidentTube(*frame.residentTube);
    } else if (tube.key != frame.tube) {
      reset(tube);
      for (const auto& triangle : frame.tube->triangles)
        append(tube, opaqueRasterDraw(triangle, frame.tube->depthTest), false);
      upload(tube, frame.cachePose ? GL_STATIC_DRAW : GL_STREAM_DRAW, Pass::Tube);
      tube.key = frame.tube;
    }
    for (std::size_t slot = 0; slot < frame.residentStages.size(); ++slot)
      if (frame.residentStages[slot]) {
        syncResidentStage(slot, *frame.residentStages[slot]);
        syncResidentNodes(slot, *frame.residentStages[slot], frame.residentNodes[slot]);
      }
    stage(Pass::LegacyUnattributed, frame.legacy);
    stage(Pass::GadgetEffects, frame.gadgetEffects);
    stage(Pass::Pipes, frame.pipes);
    if (frame.residentFluid) {
      if (!fluidPrepared_) prepareResidentFluid(*frame.residentFluid);
      syncFluidStates(*frame.residentFluid, frame.residentFluidStates, frame.hasResidentFluidState);
    } else {
      stage(Pass::Fluid, frame.fluid);
    }
    secondaryResident_ = frame.residentStages[4] && frame.secondary.residentMeshes;
    if (secondaryResident_) {
      auto& data = geometry(Pass::Secondary);
      reset(data);
      secondaryStarts_.clear();
      secondaryStarts_.reserve(frame.secondary.draws.size() + 1);
      for (const auto& draw : frame.secondary.draws) {
        secondaryStarts_.push_back(GLint(vertices_.size()));
        append(data, draw.triangle, false, draw.submission.has_value());
      }
      secondaryStarts_.push_back(GLint(vertices_.size()));
      upload(data, GL_STREAM_DRAW, Pass::Secondary);
      data.key.reset();
      buildSecondarySteps(frame, secondaryStarts_);
    } else {
      stage(Pass::Secondary, frame.secondary);
    }
    stage(Pass::TeleportEffects, frame.teleportEffects);
    const auto triangles = [&](Pass pass, std::span<const PreparedSceneTriangle> draws) {
      auto& data = geometry(pass);
      reset(data);
      for (const auto& t : draws) append(data, t);
      upload(data, GL_STREAM_DRAW, pass);
    };
    triangles(Pass::CounterGates, frame.counterGates);
    triangles(Pass::ExplosionMarks, frame.explosionMarks);
    if (frame.residentQuads) {
      syncQuads(0, Pass::CounterGates, frame.residentCounterGates);
      syncQuads(1, Pass::ExplosionMarks, frame.residentDecals);
    }
    const bool resident = frame.residentPrimary || frame.residentTube || frame.residentFluid || frame.residentQuads ||
        !frame.actors.draws.empty() || !frame.particles.draws.empty() ||
        std::ranges::any_of(frame.residentStages, [](const auto* meshes) { return meshes != nullptr; });
    if (resident) {
      updateResidentCamera(frame.camera);
      gl_.BindBufferBase(GL_UNIFORM_BUFFER, 0, cameraBuffer_);
    }
    float nearest = float(-residentBounds_.tubeBias);
    float farthest = resident ? std::max(1.0f, residentFar_) : 1.0f;
    for (const auto pass : kScenePasses) {
      nearest = std::min(nearest, geometry(pass).minimum);
      farthest = std::max(farthest, geometry(pass).maximum);
    }
    const float margin = std::max(16.0f, (farthest - nearest) * 0.05f);
    minimum_ = nearest - margin;
    scale_ = 0.9f / (farthest + margin - minimum_);
  }

  void blend(bool enabled, GLenum source = GL_ONE, GLenum destination = GL_ONE) const {
    if (enabled) {
      gl_.Enable(GL_BLEND);
      gl_.BlendFuncSeparate(source, destination, GL_ZERO, GL_ONE);
    } else {
      gl_.Disable(GL_BLEND);
    }
  }

  void beginMesh(GLuint program, const MeshUniforms& uniforms, GLuint occlusion = 0) {
    viewport();
    gl_.UseProgram(program);
    gl_.Enable(GL_DEPTH_TEST);
    gl_.Uniform2f(uniforms.viewport, 2.0f / width_, -2.0f / height_);
    gl_.Uniform2f(uniforms.depth, minimum_, scale_);
    gl_.Uniform1i(uniforms.occlusion, occlusion != 0);
    bind(1, occlusion);
    gl_.ActiveTexture(GL_TEXTURE0);
    if (uniforms.centreSide >= 0) gl_.Uniform1i(uniforms.centreSide, 0);
    gl_.DrawBuffers(1, &kColourOnly);
  }

  void setMaterial(const Material& m, const MeshUniforms& uniforms, const Material* previous) {
    constexpr std::array<GLenum, 8> depthFunctions{
        GL_NEVER, GL_LESS, GL_LEQUAL, GL_EQUAL, GL_GEQUAL, GL_GREATER, GL_NOTEQUAL, GL_ALWAYS};
    if (!previous || previous->texture != m.texture) gl_.BindTexture(GL_TEXTURE_2D, m.texture);
    if (!previous || previous->sampler != m.sampler) gl_.BindSampler(0, samplers_[m.sampler]);
    if (!previous || previous->depthFunction != m.depthFunction)
      gl_.DepthFunc(depthFunctions[std::size_t(m.depthFunction)]);
    if (!previous || previous->depthWrite != m.depthWrite) gl_.DepthMask(m.depthWrite);
    if (!previous || previous->blend != m.blend ||
        (m.blend && (previous->sourceBlend != m.sourceBlend || previous->destinationBlend != m.destinationBlend)))
      blend(m.blend, m.sourceBlend, m.destinationBlend);
    if (!previous || previous->selectTextureAlpha != m.selectTextureAlpha)
      gl_.Uniform1i(uniforms.textureAlpha, m.selectTextureAlpha);
    if (!previous || previous->alphaReference != m.alphaReference)
      gl_.Uniform1f(uniforms.alpha, m.alphaReference / 255.0f);
  }

  void drawGeometry(const Geometry& geometry, GLuint occlusion = 0, bool pipe = false,
                    GLuint nodeTexture = 0) {
    if (geometry.batches.empty()) return;
    const bool resident = geometry.batches.front().projection != Screen;
    const auto& uniforms = resident ? residentMesh_ : mesh_;
    beginMesh(resident ? residentProgram_ : meshProgram_, uniforms, occlusion);
    if (resident && nodeTexture) {
      bind(2, nodeTexture);
      gl_.ActiveTexture(GL_TEXTURE0);
    }
    gl_.BindVertexArray(geometry.vao);
    bool writingPipe = false;
    int projection = -1;
    const Material* previous = nullptr;
    for (const auto& batch : geometry.batches) {
      const auto& m = batch.material;
      if (pipe && writingPipe != m.pipeWrite) {
        gl_.DrawBuffers(m.pipeWrite ? 2 : 1, kColourAndPipe.data());
        writingPipe = m.pipeWrite;
      }
      if (resident && projection != batch.projection) {
        projection = batch.projection;
        gl_.Uniform1i(uniforms.projection, projection);
      }
      setMaterial(m, uniforms, previous);
      previous = &m;
      if (batch.indexed)
        gl_.DrawElements(GL_TRIANGLES, batch.count, secondaryIndexWide_ ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                         reinterpret_cast<const void*>(std::uintptr_t(batch.first) *
                                                       (secondaryIndexWide_ ? sizeof(GLuint) : sizeof(GLushort))));
      else gl_.DrawArrays(GL_TRIANGLES, batch.first, batch.count);
      profile::glDraw();
    }
    gl_.BindSampler(0, 0);
  }

  void drawResidentTube(const CameraBasis& camera, const TubeScene::ResidentRoute& route) {
    if (tubePages_.empty()) return;
    beginMesh(residentProgram_, residentMesh_);
    gl_.Uniform1i(residentMesh_.projection, TubeQuad);
    gl_.DepthFunc(GL_LESS);
    gl_.DepthMask(GL_TRUE);
    gl_.Disable(GL_BLEND);
    gl_.Uniform1i(residentMesh_.textureAlpha, 1);
    gl_.Uniform1f(residentMesh_.alpha, -1.0f);
    const auto [centre, a, b, mid, c, d] = tubePassBounds(camera.selectorTurns, route.tube->cylinderExtent());
    // Entries store integer coordinates. Using ceil keeps the exact
    // comparison even when the double centre is just past an integer.
    gl_.Uniform1f(residentMesh_.centreColumn, float(std::ceil(centre * 8)));
    GLuint vao = 0, image = 0, sampler = 0;
    int side = 0;
    const auto drawRuns = [&](std::span<const TubeBucketRun> runs) {
      for (const auto& run : runs) {
        const auto& page = tubePages_[run.page];
        if (vao != page.vao) gl_.BindVertexArray(vao = page.vao);
        if (image != run.image) gl_.BindTexture(GL_TEXTURE_2D, image = run.image);
        const auto nextSampler = samplers_[1 + 2 * unsigned(run.address == SceneAddress::Wrap)];
        if (sampler != nextSampler) gl_.BindSampler(0, sampler = nextSampler);
        if (run.filter != side) gl_.Uniform1i(residentMesh_.centreSide, side = run.filter);
        gl_.DrawElements(GL_TRIANGLES, run.count, GL_UNSIGNED_INT,
                         reinterpret_cast<const void*>(run.first * sizeof(GLuint)));
        profile::glDraw();
      }
    };
    for (int bucket = c; bucket >= b; --bucket) drawRuns(insideRuns_[bucket & 31]);
    for (int bucket = d - 1; bucket > mid; --bucket) drawRuns(rightRuns_[bucket & 31]);
    for (int bucket = a; bucket < mid; ++bucket) drawRuns(leftRuns_[bucket & 31]);
    drawRuns(centreRuns_[mid & 31]);
    gl_.BindSampler(0, 0);
  }

  std::expected<void, std::string> startFluid() {
    if (fluidProgram_) return {};
    auto fluid = link(kHardwareFluidVertex, kHardwareMeshFragment);
    if (!fluid) return std::unexpected(fluid.error());
    fluidProgram_ = *fluid;
    fluidMesh_ = meshUniforms(fluidProgram_);
    gl_.UniformBlockBinding(fluidProgram_, gl_.GetUniformBlockIndex(fluidProgram_, "Camera"), 0);
    gl_.UseProgram(fluidProgram_);
    gl_.Uniform1i(gl_.GetUniformLocation(fluidProgram_, "fluidStates"), 2);
    return {};
  }

  std::expected<void, std::string> startSky() {
    if (skyProgram_) return {};
    auto program = link(kPresentationVertex, kHardwareSkyFragment);
    if (!program) return std::unexpected(program.error());
    skyProgram_ = *program;
    gl_.UseProgram(skyProgram_);
    gl_.Uniform1i(location(skyProgram_, "sceneDepth"), 1);
    return {};
  }

  std::expected<void, std::string> startVisibility() {
    if (visibilityProgram_) return {};
    auto program = link(kPresentationVertex, kHardwareVisibilityFragment);
    if (!program) return std::unexpected(program.error());
    visibilityProgram_ = *program;
    visibilityBounds_ = location(visibilityProgram_, "bounds");
    return {};
  }

  std::expected<void, std::string> fillSky() {
    if (auto ready = startSky(); !ready) return ready;
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Sky]);
    if (auto ready = prepareSky(); !ready) return ready;
    gl_.Disable(GL_DEPTH_TEST);
    gl_.Disable(GL_BLEND);
    gl_.UseProgram(skyProgram_);
    gl_.BindVertexArray(emptyVao_);
    bind(0, images_[colour_]);
    bind(1, images_[SceneDepth]);
    gl_.DrawArrays(GL_TRIANGLES, 0, 3);
    profile::glDraw();
    colour_ = SkyColour;
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Scene]);
    attachSceneColour();
    return {};
  }

  std::expected<void, std::string> startBrick() {
    if (brickProgram_) return {};
    auto brick = link(kHardwareBrickVertex, kHardwareMeshFragment);
    if (!brick) return std::unexpected(brick.error());
    brickProgram_ = *brick;
    brickMesh_ = meshUniforms(brickProgram_);
    gl_.UniformBlockBinding(brickProgram_, gl_.GetUniformBlockIndex(brickProgram_, "Camera"), 0);
    gl_.UniformBlockBinding(brickProgram_, gl_.GetUniformBlockIndex(brickProgram_, "Brick"), 1);
    gl_.GenBuffers(1, &brickBuffer_);
    gl_.BindBuffer(GL_UNIFORM_BUFFER, brickBuffer_);
    gl_.BufferData(GL_UNIFORM_BUFFER, sizeof(BrickUniforms), nullptr, GL_DYNAMIC_DRAW);
    return {};
  }

  std::expected<void, std::string> startSprites() {
    auto program = link(kHardwareActorVertex, kHardwareActorFragment);
    if (!program) return std::unexpected(program.error());
    spriteProgram_ = *program;
    gl_.UniformBlockBinding(spriteProgram_, gl_.GetUniformBlockIndex(spriteProgram_, "Camera"), 0);
    gl_.UseProgram(spriteProgram_);
    const auto s = [&](const char* name) { return location(spriteProgram_, name); };
    constexpr std::array names{"atlas", "scenery", "pipes", "beforeFluid", "afterFluid",
                               "brickDepth", "brickColour", "lattice", "collision", "visibility"};
    for (unsigned i = 0; i < names.size(); ++i) gl_.Uniform1i(s(names[i]), i);
    sprite_ = {s("viewportScale"), s("depthMap"), s("height"), s("rings"), s("patchFluid"), s("requireVisibility"),
               s("eye"), s("rayOrigin"), s("rayDx"), s("rayDy")};
    auto initInstanceStream = [&](GLuint& buffer, GLuint& vao, std::size_t& capacity) {
      gl_.GenBuffers(1, &buffer);
      gl_.GenVertexArrays(1, &vao);
      gl_.BindVertexArray(vao);
      gl_.BindBuffer(GL_ARRAY_BUFFER, buffer);
      capacity = 256;
      gl_.BufferData(GL_ARRAY_BUFFER, capacity * sizeof(ActorInstance), nullptr, GL_DYNAMIC_DRAW);
      for (GLuint i = 0; i < 7; ++i) {
        gl_.EnableVertexAttribArray(i);
        gl_.VertexAttribDivisor(i, 1);
      }
    };
    initInstanceStream(actorInstanceBuffer_, actorInstanceVao_, actorInstanceCapacity_);
    initInstanceStream(particleInstanceBuffer_, particleInstanceVao_, particleInstanceCapacity_);
    return {};
  }

  std::expected<void, std::string> prepareEffects(const TubeScene::PreparedActors& actors,
                                                  bool needBrick = false, bool needProbe = false) {
    gl_.ActiveTexture(GL_TEXTURE0);
    if (!actorsReady_) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Actors]);
      allocateDepth(ActorDepthImage);
      attach(GL_DEPTH_ATTACHMENT, ActorDepthImage);
      attach(GL_COLOR_ATTACHMENT0, colour_);
      actorsColour_ = colour_;
      if (!complete()) return std::unexpected("hardware actor framebuffer is incomplete");
      actorsReady_ = true;
    }
    if (!brickReady_ && (needBrick || std::ranges::any_of(actors.draws, [](const auto& actor) {
          return actor.hasAttachment || !actor.attachment.empty();
        }))) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Brick]);
      allocate(CarriedColour, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
      allocateDepth(CarriedDepth);
      attach(GL_COLOR_ATTACHMENT0, CarriedColour);
      attach(GL_DEPTH_ATTACHMENT, CarriedDepth);
      if (!complete()) return std::unexpected("hardware attachment framebuffer is incomplete");
      brickReady_ = true;
    }
    if (!probeReady_ && (needProbe || std::ranges::any_of(actors.draws, needsDrowningProbe))) {
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Probe]);
      allocate(ProbeCoverage, GL_R8, GL_RED, GL_UNSIGNED_BYTE);
      attach(GL_COLOR_ATTACHMENT0, ProbeCoverage);
      if (!complete()) return std::unexpected("hardware drowning coverage framebuffer is incomplete");
      gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Visibility]);
      textureImage(images_[ProbeVisible], 1, 1, GL_R8, GL_RED, GL_UNSIGNED_BYTE);
      attach(GL_COLOR_ATTACHMENT0, ProbeVisible);
      if (!complete()) return std::unexpected("hardware drowning visibility framebuffer is incomplete");
      probeReady_ = true;
    }
    return {};
  }

  void startActors() {
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Actors]);
    if (actorDepthReady_) return;
    attachActorsColour();
    gl_.DepthMask(GL_TRUE);
    gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    actorDepthReady_ = true;
  }

  void spriteInputs(const CameraBasis& camera, const std::shared_ptr<const ActorFootprint>& footprint,
                    bool patchFluid) {
    gl_.UseProgram(spriteProgram_);
    gl_.Uniform1i(sprite_.height, height_);
    gl_.Uniform1i(sprite_.patchFluid, patchFluid);
    gl_.Uniform1i(sprite_.visibility, 0);
    gl_.Uniform2f(sprite_.depth, minimum_, scale_);
    gl_.Uniform2f(sprite_.viewport, 2.0f / width_, -2.0f / height_);
    const auto vector = [&](GLint where, const auto& v) {
      gl_.Uniform3f(where, float(v[0]), float(v[1]), float(v[2]));
    };
    vector(sprite_.eye, camera.eyeWorld);
    vector(sprite_.rayOrigin, camera.worldRay(0, 0));
    const auto& m = camera.worldToView;
    vector(sprite_.rayDx, std::array{m[0] / camera.focalX, m[3] / camera.focalX, m[6] / camera.focalX});
    vector(sprite_.rayDy, std::array{-m[1] / camera.focalY, -m[4] / camera.focalY, -m[7] / camera.focalY});
    gl_.Uniform1i(sprite_.rings, footprint ? int(footprint->lattice.ringCount) : 0);
    if (footprint && footprint != footprint_) {
      const auto& lattice = footprint->lattice;
      std::vector<std::array<float, 4>> positions;
      positions.reserve(lattice.vertices.size());
      for (const auto& v : lattice.vertices)
        positions.push_back({float(v.x), float(v.y), float(v.z), 0.0f});
      gl_.ActiveTexture(GL_TEXTURE0);
      textureImage(images_[Rings], 64, int(lattice.ringCount), GL_RGBA32F, GL_RGBA, GL_FLOAT, positions.data());
      std::vector<std::array<std::uint32_t, 2>> cells;
      cells.reserve(footprint->collision.cells.size());
      for (std::size_t i = 0; i < footprint->collision.cells.size(); ++i) {
        const auto thickness = i < footprint->gateThickness.size() ? footprint->gateThickness[i] : 1.0;
        cells.push_back({footprint->collision.cells[i], std::bit_cast<std::uint32_t>(float(thickness))});
      }
      textureImage(images_[Collision], int(footprint->collision.width), int(footprint->collision.height),
                   GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT, cells.data());
      profile::glUpload(positions.size() * sizeof(positions[0]) + cells.size() * sizeof(cells[0]));
      footprint_ = footprint;
    }
    bind(1, images_[SceneDepth]);
    bind(2, images_[Pipe]);
    bind(3, images_[Before]);
    bind(4, images_[After]);
    bind(5, images_[CarriedDepth]);
    bind(6, images_[CarriedColour]);
    bind(7, images_[Rings]);
    bind(8, images_[Collision]);
    bind(9, images_[ProbeVisible]);
  }

  PickBox spriteBox(const ActorSpritePlacement& bounds) const {
    const auto bound = [](double v, int limit) { return int(std::clamp(std::ceil(v), 0.0, double(limit))); };
    return {bound(bounds.left, width_), bound(bounds.top, height_),
            bound(bounds.right, width_), bound(bounds.bottom, height_)};
  }

  GLuint spriteTextureHandle(const PreparedActorSprite& sprite) {
    const auto& sheet = sprite.sheet();
    if (sprite.texture)
      return texture(sprite.texture, sheet.width, sheet.height, true, sheet.rgba.data());
    textureImage(images_[StreamAtlas], sheet.width, sheet.height, GL_RGBA8, GL_RGBA,
                 GL_UNSIGNED_BYTE, sheet.rgba.data());
    profile::glGeometryUpload(profile::SpriteStream, sheet.rgba.size());
    return images_[StreamAtlas];
  }

  static ActorInstance makeActorInstance(const PreparedActorSprite& sprite,
                                         const std::array<double, 3>& occlPos,
                                         std::array<std::uint8_t, 3> tint, SpriteMode mode,
                                         bool carried, double strength) {
    const auto& f = sprite.frame;
    return {
        {float(sprite.worldPosition[0]), float(sprite.worldPosition[1]),
         float(sprite.worldPosition[2]), float(sprite.postScale)},
        {float(f.width), float(f.height), float(f.unknown0), float(f.unknown1)},
        {float(f.uLeft), float(f.uTop), float(f.uRight), float(f.uBottom)},
        {float(f.left), float(f.top), float(f.right), float(f.bottom)},
        {sprite.mirrored ? 1.0f : 0.0f, sprite.inverted ? 1.0f : 0.0f,
         carried ? 1.0f : 0.0f, float(int(mode))},
        {float(tint[0]), float(tint[1]), float(tint[2]), float(strength)},
        {float(sprite.antiGravCos), float(occlPos[0]), float(occlPos[1]), float(occlPos[2])},
    };
  }

  void uploadActorInstances(std::span<const ActorInstance> instances, GLuint buffer, GLuint vao,
                            std::size_t& capacity) {
    if (instances.empty()) return;
    static_assert(std::is_trivially_copyable_v<ActorInstance>);
    const auto bytes = instances.size() * sizeof(ActorInstance);
    gl_.BindVertexArray(vao);
    gl_.BindBuffer(GL_ARRAY_BUFFER, buffer);
    if (instances.size() > capacity) {
      capacity = std::bit_ceil(std::max<std::size_t>(instances.size(), 256));
      gl_.BufferData(GL_ARRAY_BUFFER, capacity * sizeof(ActorInstance), nullptr, GL_DYNAMIC_DRAW);
    }
    gl_.BufferSubData(GL_ARRAY_BUFFER, 0, bytes, instances.data());
    profile::glGeometryUpload(profile::ActorGeometry, bytes);
  }

  void drawActorBatch(GLint first, GLsizei count, GLuint tex, bool blended, GLenum depthFunction,
                      bool depthTest, bool requireVisibility, GLuint buffer, GLuint vao) {
    gl_.UseProgram(spriteProgram_);
    viewport();
    if (!depthTest) {
      gl_.Disable(GL_DEPTH_TEST);
    } else {
      gl_.Enable(GL_DEPTH_TEST);
      gl_.DepthMask(GL_TRUE);
      gl_.DepthFunc(depthFunction);
    }
    blend(blended);
    gl_.Uniform1i(sprite_.visibility, requireVisibility ? 1 : 0);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindTexture(GL_TEXTURE_2D, tex);
    gl_.BindVertexArray(vao);
    gl_.BindBuffer(GL_ARRAY_BUFFER, buffer);
    const auto base = std::size_t(first) * sizeof(ActorInstance);
    for (GLuint i = 0; i < 7; ++i)
      gl_.VertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(ActorInstance),
                              reinterpret_cast<const void*>(base + i * sizeof(std::array<float, 4>)));
    gl_.DrawArraysInstanced(GL_TRIANGLES, 0, 6, count);
    profile::glDraw();
  }

  using Actor = TubeScene::PreparedActors::Actor;

  std::expected<void, std::string> drawBrick(const Actor& actor) {
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Brick]);
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.DepthMask(GL_TRUE);
    gl_.ClearBufferfv(GL_DEPTH, 0, kClear.data());
    if (actor.residentBrick) {
      if (auto ready = startBrick(); !ready) return ready;
      const auto& b = *actor.residentBrick;
      const auto& f = actor.body.frame;
      BrickUniforms ub{};
      for (int i = 0; i < 8; ++i)
        ub.corners[i] = {float(b.corners[i][0]), float(b.corners[i][1]), float(b.corners[i][2]), 0.0f};
      ub.packWorld = {float(b.packWorld[0]), float(b.packWorld[1]), float(b.packWorld[2]), float(b.travel)};
      ub.actorWorld = {float(actor.body.worldPosition[0]), float(actor.body.worldPosition[1]),
                       float(actor.body.worldPosition[2]), float(actor.body.antiGravCos)};
      ub.actorFrame = {float(f.width), float(f.height), float(f.unknown0), float(f.unknown1)};
      ub.actorFlags = {actor.body.mirrored ? 1.0f : 0.0f, actor.body.inverted ? 1.0f : 0.0f,
                       float(b.packAnchorUv[0]), float(b.packAnchorUv[1])};
      ub.tintAndLift = {float(b.tint[0]), float(b.tint[1]), float(b.tint[2]), float(b.lift)};
      ub.uvBox = {float(b.uvBox[0]), float(b.uvBox[1]), float(b.uvBox[2]), float(b.uvBox[3])};
      ub.verticalDir = {float(b.verticalDir), 0.0f, 0.0f, 0.0f};
      gl_.BindBuffer(GL_UNIFORM_BUFFER, brickBuffer_);
      gl_.BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ub), &ub);
      profile::glGeometryUpload(profile::ActorGeometry, sizeof(ub));
      beginMesh(brickProgram_, brickMesh_);
      gl_.BindBufferBase(GL_UNIFORM_BUFFER, 0, cameraBuffer_);
      gl_.BindBufferBase(GL_UNIFORM_BUFFER, 1, brickBuffer_);
      const GLuint image = b.texture
          ? texture(b.texture, b.texture->width, b.texture->height, false, b.texture->rgb.data())
          : images_[White];
      gl_.BindTexture(GL_TEXTURE_2D, image);
      gl_.BindSampler(0, samplers_[1]);
      gl_.DepthFunc(GL_LESS);
      gl_.DepthMask(GL_TRUE);
      blend(false);
      gl_.Uniform1i(brickMesh_.textureAlpha, 1);
      gl_.Uniform1f(brickMesh_.alpha, -1.0f);
      gl_.BindVertexArray(emptyVao_);
      gl_.DrawArrays(GL_TRIANGLES, 0, 36);
      profile::glDraw();
      gl_.BindSampler(0, 0);
    } else {
      reset(effect_);
      for (const auto& t : actor.attachment) append(effect_, opaqueRasterDraw(t, true), false);
      upload(effect_, GL_STREAM_DRAW);
      drawGeometry(effect_);
    }
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Actors]);
    bind(1, images_[SceneDepth]);
    return {};
  }

  static bool needsDrowningProbe(const Actor& actor) {
    return actor.drowning && (!actor.bubbles.empty() || actor.body.worldPosition != actor.drowningPosition ||
                              actor.hasAttachment || !actor.attachment.empty());
  }

  std::expected<bool, std::string> probeDrowning(const Actor& actor, GLint probeInstance, GLuint tex) {
    const auto [left, top, right, bottom] = spriteBox(actor.bounds);
    if (left >= right || top >= bottom) return false;
    if (auto ready = startVisibility(); !ready) return std::unexpected(ready.error());
    if (actor.hasAttachment || !actor.attachment.empty()) {
      if (auto drawn = drawBrick(actor); !drawn) return std::unexpected(drawn.error());
    }
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Probe]);
    gl_.Enable(GL_SCISSOR_TEST);
    gl_.Scissor(left, height_ - bottom, right - left, bottom - top);
    constexpr std::array<float, 4> zero{};
    gl_.ClearBufferfv(GL_COLOR, 0, zero.data());
    gl_.Disable(GL_SCISSOR_TEST);
    drawActorBatch(probeInstance, 1, tex, false, GL_LEQUAL, false, false,
                   actorInstanceBuffer_, actorInstanceVao_);

    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Visibility]);
    gl_.UseProgram(visibilityProgram_);
    gl_.Viewport(0, 0, 1, 1);
    gl_.Uniform4i(visibilityBounds_, left, height_ - bottom, right, height_ - top);
    bind(0, images_[ProbeCoverage]);
    gl_.DrawArrays(GL_TRIANGLES, 0, 3);
    profile::glDraw();
    gl_.BindFramebuffer(GL_FRAMEBUFFER, targets_[Actors]);
    return true;
  }

  struct ActorStep {
    enum class Kind { Batch, Brick, Probe } kind;
    std::size_t actorIndex = 0;
    GLint first = 0;
    GLsizei count = 0;
    GLuint tex = 0;
    bool blended = false;
    bool requireVisibility = false;
  };
  struct ParticleBatch { GLint first; GLsizei count; GLuint tex; };

  std::expected<void, std::string> drawActors(const CameraBasis& camera,
                                              const TubeScene::PreparedActors& actors, bool fluid) {
    startActors();
    spriteInputs(camera, actors.footprint, fluid);
    gl_.BindBufferBase(GL_UNIFORM_BUFFER, 0, cameraBuffer_);
    actorInstances_.clear();
    auto& steps = actorSteps_;
    steps.clear();
    steps.reserve(actors.draws.size());
    const auto pushBatch = [&](const PreparedActorSprite& sprite, const std::array<double, 3>& occlPos,
                               std::array<std::uint8_t, 3> tint, SpriteMode mode, bool carried,
                               double strength, bool requireVisibility) {
      const auto& f = sprite.frame;
      if (!f.width || !f.height) return;
      const GLuint tex = spriteTextureHandle(sprite);
      const bool blended = mode == SpriteMode::Drowning || mode == SpriteMode::Bubble;
      const GLint idx = GLint(actorInstances_.size());
      actorInstances_.push_back(makeActorInstance(sprite, occlPos, tint, mode, carried, strength));
      if (!carried && !steps.empty() && steps.back().kind == ActorStep::Kind::Batch &&
          steps.back().tex == tex && steps.back().blended == blended &&
          steps.back().requireVisibility == requireVisibility) {
        ++steps.back().count;
      } else {
        steps.push_back({ActorStep::Kind::Batch, 0, idx, 1, tex, blended, requireVisibility});
      }
    };
    // Preparation puts larger owners first at equal body-plane depth. The
    // later body can overwrite the tie, even when a swimmer shares its plane.
    for (std::size_t ai = 0; ai < actors.draws.size(); ++ai) {
      const auto& actor = actors.draws[ai];
      const auto& body = actor.body;
      const bool hasBrick = actor.hasAttachment || !actor.attachment.empty();
      if (actor.drowning) {
        const bool probe = needsDrowningProbe(actor);
        if (probe) {
          const auto [left, top, right, bottom] = spriteBox(actor.bounds);
          if (left >= right || top >= bottom || !body.frame.width || !body.frame.height) continue;
          const GLuint tex = spriteTextureHandle(body);
          const GLint probeIdx = GLint(actorInstances_.size());
          actorInstances_.push_back(makeActorInstance(body, body.worldPosition, body.tint,
                                                      SpriteMode::DrowningProbe, hasBrick, 1.0));
          steps.push_back({ActorStep::Kind::Probe, ai, probeIdx, 1, tex, false, false});
        }
        const auto grey = actor.drowningGrey;
        pushBatch(body, actor.drowningPosition, {grey, grey, grey}, SpriteMode::Drowning, false, 1.0, probe);
        for (const auto& bubble : actor.bubbles)
          pushBatch(bubble.sprite, bubble.sprite.worldPosition, {255, 255, 255}, SpriteMode::Bubble,
                    false, bubble.strength, probe);
      } else {
        if (hasBrick) steps.push_back({ActorStep::Kind::Brick, ai});
        pushBatch(body, body.worldPosition, body.tint, SpriteMode::Body, hasBrick, 1.0, false);
      }
    }
    if (actorInstances_.empty()) return {};
    uploadActorInstances(actorInstances_, actorInstanceBuffer_, actorInstanceVao_, actorInstanceCapacity_);
    for (const auto& step : steps) {
      switch (step.kind) {
        case ActorStep::Kind::Brick:
          if (auto drawn = drawBrick(actors.draws[step.actorIndex]); !drawn) return drawn;
          break;
        case ActorStep::Kind::Probe:
          if (auto probed = probeDrowning(actors.draws[step.actorIndex], step.first, step.tex); !probed)
            return std::unexpected(probed.error());
          break;
        case ActorStep::Kind::Batch:
          drawActorBatch(step.first, step.count, step.tex, step.blended, GL_LEQUAL, true, step.requireVisibility,
                         actorInstanceBuffer_, actorInstanceVao_);
          break;
      }
    }
    return {};
  }

  void warmDrowning(const PreparedLevelScene& frame) {
    const auto visible = std::ranges::find_if(frame.actors.draws, [&](const Actor& actor) {
      const auto& [left, top, right, bottom] = spriteBox(actor.body.placement);
      return left < right && top < bottom;
    });
    if (visible == frame.actors.draws.end()) return;
    // Allocating the attachments and blitting depth leaves the driver's
    // first coverage, visibility and blended sprite draws unwarmed. Use a
    // visible sprite once here. The ordinary passes clear both targets.
    TubeScene::PreparedActors warm;
    warm.footprint = frame.actors.footprint;
    auto& actor = warm.draws.emplace_back(*visible);
    actor.attachment.clear();
    actor.residentBrick.reset();
    actor.hasAttachment = false;
    actor.drowning = true;
    actor.drowningPosition = actor.body.worldPosition;
    actor.bubbles.push_back({actor.body, 0.0});
    (void)drawActors(frame.camera, warm, true);
    actorDepthReady_ = false;
    drowningProgramWarmed_ = true;
  }

  void drawParticles(const CameraBasis& camera, const TubeScene::PreparedParticles& particles) {
    startActors();
    spriteInputs(camera, particles.footprint, false);
    gl_.BindBufferBase(GL_UNIFORM_BUFFER, 0, cameraBuffer_);
    const auto draws = std::span(particles.draws);
    actorInstances_.clear();
    auto& steps = particleSteps_;
    steps.clear();
    for (std::size_t i = 0; i < draws.size();) {
      if (const auto* sprite = std::get_if<TubeScene::PreparedParticles::Sprite>(&draws[i])) {
        using Depth = TubeScene::PreparedParticles::Sprite::Depth;
        const auto mode = sprite->depth == Depth::Origin ? SpriteMode::Origin :
                          sprite->depth == Depth::AxePlane ? SpriteMode::Axe : SpriteMode::Body;
        const auto& body = sprite->sprite;
        if (body.frame.width && body.frame.height) {
          const GLuint tex = spriteTextureHandle(body);
          const GLint idx = GLint(actorInstances_.size());
          actorInstances_.push_back(makeActorInstance(body, body.worldPosition, body.tint, mode, false, 1.0));
          if (!steps.empty() && std::holds_alternative<ParticleBatch>(steps.back()) &&
              std::get<ParticleBatch>(steps.back()).tex == tex) {
            ++std::get<ParticleBatch>(steps.back()).count;
          } else {
            steps.push_back(ParticleBatch{idx, 1, tex});
          }
        }
        ++i;
      } else {
        const std::size_t start = i;
        while (i < draws.size() && std::holds_alternative<PreparedRasterTriangle>(draws[i])) ++i;
        steps.push_back(std::pair{start, i});
      }
    }
    if (!actorInstances_.empty())
      uploadActorInstances(actorInstances_, particleInstanceBuffer_, particleInstanceVao_, particleInstanceCapacity_);
    for (const auto& step : steps) {
      if (const auto* batch = std::get_if<ParticleBatch>(&step)) {
        drawActorBatch(batch->first, batch->count, batch->tex, false, GL_LESS, true, false,
                       particleInstanceBuffer_, particleInstanceVao_);
      } else {
        const auto [start, end] = std::get<std::pair<std::size_t, std::size_t>>(step);
        reset(effect_);
        gl_.ActiveTexture(GL_TEXTURE0);
        for (std::size_t j = start; j < end; ++j)
          append(effect_, opaqueRasterDraw(std::get<PreparedRasterTriangle>(draws[j]), true), false);
        upload(effect_, GL_STREAM_DRAW);
        drawGeometry(effect_, images_[SceneDepth]);
      }
    }
  }

  void end() {
    actorDepthReady_ = false;
    gl_.ActiveTexture(GL_TEXTURE0);
    gl_.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl_.Disable(GL_BLEND);
    gl_.Disable(GL_DEPTH_TEST);
    gl_.DepthMask(GL_TRUE);
  }

  GlProgramCache& programs_;
  CurrentGlContext context_;
  HardwareGl gl_;
  std::array<GLuint, ImageCount> images_{};
  std::array<GLuint, TargetCount> targets_{};
  std::array<GLuint, 4> samplers_{};
  GLuint meshProgram_ = 0, residentProgram_ = 0, spriteProgram_ = 0, skyProgram_ = 0;
  GLuint visibilityProgram_ = 0, emptyVao_ = 0;
  GLint visibilityBounds_ = -1;
  std::array<Geometry, std::size_t(Pass::TeleportEffects) + 1> passes_{};
  Geometry effect_;
  std::vector<StreamVertex> vertices_;
  GLuint cameraBuffer_ = 0;
  std::optional<CameraUniforms> cameraUniforms_;
  WorldBounds residentBounds_;
  float residentFar_ = 0;
  std::vector<ResidentVertex> residentVertices_;
  struct ResidentStage {
    Geometry geometry;
    std::vector<ResidentVertex> vertices;
    std::size_t capacity = 0;
    std::uint64_t generation = ~std::uint64_t{0};
    GLuint nodeTexture = 0;
    std::vector<float> nodeData;
    // Secondary: material batch of every triangle, and the per-frame dispatch index list.
    std::vector<std::uint32_t> triangleBatch;
    GLuint indices = 0;
    std::size_t indexCapacity = 0;
    std::vector<GLuint> indexData;
  };
  // kind: 0 camera-built draws, 1 resident meshes through the index list, 2 sprite instances.
  struct SecondaryStep { int kind; GLint first, count; std::uint32_t batch; Material material{}; };
  struct SpriteInstance {
    std::array<float, 4> node, image, uv;
    bool operator==(const SpriteInstance&) const = default;
  };
  std::vector<SpriteInstance> spriteInstances_, spriteInstanceData_;
  GLuint spriteInstanceProgram_ = 0, spriteInstanceBuffer_ = 0, spriteInstanceVao_ = 0;
  std::size_t spriteInstanceCapacity_ = 0;
  GLuint fluidProgram_ = 0, fluidStateTexture_ = 0;
  MeshUniforms fluidMesh_{};
  Geometry fluidGeometry_;
  std::vector<float> fluidStateData_;
  bool fluidPrepared_ = false;
  std::vector<ActorInstance> actorInstances_;
  GLuint actorInstanceBuffer_ = 0, actorInstanceVao_ = 0;
  std::size_t actorInstanceCapacity_ = 0;
  GLuint particleInstanceBuffer_ = 0, particleInstanceVao_ = 0;
  std::size_t particleInstanceCapacity_ = 0;
  GLuint brickProgram_ = 0, brickBuffer_ = 0;
  MeshUniforms brickMesh_{};
  std::vector<SecondaryStep> secondarySteps_;
  bool secondaryResident_ = false;
  std::vector<GLuint> secondaryIndices_;
  bool secondaryIndexWide_ = false;
  std::array<ResidentStage, 5> residentStages_;
  struct QuadPass {
    Geometry geometry;
    std::vector<ResidentVertex> vertices;
    std::size_t capacity = 0;
  };
  std::array<QuadPass, 2> quadPasses_;  // Counter gates, explosion decals
  std::vector<GLuint> tubeQuadStarts_;
  std::vector<TubePage> tubePages_;
  std::vector<TubeCellDraw> tubeCells_;
  std::vector<std::vector<GLuint>> tubePageIndices_;
  std::array<std::vector<TubeBucketRun>, 32> insideRuns_, leftRuns_, rightRuns_, centreRuns_;
  std::optional<std::size_t> tubeRevision_;
  std::unordered_map<const void*, GLuint> textures_;
  std::vector<float> nodeDataScratch_;
  std::vector<GLint> secondaryStarts_;
  std::vector<GLushort> secondaryNarrowScratch_;
  Geometry secondaryRun_;
  std::vector<ActorStep> actorSteps_;
  std::vector<std::variant<ParticleBatch, std::pair<std::size_t, std::size_t>>> particleSteps_;
  std::shared_ptr<const ActorFootprint> footprint_;
  ImageSlot colour_ = SceneColour, sceneColour_ = SceneColour, actorsColour_ = ImageCount;
  int width_ = 0, height_ = 0;
  float minimum_ = 0, scale_ = 0;
  bool fluidDepthReady_ = false, skyReady_ = false, brickReady_ = false, actorsReady_ = false, probeReady_ = false;
  bool drowningProgramWarmed_ = false;
  bool actorDepthReady_ = false, warm_ = true;
  bool drawValidated_ = false;
  MeshUniforms mesh_{}, residentMesh_{}, spriteInstance_{};
  struct {
    GLint viewport, depth, height, rings, patchFluid, visibility;
    GLint eye, rayOrigin, rayDx, rayDy;
  } sprite_{};
};

}  // namespace

std::expected<std::unique_ptr<HardwareLevelScene>, std::string> createHardwareLevelScene(
    GlProgramCache& programs) {
  auto scene = std::make_unique<HardwareScene>(programs);
  if (auto started = scene->start(); !started) return std::unexpected(started.error());
  return scene;
}

}  // namespace webo::app
