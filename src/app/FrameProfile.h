// Set WEBOLUTION_FRAME_PROFILE to a CSV path for exclusive wall-clock
// timing. CSV writes occur outside the timed frame.
#pragma once
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstdint>

namespace webo::app::profile {
using Clock = std::chrono::steady_clock;
enum Cost { Other, Simulation, Preparation, TextureDecode, BackdropRaster,
            TubeRaster, Actors, FluidRaster, Hud, Upload, Copy, Present, Idle,
            BodyFootprint, BuilderBrick, Particles,
            GlScene, GlCompose, GlWindowCopy, GlSwap, GlReadback, GlQuery, Count };
enum QueryCost { HatchQueries, ActorHighlight, QueryCount };
enum GeometryUpload { PrimaryGeometry, TubeGeometry, LegacyGeometry, GadgetGeometry, PipeGeometry,
                      FluidGeometry, SecondaryGeometry, CounterGateGeometry, DecalGeometry,
                      TeleportGeometry, ActorGeometry, PoseTexture, SpriteStream, HudUpload, GeometryUploadCount };
struct State {
  std::array<double, Count> ms{};
  std::array<double, QueryCount> queryMs{};
  std::array<std::size_t, GeometryUploadCount> geometryBytes{}, geometryUpdates{};
  Cost cost = Other;
  Cost sceneRaster = BackdropRaster;
  std::size_t glDrawCalls = 0, glUploadBytes = 0;
  int gpuFrame = -1;
  std::uint64_t gpuNanoseconds = 0;
  Clock::time_point cursor;
  void charge(Clock::time_point now) {
    ms[cost] += std::chrono::duration<double, std::milli>(now - cursor).count();
    cursor = now;
  }
};
inline thread_local State* active = nullptr;
inline void glDraw() { if (active) ++active->glDrawCalls; }
inline void glUpload(std::size_t bytes) { if (active) active->glUploadBytes += bytes; }
inline void glGeometryUpload(GeometryUpload pass, std::size_t bytes) {
  if (!active || bytes == 0) return;
  active->glUploadBytes += bytes;
  active->geometryBytes[pass] += bytes;
  ++active->geometryUpdates[pass];
}
// Inclusive diagnostics. The same time is already included in the frame's
// exclusive CPU buckets.
class QueryScope {
 public:
  explicit QueryScope(QueryCost cost) : cost_(cost), state_(active) {
    if (state_) start_ = Clock::now();
  }
  ~QueryScope() {
    if (state_) state_->queryMs[cost_] += std::chrono::duration<double, std::milli>(
        Clock::now() - start_).count();
  }
 private:
  QueryCost cost_;
  State* state_;
  Clock::time_point start_;
};
class Scope {
 public:
  explicit Scope(Cost cost) : state_(active) {
    if (state_) { state_->charge(Clock::now()); prior_ = state_->cost; state_->cost = cost; }
  }
  void stop() {
    if (state_) { state_->charge(Clock::now()); state_->cost = prior_; state_ = nullptr; }
  }
  ~Scope() { stop(); }
 private:
  State* state_;
  Cost prior_ = Other;
};
class ScenePass {
 public:
  explicit ScenePass(Cost cost) : state_(active) {
    if (state_) { prior_ = state_->sceneRaster; state_->sceneRaster = cost; }
  }
  ~ScenePass() { if (state_) state_->sceneRaster = prior_; }
 private:
  State* state_;
  Cost prior_ = BackdropRaster;
};
class Run {
 public:
  Run() {
    if (const char* path = std::getenv("WEBOLUTION_FRAME_PROFILE"); path && *path) {
      file_ = std::fopen(path, "a+");
      if (!file_) { std::perror("frame profile"); return; }
      std::fseek(file_, 0, SEEK_END);
      if (std::ftell(file_) == 0) std::fprintf(file_,
        "level,frame,alive,total_ms,other_ms,simulation_ms,preparation_ms,texture_decode_ms,backdrop_raster_ms,tube_raster_ms,actors_ms,fluid_raster_ms,hud_ms,upload_ms,copy_ms,present_ms,idle_ms,body_footprint_ms,builder_brick_ms,particles_ms,"
        "gl_scene_ms,gl_compose_ms,gl_window_copy_ms,gl_swap_ms,gl_readback_ms,gl_query_ms,"
        "gl_draw_calls,gl_upload_bytes,gpu_sample_frame,gpu_elapsed_ms,hatch_queries_ms,actor_highlight_ms,"
        "gl_primary_geometry_bytes,gl_primary_geometry_updates,gl_tube_geometry_bytes,gl_tube_geometry_updates,"
        "gl_legacy_geometry_bytes,gl_legacy_geometry_updates,gl_gadget_geometry_bytes,gl_gadget_geometry_updates,"
        "gl_pipe_geometry_bytes,gl_pipe_geometry_updates,gl_fluid_geometry_bytes,gl_fluid_geometry_updates,"
        "gl_secondary_geometry_bytes,gl_secondary_geometry_updates,gl_countergate_geometry_bytes,gl_countergate_geometry_updates,"
        "gl_decal_geometry_bytes,gl_decal_geometry_updates,gl_teleport_geometry_bytes,gl_teleport_geometry_updates,"
        "gl_actor_geometry_bytes,gl_actor_geometry_updates,gl_pose_texture_bytes,gl_pose_texture_updates,"
        "gl_sprite_stream_bytes,gl_sprite_stream_updates,gl_hud_upload_bytes,gl_hud_upload_updates\n");
    }
  }
  ~Run() { if (file_) std::fclose(file_); }
  class Frame {
   public:
    Frame(Run& run, const char* level, int frame, std::size_t alive)
      : run_(run), level_(level), frame_(frame), alive_(alive) {
      if (run_.file_) { state_.cursor = start_ = Clock::now(); active = &state_; }
    }
    ~Frame() {
      if (!run_.file_) return;
      const auto end = Clock::now(); state_.charge(end); active = nullptr;
      const double total = std::chrono::duration<double, std::milli>(end - start_).count();
      std::fprintf(run_.file_, "%s,%d,%zu,%.6f", level_, frame_, alive_, total);
      for (double ms : state_.ms) std::fprintf(run_.file_, ",%.6f", ms);
      std::fprintf(run_.file_, ",%zu,%zu,%d,", state_.glDrawCalls, state_.glUploadBytes, state_.gpuFrame);
      if (state_.gpuFrame >= 0) std::fprintf(run_.file_, "%.6f", state_.gpuNanoseconds / 1e6);
      for (double ms : state_.queryMs) std::fprintf(run_.file_, ",%.6f", ms);
      for (std::size_t pass = 0; pass < GeometryUploadCount; ++pass)
        std::fprintf(run_.file_, ",%zu,%zu", state_.geometryBytes[pass], state_.geometryUpdates[pass]);
      std::fputc('\n', run_.file_);
    }
   private:
    Run& run_; const char* level_; int frame_; std::size_t alive_;
    State state_; Clock::time_point start_;
  };
 private:
  std::FILE* file_ = nullptr;
};
} // namespace webo::app::profile
