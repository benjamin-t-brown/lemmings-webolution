#pragma once

#include "app/BackdropScene.h"
#include "app/FrameProfile.h"
#include "app/LevelLayout.h"
#include "app/PreparedLevelLayers.h"
#include "app/RasterRows.h"
#include "app/TubeScene.h"

#include <cmath>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace webo::app {

enum class LevelScenePass {
  Primary, LegacyUnattributed, Tube, TubeBeforeRoute, EarlyActors, TubeRoute,
  GadgetEffects, Pipes, Fluid, Secondary, CounterGates, BlueSky, CompleteDrowningDepth,
  ExplosionMarks, Actors, Particles, TeleportEffects
};

// Geometry and material handles are valid for the owning level leg. Each
// pass names its draw payload and the operation on the scene or auxiliary depth.
struct PreparedLevelScene {
  CameraBasis camera;
  LevelLayout layout{};
  std::vector<LevelScenePass> passes;
  mutable std::shared_ptr<const BackdropScene::PreparedStage> primary;
  mutable BackdropScene::PreparedStage legacy, gadgetEffects, pipes, secondary, teleportEffects;
  mutable BackdropScene::PreparedStage fluid;
  mutable std::shared_ptr<const TubeScene::PreparedTube> tube;
  const std::vector<ResidentPrimaryTriangle>* residentPrimary = nullptr;
  const ResidentFluid* residentFluid = nullptr;
  std::vector<BackdropScene::FluidGateState> residentFluidStates;
  bool hasResidentFluidState = false;
  // Legacy, GadgetEffect, FluidPipe and TeleportEffect meshes in world space.
  std::array<const ResidentStageMeshes*, 5> residentStages{};
  // Poses of the animated nodes in each resident stage, rebuilt every frame.
  std::array<std::vector<ResidentNode>, 5> residentNodes;
  mutable bool cpuStagesComplete = false;
  std::optional<TubeScene::ResidentRoute> residentTube;
  mutable std::function<void(const PreparedLevelScene&, bool includeTube)> prepareCpuGeometry;
  // Software and queries draw these camera-projected triangles; the hardware path uses the world-space quads
  // instead and fills the triangles only when ensureCpuGeometry materializes them.
  mutable std::vector<PreparedSceneTriangle> counterGates, explosionMarks;
  bool residentQuads = false;
  std::vector<ResidentQuad> residentCounterGates, residentDecals;
  TubeScene::PreparedActors actors;
  std::vector<PreparedHatchQuery> hatchQueries;
  TubeScene::PreparedParticles particles;
  bool trackHighlights = false;
  bool cachePose = false;
  bool cacheTube = false;
  bool hasPipes = false;
  bool hasFluidDrowning = false;

  void ensureCpuGeometry(bool includeTube = true) const {
    if (!prepareCpuGeometry) return;
    if (includeTube) {
      const auto prepare = std::exchange(prepareCpuGeometry, {});
      prepare(*this, true);
    } else {
      prepareCpuGeometry(*this, false);
    }
  }
};

inline std::vector<LevelScenePass> prepareLevelPassOrder(bool drawActors, bool actorsBeforeRoute,
                                                         bool blueSky, bool fluidDrowning) {
  using Pass = LevelScenePass;
  std::vector<Pass> passes;
  passes.reserve(15);
  passes.insert(passes.end(), {Pass::Primary, Pass::LegacyUnattributed});
  if (actorsBeforeRoute) {
    // The diagnostic actor draw splits the tube at PreparedTube::beforeRoute.
    passes.insert(passes.end(), {Pass::TubeBeforeRoute, Pass::EarlyActors, Pass::TubeRoute});
  } else {
    passes.push_back(Pass::Tube);
  }
  passes.insert(passes.end(), {Pass::GadgetEffects, Pass::Pipes, Pass::Fluid,
                               Pass::Secondary, Pass::CounterGates});
  if (blueSky) passes.push_back(Pass::BlueSky);
  if (fluidDrowning) passes.push_back(Pass::CompleteDrowningDepth);
  passes.push_back(Pass::ExplosionMarks);
  if (drawActors && !actorsBeforeRoute) passes.push_back(Pass::Actors);
  passes.insert(passes.end(), {Pass::Particles, Pass::TeleportEffects});
  return passes;
}

struct PreparedLevelFrame {
  PreparedLevelScene scene;
  PreparedLevelLayers layers;
};

inline void rasterizeResidentRegion(Raster& target, const PreparedLevelScene& frame, PickBox box,
                                    std::span<double> pipeDepth, bool includeActors, Image* actorScratch) {
  BackdropStats stats;
  const auto& camera = frame.camera;
  if (frame.residentPrimary)
    BackdropScene::rasterizeResidentStageRegion(target, camera, box, *frame.residentPrimary, {});
  else if (frame.primary)
    BackdropScene::drawStage(target, *frame.primary, stats);

  if (frame.residentStages[0])
    BackdropScene::rasterizeResidentStageRegion(target, camera, box,
        frame.residentStages[0]->triangles, frame.residentNodes[0]);
  else
    BackdropScene::drawStage(target, frame.legacy, stats);

  if (frame.tube) TubeScene::drawTube(target, *frame.tube);
  else if (frame.residentTube)
    frame.residentTube->tube->drawResidentRouteDepth(target, camera, *frame.residentTube);

  if (frame.residentStages[1])
    BackdropScene::rasterizeResidentStageRegion(target, camera, box,
        frame.residentStages[1]->triangles, frame.residentNodes[1]);
  else
    BackdropScene::drawStage(target, frame.gadgetEffects, stats);

  if (frame.residentStages[2])
    BackdropScene::rasterizeResidentStageRegion(target, camera, box,
        frame.residentStages[2]->triangles, frame.residentNodes[2], pipeDepth);
  else
    BackdropScene::drawStage(target, frame.pipes, stats, nullptr, pipeDepth);

  if (frame.residentFluid)
    BackdropScene::rasterizeResidentFluidRegion(target, camera, box, *frame.residentFluid,
        frame.residentFluidStates, frame.hasResidentFluidState);
  else
    BackdropScene::drawStage(target, frame.fluid, stats);

  if (frame.residentStages[4] && frame.secondary.residentMeshes)
    BackdropScene::rasterizeResidentSecondaryRegion(target, camera, box,
        *frame.residentStages[4], frame.residentNodes[4], frame.secondary);
  else
    BackdropScene::drawStage(target, frame.secondary, stats);

  if (frame.residentQuads)
    BackdropScene::rasterizeResidentQuadsRegion(target, camera, box, frame.residentCounterGates);
  else
    TubeScene::drawSceneTriangles(target, frame.counterGates);

  if (includeActors && !frame.actors.draws.empty()) {
    for (const auto& actor : frame.actors.draws) {
      if (actor.hasAttachment && actor.attachment.empty() && actorSpriteIntersects(actor.bounds, box)) {
        TubeScene::materializeBuilderBricks(camera, frame.actors);
        break;
      }
    }
    TubeScene::drawActors(target, camera, frame.actors, {}, pipeDepth, actorScratch);
  }
}

inline constexpr std::array<std::uint8_t, 3> kBlueSkyRgb{4, 8, 24};

inline void fillBlueSky(Raster& target) {
  // One Way Ticket fills untouched black after water blends over its clear.
  auto& rgb = target.mutableFramebuffer().rgb;
  const auto& depth = target.depthBuffer();
  for (std::size_t p = 0; p < depth.size(); ++p) {
    const auto i = 3 * p;
    if (depth[p] != std::numeric_limits<double>::infinity() ||
        rgb[i] != 0 || rgb[i+1] != 0 || rgb[i+2] != 0) continue;
    std::copy(kBlueSkyRgb.begin(), kBlueSkyRgb.end(), rgb.begin() + i);
  }
}

inline void patchDrowningDepth(std::span<double> beforeFluid, std::span<const double> afterFluid,
                               std::span<const double> completedScene) {
  // Later opaque scenery can occlude the additive swimmer through water.
  for (std::size_t i = 0; i < completedScene.size(); ++i)
    if (completedScene[i] != afterFluid[i]) beforeFluid[i] = completedScene[i];
}

// The software consumer owns its cache and intermediate depth planes. All
// simulation, clocks, RNG and audio stay outside this object.
class SoftwareLevelRaster {
 public:
  void draw(Raster& target, const PreparedLevelScene& frame, BackdropStats& stats,
      const SceneRasterObserver* primaryObserver = nullptr,
      const SceneRasterObserver* secondaryObserver = nullptr, Image* actorScratch = nullptr) {
    frame.ensureCpuGeometry();
    const auto& camera = frame.camera;
    const bool clipped = target.clip().has_value();
    pipeDepth_.clear();
    drowningDepth_.clear();
    using Pass = LevelScenePass;
    for (const auto pass : frame.passes) {
      switch (pass) {
        case Pass::Primary:
          target.trackSceneHighlights(false);
          if (!clipped && frame.primary && primary_.draws == frame.primary && !primaryObserver) {
            target = *primary_.raster;
            stats = primary_.stats;
            break;
          }
          target.clear(0, 0, 0);
          if (frame.primary) {
            BackdropScene::drawStage(target, *frame.primary, stats, primaryObserver);
            if (!clipped && frame.cachePose && !primaryObserver) {
              primary_.draws = frame.primary;
              primary_.raster = target;
              primary_.stats = stats;
            }
          }
          break;
        case Pass::LegacyUnattributed:
          target.trackSceneHighlights(frame.trackHighlights && !clipped);
          BackdropScene::drawStage(target, frame.legacy, stats);
          break;
        case Pass::Tube:
          drawTubePass(target, frame);
          break;
        case Pass::TubeBeforeRoute:
          target.setDepthEnabled(frame.tube->depthTest);
          for (const auto& t : std::span(frame.tube->triangles).first(frame.tube->beforeRoute)) t.draw(target);
          break;
        case Pass::EarlyActors:
          TubeScene::drawActors(target, camera, frame.actors);
          break;
        case Pass::TubeRoute:
          for (const auto& t : std::span(frame.tube->triangles).subspan(frame.tube->beforeRoute)) t.draw(target);
          break;
        case Pass::GadgetEffects:
          BackdropScene::drawStage(target, frame.gadgetEffects, stats);
          break;
        case Pass::Pipes:
          if (frame.hasPipes)
            pipeDepth_.assign(target.depthBuffer().size(), std::numeric_limits<double>::infinity());
          BackdropScene::drawStage(target, frame.pipes, stats, nullptr, pipeDepth_);
          break;
        case Pass::Fluid:
          if (frame.hasFluidDrowning && !clipped) drowningDepth_ = target.depthBuffer();
          BackdropScene::drawStage(target, frame.fluid, stats);
          if (frame.hasFluidDrowning && !clipped) afterFluidDepth_ = target.depthBuffer();
          break;
        case Pass::Secondary:
          BackdropScene::drawStage(target, frame.secondary, stats, secondaryObserver);
          break;
        case Pass::CounterGates:
          TubeScene::drawSceneTriangles(target, frame.counterGates);
          break;
        case Pass::BlueSky:
          if (!clipped) fillBlueSky(target);
          break;
        case Pass::CompleteDrowningDepth:
          patchDrowningDepth(drowningDepth_, afterFluidDepth_, target.depthBuffer());
          break;
        case Pass::ExplosionMarks:
          TubeScene::drawSceneTriangles(target, frame.explosionMarks);
          break;
        case Pass::Actors:
          TubeScene::drawActors(target, camera, frame.actors, drowningDepth_, pipeDepth_, actorScratch);
          break;
        case Pass::Particles:
          TubeScene::drawParticles(target, camera, frame.particles, pipeDepth_);
          break;
        case Pass::TeleportEffects:
          BackdropScene::drawStage(target, frame.teleportEffects, stats);
          break;
      }
    }
  }

  std::span<const double> drowningDepth() const { return drowningDepth_; }
  std::span<const double> pipeDepth() const { return pipeDepth_; }

 private:
  void drawTubePass(Raster& target, const PreparedLevelScene& frame) {
    const auto& camera = frame.camera;
    if (!frame.cacheTube || target.clip()) {
      TubeScene::drawTube(target, *frame.tube);
    } else if (tube_.draws == frame.tube) {
      target.compositeOpaque(*tube_.raster);
    } else if (!frame.cachePose) {
      drawTubeBatch(target, frame);
    } else {
      if (!tube_.raster || tube_.raster->framebuffer().width != camera.width ||
          tube_.raster->framebuffer().height != camera.height)
        tube_.raster.emplace(camera.width, camera.height);
      tube_.raster->trackSceneHighlights(frame.trackHighlights);
      tube_.raster->clear(0, 0, 0);
      tube_.raster->resetDrawCounts();
      drawTubeBatch(*tube_.raster, frame);
      tube_.draws = frame.tube;
      target.compositeOpaque(*tube_.raster);
    }
  }

  static void drawTubeBatch(Raster& target, const PreparedLevelScene& frame) {
    detail::RasterCommandBatch batch(frame.camera.height);
    TubeScene::drawTube(target, *frame.tube);
    profile::Scope rasterTime(profile::TubeRaster);
    batch.flush();
  }

  struct {
    std::shared_ptr<const BackdropScene::PreparedStage> draws;
    std::optional<Raster> raster;
    BackdropStats stats;
  } primary_;
  struct {
    std::shared_ptr<const TubeScene::PreparedTube> draws;
    std::optional<Raster> raster;
  } tube_;
  std::vector<double> pipeDepth_, drowningDepth_, afterFluidDepth_;
};

// Native GL queries keep the completed frame's prepared inputs. Sample only
// the projected query rectangle for mesh bounds, in original screen coordinates.
class NativeLevelQueries {
 public:
  void nextFrame() {
    fullReady_ = false;
    hatches_.reset();
  }

  bool prepareActorMark(std::vector<HoverFragment>& fragments, const TubeScene& tube,
      const PreparedLevelScene& frame, std::size_t actor) {
    profile::QueryScope time(profile::ActorHighlight);
    const auto& actors = frame.actors;
    const auto draw = std::ranges::find(actors.draws, actor, &TubeScene::PreparedActors::Actor::owner);
    if (!actors.physical || draw == actors.draws.end()) return false;
    const auto& p = draw->body.placement;
    const auto bound = [](double value, int limit) {
      return int(std::clamp(std::ceil(value), 0.0, double(limit)));
    };
    const PickBox box{bound(p.left, frame.camera.width), bound(p.top, frame.camera.height),
                      bound(p.right, frame.camera.width), bound(p.bottom, frame.camera.height)};
    if (box.left >= box.right || box.top >= box.bottom) return false;

    // A swimmer's body visibility gates its bubbles, which can extend beyond
    // the sampled rectangle. Preserve the full software pass in that case.
    const bool swimmerInBox = frame.hasFluidDrowning &&
        std::ranges::any_of(actors.draws, [&](const auto& candidate) {
          return candidate.drowning && (actorSpriteIntersects(candidate.bounds, box) ||
              std::ranges::any_of(candidate.bubbles, [&](const auto& bubble) {
                return actorSpriteIntersects(bubble.sprite.placement, box);
              }));
        });
    if (fullReady_ || swimmerInBox) {
      const auto& target = full(frame);
      return tube.prepareHoveredWalker(fragments, actor, frame.camera, actors, target,
                                       software_.drowningDepth(), software_.pipeDepth(), &actorScratch_);
    }
    auto& target = region(frame, box);
    detail::ScopedSerialRaster serial(true);
    if (hasResidentScene(frame)) {
      target.clear(0, 0, 0);
      if (frame.hasPipes)
        pipeDepth_.assign(target.depthBuffer().size(), std::numeric_limits<double>::infinity());
      else
        pipeDepth_.clear();
      rasterizeResidentRegion(target, frame, box, pipeDepth_, true, &actorScratch_);
      return tube.prepareHoveredWalker(fragments, actor, frame.camera, actors, target,
                                       {}, pipeDepth_, &actorScratch_);
    }
    BackdropStats stats;
    clippedSoftware_.draw(target, frame, stats, nullptr, nullptr, &actorScratch_);
    return tube.prepareHoveredWalker(fragments, actor, frame.camera, actors, target,
                                     clippedSoftware_.drowningDepth(), clippedSoftware_.pipeDepth(), &actorScratch_);
  }

  const Raster& full(const PreparedLevelScene& frame) {
    if (!fullReady_) {
      fit(full_, frame.camera);
      detail::ScopedSerialRaster serial(true);
      BackdropStats stats;
      software_.draw(*full_, frame, stats);
      fullReady_ = true;
    }
    return *full_;
  }

  std::vector<HatchHoverTarget> bounds(const PreparedLevelScene& frame,
      std::span<const PreparedHatchQuery> queries, std::optional<std::pair<int, int>> pointer) {
    std::vector<HatchHoverTarget> targets;
    for (const auto& query : queries) {
      const auto box = query.bounds(frame.camera);
      if (box.left >= box.right || box.top >= box.bottom ||
          (pointer && !pointerOverSceneBounds(pointer->first, pointer->second,
                                             box.left, box.top, box.right, box.bottom))) continue;
      const auto& raster = fullReady_ ? *full_ : depthRegion(frame, box);
      auto visible = BackdropScene::hatchHoverTargets(frame.camera, raster, std::span(&query, 1));
      targets.insert(targets.end(), visible.begin(), visible.end());
    }
    return targets;
  }

  std::vector<HatchHoverTarget> hatches(const PreparedLevelScene& frame,
      std::optional<std::pair<int, int>> pointer) {
    profile::QueryScope time(profile::HatchQueries);
    if (!hatches_ && !pointer) {
      if (hasResidentScene(frame) && reuseCachedHatches(frame)) {
        hatches_ = hatchCache_.targets;
      } else {
        auto result = bounds(frame, frame.hatchQueries, std::nullopt);
        if (hasResidentScene(frame)) storeCachedHatches(frame, result);
        hatches_ = std::move(result);
      }
    }
    if (hatches_) return *hatches_;
    return bounds(frame, frame.hatchQueries, pointer);
  }

 private:
  struct NodeQueryMeta {
    bool writesDepth = false;
    bool alphaTested = false;
    bool hasBillboard = false;
    double billboardPad = 0.0;
  };
  struct HatchCache {
    bool valid = false;
    CameraBasis camera{};
    const std::vector<ResidentPrimaryTriangle>* residentPrimary = nullptr;
    std::size_t primarySize = 0;
    const TubeScene* tubePtr = nullptr;
    std::size_t tubeRevision = 0;
    double outerBias = 0.0, innerBias = 0.0;
    const ResidentFluid* residentFluid = nullptr;
    bool hasFluidState = false;
    std::vector<BackdropScene::FluidGateState> fluidStates;
    bool residentQuads = false;
    std::vector<ResidentQuad> counterGates;
    std::vector<PreparedHatchQuery> queries;
    std::array<const ResidentStageMeshes*, 5> stages{};
    std::array<std::uint64_t, 5> stageGenerations{};
    std::array<std::vector<NodeQueryMeta>, 5> nodeMeta;
    std::array<std::vector<ResidentNode>, 5> stageNodes;
    bool secondaryResidentMeshes = false;
    bool secondaryDrawsEmpty = true;
    std::vector<BackdropScene::PreparedStage::ResidentStep> secondaryOrder;
    std::vector<BackdropScene::PreparedStage::ResidentSprite> secondarySprites;
    PickBox unionBox{};
    std::vector<HatchHoverTarget> targets;
  };

  static bool sameCamera(const CameraBasis& a, const CameraBasis& b) {
    return a.worldToView == b.worldToView && a.projectionVector == b.projectionVector &&
        a.inverseProjectionVector == b.inverseProjectionVector && a.eyeWorld == b.eyeWorld &&
        a.focalX == b.focalX && a.focalY == b.focalY && a.width == b.width &&
        a.height == b.height && a.cx == b.cx && a.cy == b.cy && a.selectorTurns == b.selectorTurns &&
        a.defaultZoomDepthOffset == b.defaultZoomDepthOffset;
  }

  static bool sameFluidStates(std::span<const BackdropScene::FluidGateState> a,
                              std::span<const BackdropScene::FluidGateState> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].lane != b[i].lane || a[i].height != b[i].height || a[i].wavePhase != b[i].wavePhase ||
          a[i].animated != b[i].animated || a[i].alphaPhase != b[i].alphaPhase)
        return false;
    }
    return true;
  }

  static bool sameQuads(std::span<const ResidentQuad> a, std::span<const ResidentQuad> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].texture != b[i].texture || a[i].corners != b[i].corners || a[i].bias != b[i].bias ||
          a[i].material.depthWrite != b[i].material.depthWrite ||
          a[i].material.depthFunction != b[i].material.depthFunction ||
          a[i].material.alphaFunction != b[i].material.alphaFunction ||
          a[i].material.alphaReference != b[i].material.alphaReference)
        return false;
    }
    return true;
  }

  static bool sameQueries(std::span<const PreparedHatchQuery> a, std::span<const PreparedHatchQuery> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].index != b[i].index || a[i].triangles != b[i].triangles) return false;
    }
    return true;
  }

  static bool sameSecondaryOrder(std::span<const BackdropScene::PreparedStage::ResidentStep> a,
                                 std::span<const BackdropScene::PreparedStage::ResidentStep> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].node != b[i].node || a[i].cpuDraws != b[i].cpuDraws ||
          a[i].sprite != b[i].sprite || a[i].spriteIndex != b[i].spriteIndex)
        return false;
    }
    return true;
  }

  static bool sameSecondarySprites(std::span<const BackdropScene::PreparedStage::ResidentSprite> a,
                                   std::span<const BackdropScene::PreparedStage::ResidentSprite> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i].state.depthWrite != b[i].state.depthWrite) return false;
      if (!a[i].state.depthWrite) continue;
      if (a[i].node != b[i].node || a[i].texture != b[i].texture ||
          a[i].image != b[i].image || a[i].uv != b[i].uv)
        return false;
    }
    return true;
  }

  static bool nodeOverlapsBox(const CameraBasis& camera, const std::array<double, 6>& bounds,
                              const NodeQueryMeta& meta, const ResidentNode& node, PickBox box) {
    if (!node.visible) return false;
    if (meta.hasBillboard) return true;
    if (bounds[0] > bounds[3] || bounds[1] > bounds[4] || bounds[2] > bounds[5]) return false;
    const auto& nw = node.world;
    const auto& vm = camera.worldToView;
    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;
    for (int corner = 0; corner < 8; ++corner) {
      const double lx = bounds[(corner & 1) ? 3 : 0];
      const double ly = bounds[(corner & 2) ? 4 : 1];
      const double lz = bounds[(corner & 4) ? 5 : 2];
      const double wx = lx * nw[0] + ly * nw[3] + lz * nw[6] + nw[9];
      const double wy = lx * nw[1] + ly * nw[4] + lz * nw[7] + nw[10];
      const double wz = lx * nw[2] + ly * nw[5] + lz * nw[8] + nw[11];
      const double vx = wx * vm[0] + wy * vm[3] + wz * vm[6] + vm[9];
      const double vy = wx * vm[1] + wy * vm[4] + wz * vm[7] + vm[10];
      const double vz = wx * vm[2] + wy * vm[5] + wz * vm[8] + vm[11];
      if (!(vz > 0.0)) return true;
      const double sx = camera.cx + camera.focalX * vx / vz;
      const double sy = camera.cy - camera.focalY * vy / vz;
      if (!std::isfinite(sx) || !std::isfinite(sy)) return true;
      minX = std::min(minX, sx); maxX = std::max(maxX, sx);
      minY = std::min(minY, sy); maxY = std::max(maxY, sy);
    }
    return !(maxX < box.left - 2 || minX > box.right + 1 ||
             maxY < box.top - 2 || minY > box.bottom + 1);
  }

  bool reuseCachedHatches(const PreparedLevelScene& frame) const {
    if (!hatchCache_.valid) return false;
    if (frame.hatchQueries.empty() && hatchCache_.queries.empty() &&
        hatchCache_.camera.width == frame.camera.width && hatchCache_.camera.height == frame.camera.height)
      return true;
    if (!sameCamera(hatchCache_.camera, frame.camera)) return false;
    if (hatchCache_.residentPrimary != frame.residentPrimary ||
        hatchCache_.primarySize != (frame.residentPrimary ? frame.residentPrimary->size() : 0))
      return false;
    const TubeScene* tubePtr = frame.residentTube ? frame.residentTube->tube : nullptr;
    const std::size_t tubeRev = tubePtr ? tubePtr->routeRevision() : 0;
    if (hatchCache_.tubePtr != tubePtr || hatchCache_.tubeRevision != tubeRev) return false;
    if (frame.residentTube &&
        (hatchCache_.outerBias != frame.residentTube->outerBias ||
         hatchCache_.innerBias != frame.residentTube->innerBias))
      return false;
    if (hatchCache_.residentFluid != frame.residentFluid) return false;
    if (frame.residentFluid && !frame.residentFluid->triangles.empty()) {
      if (hatchCache_.hasFluidState != frame.hasResidentFluidState ||
          !sameFluidStates(hatchCache_.fluidStates, frame.residentFluidStates))
        return false;
    }
    if (hatchCache_.residentQuads != frame.residentQuads ||
        !sameQuads(hatchCache_.counterGates, frame.residentCounterGates))
      return false;
    if (!sameQueries(hatchCache_.queries, frame.hatchQueries)) return false;
    if (hatchCache_.secondaryResidentMeshes != frame.secondary.residentMeshes ||
        !sameSecondaryOrder(hatchCache_.secondaryOrder, frame.secondary.residentOrder) ||
        !sameSecondarySprites(hatchCache_.secondarySprites, frame.secondary.residentSprites))
      return false;
    for (std::size_t slot = 0; slot < frame.residentStages.size(); ++slot) {
      const auto* stage = frame.residentStages[slot];
      const auto gen = stage ? stage->generation : 0;
      if (hatchCache_.stages[slot] != stage || hatchCache_.stageGenerations[slot] != gen) return false;
      const auto& nodes = frame.residentNodes[slot];
      const auto& oldNodes = hatchCache_.stageNodes[slot];
      if (nodes.size() != oldNodes.size()) return false;
      if (!stage) continue;
      const auto& metas = hatchCache_.nodeMeta[slot];
      for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (i >= metas.size() || i >= stage->nodeBounds.size()) return false;
        if (!metas[i].writesDepth) continue;
        const bool geomChanged = nodes[i].visible != oldNodes[i].visible || nodes[i].world != oldNodes[i].world;
        const bool uvChanged = metas[i].alphaTested && nodes[i].uvOffset != oldNodes[i].uvOffset;
        if (!geomChanged && !uvChanged) continue;
        if (nodeOverlapsBox(frame.camera, stage->nodeBounds[i], metas[i], oldNodes[i], hatchCache_.unionBox) ||
            nodeOverlapsBox(frame.camera, stage->nodeBounds[i], metas[i], nodes[i], hatchCache_.unionBox))
          return false;
      }
    }
    return true;
  }

  void storeCachedHatches(const PreparedLevelScene& frame, std::span<const HatchHoverTarget> targets) {
    hatchCache_.valid = true;
    hatchCache_.camera = frame.camera;
    hatchCache_.residentPrimary = frame.residentPrimary;
    hatchCache_.primarySize = frame.residentPrimary ? frame.residentPrimary->size() : 0;
    hatchCache_.tubePtr = frame.residentTube ? frame.residentTube->tube : nullptr;
    hatchCache_.tubeRevision = hatchCache_.tubePtr ? hatchCache_.tubePtr->routeRevision() : 0;
    hatchCache_.outerBias = frame.residentTube ? frame.residentTube->outerBias : 0.0;
    hatchCache_.innerBias = frame.residentTube ? frame.residentTube->innerBias : 0.0;
    hatchCache_.residentFluid = frame.residentFluid;
    hatchCache_.hasFluidState = frame.hasResidentFluidState;
    if (frame.residentFluid && !frame.residentFluid->triangles.empty())
      hatchCache_.fluidStates = frame.residentFluidStates;
    else
      hatchCache_.fluidStates.clear();
    hatchCache_.residentQuads = frame.residentQuads;
    hatchCache_.counterGates = frame.residentCounterGates;
    hatchCache_.queries = frame.hatchQueries;
    hatchCache_.unionBox = {frame.camera.width, frame.camera.height, 0, 0};
    for (const auto& q : frame.hatchQueries) {
      const auto b = q.bounds(frame.camera);
      if (b.left < b.right && b.top < b.bottom) {
        hatchCache_.unionBox.left = std::min(hatchCache_.unionBox.left, b.left);
        hatchCache_.unionBox.top = std::min(hatchCache_.unionBox.top, b.top);
        hatchCache_.unionBox.right = std::max(hatchCache_.unionBox.right, b.right);
        hatchCache_.unionBox.bottom = std::max(hatchCache_.unionBox.bottom, b.bottom);
      }
    }
    hatchCache_.secondaryResidentMeshes = frame.secondary.residentMeshes;
    hatchCache_.secondaryDrawsEmpty = frame.secondary.draws.empty();
    hatchCache_.secondaryOrder = frame.secondary.residentOrder;
    hatchCache_.secondarySprites = frame.secondary.residentSprites;
    for (std::size_t slot = 0; slot < frame.residentStages.size(); ++slot) {
      const auto* stage = frame.residentStages[slot];
      const auto gen = stage ? stage->generation : 0;
      if (hatchCache_.stages[slot] != stage || hatchCache_.stageGenerations[slot] != gen) {
        hatchCache_.stages[slot] = stage;
        hatchCache_.stageGenerations[slot] = gen;
        auto& metas = hatchCache_.nodeMeta[slot];
        metas.clear();
        if (stage) {
          metas.resize(stage->nodeBounds.size());
          for (const auto& tri : stage->triangles) {
            if (!tri.material.depthWrite || tri.node < 0 || std::size_t(tri.node) >= metas.size()) continue;
            auto& meta = metas[std::size_t(tri.node)];
            meta.writesDepth = true;
            if (tri.material.alphaFunction != SceneAlphaFunction::Disabled) meta.alphaTested = true;
            if (tri.billboard) meta.hasBillboard = true;
          }
        }
      }
      hatchCache_.stageNodes[slot] = frame.residentNodes[slot];
    }
    hatchCache_.targets.assign(targets.begin(), targets.end());
  }

  static void fit(std::optional<Raster>& target, const CameraBasis& camera) {
    if (!target || target->framebuffer().width != camera.width || target->framebuffer().height != camera.height)
      target.emplace(camera.width, camera.height);
  }

  Raster& region(const PreparedLevelScene& frame, PickBox box) {
    fit(region_, frame.camera);
    region_->setDepthQueryClip(box);
    region_->setDepthEnabled(true);
    return *region_;
  }

  static bool hasResidentScene(const PreparedLevelScene& frame) {
    return frame.residentPrimary || frame.residentTube || frame.residentFluid || frame.residentQuads ||
           std::ranges::any_of(frame.residentStages, [](const auto* m) { return m != nullptr; });
  }

  const Raster& depthRegion(const PreparedLevelScene& frame, PickBox box) {
    if (hasResidentScene(frame)) {
      auto& target = region(frame, box);
      target.clear(0, 0, 0);
      rasterizeResidentRegion(target, frame, box, {}, false, nullptr);
      return target;
    }
    frame.ensureCpuGeometry(false);
    auto& target = region(frame, box);
    target.clear(0, 0, 0);
    BackdropStats stats;
    const auto draw = [&](const BackdropScene::PreparedStage& stage) {
      BackdropScene::drawStage(target, stage, stats);
    };
    if (frame.primary) draw(*frame.primary);
    draw(frame.legacy);
    if (frame.tube) TubeScene::drawTube(target, *frame.tube);
    else if (frame.residentTube)
      frame.residentTube->tube->drawResidentRouteDepth(target, frame.camera, *frame.residentTube);
    draw(frame.gadgetEffects);
    draw(frame.pipes);
    draw(frame.fluid);
    draw(frame.secondary);
    TubeScene::drawSceneTriangles(target, frame.counterGates);
    return target;
  }

  std::optional<Raster> region_, full_;
  std::optional<std::vector<HatchHoverTarget>> hatches_;
  HatchCache hatchCache_;
  SoftwareLevelRaster software_, clippedSoftware_;
  Image actorScratch_;
  std::vector<double> pipeDepth_;
  bool fullReady_ = false;
};

inline Image sceneImage(const Framebuffer& fb) {
  Image image;
  image.width = fb.width;
  image.height = fb.height;
  image.rgba.resize(static_cast<std::size_t>(fb.width) * fb.height * 4);
  for (std::size_t i = 0, n = image.pixelCount(); i < n; ++i) {
    image.rgba[i * 4] = fb.rgb[i * 3];
    image.rgba[i * 4 + 1] = fb.rgb[i * 3 + 1];
    image.rgba[i * 4 + 2] = fb.rgb[i * 3 + 2];
    image.rgba[i * 4 + 3] = 255;
  }
  return image;
}

// Software query token. The leg keeps its target alive and untouched through
// event dispatch, including when preparation and materialization were deferred.
class DisplayedFrameQueries {
 public:
  using Point = std::function<std::pair<std::size_t, double>(int, int)>;
  DisplayedFrameQueries(CameraBasis camera, const Raster& raster)
      : camera_(std::move(camera)), raster_(&raster) {}
  DisplayedFrameQueries(CameraBasis camera, Point point)
      : camera_(std::move(camera)), point_(std::move(point)) {}

  void setSceneResults(std::vector<std::optional<ActorSpritePlacement>> actors,
                       std::vector<HatchHoverTarget> hatches) {
    actors_ = std::move(actors);
    hatches_ = std::move(hatches);
    sceneResultsReady_ = true;
  }
  bool sceneResultsReady() const { return sceneResultsReady_; }

  void useSoftwareRaster(const Raster& raster) {
    raster_ = &raster;
    point_ = {};
    sceneResultsReady_ = false;
    image_ = {};
  }

  const CameraBasis& camera() const { return camera_; }
  std::span<const std::optional<ActorSpritePlacement>> actorBoxes() const { return actors_; }
  std::span<const HatchHoverTarget> hatches() const { return hatches_; }
  std::size_t actorOwnerAt(int x, int y) const {
    if (!pointerOverSceneBounds(x, y, 0, 0, camera_.width, camera_.height)) return ActorDepth::noOwner;
    if (point_) return point_(x, y).first;
    return raster_->actorDepth().ownerAt(std::size_t(y) * camera_.width + x);
  }
  std::optional<double> pointDepth(int x, int y) const {
    if (x < 0 || y < 0 || x >= camera_.width || y >= camera_.height) return std::nullopt;
    if (point_) return point_(x, y).second;
    const auto pixel = std::size_t(y) * camera_.width + x;
    const auto actor = raster_->actorDepth().depthAt(pixel);
    return std::isfinite(actor) ? actor : raster_->depthBuffer()[pixel];
  }
  const Image& composedImage() const {
    if (image_.empty() && raster_) {
      image_ = sceneImage(raster_->framebuffer());
      if (layers_) layers_->draw(image_, raster_->depthBuffer());
    }
    return image_;
  }
  void setLayers(const PreparedLevelLayers& layers) {
    layers_ = &layers;
    image_ = {};
  }
  // Automation holds a reference to this storage before it requests pixels.
  const Image& imageStorage() const { return image_; }
  void setImage(Image image) { image_ = std::move(image); }

 private:
  CameraBasis camera_;
  const Raster* raster_ = nullptr;
  Point point_;
  std::vector<std::optional<ActorSpritePlacement>> actors_;
  std::vector<HatchHoverTarget> hatches_;
  bool sceneResultsReady_ = false;
  const PreparedLevelLayers* layers_ = nullptr;
  mutable Image image_;
};

}  // namespace webo::app
