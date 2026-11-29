#include "sim/World.h"

#include <cstdio>
#include <cstdlib>

using namespace webo::sim;

namespace {
void check(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
}  // namespace

int main() {
  LevelSetup setup;
  setup.terrain = Terrain(256, 96);
  setup.terrain.fillBox(0, 41, 256, 55, Material::Earth);
  setup.teleports = {{74, 32, 12, 8, 200, 40}, {194, 32, 12, 8, 80, 40}};
  setup.totalLemmings = 0;
  setup.saveTarget = 0;
  setup.skills.fill(1);
  World world(std::move(setup));
  Lemming lemming;
  lemming.x = 80;
  lemming.y = 40;
  lemming.facing = Facing::Left;
  lemming.state = State::Walker;
  world.place(lemming);

  int departures = 0;
  int arrivals = 0;
  world.setGadgetObserver([&](World::GadgetUse use, std::size_t pad, const Lemming& actor) {
    if (use == World::GadgetUse::TeleportDeparture) {
      check(pad == 0 && actor.x == 80, "departure event at the source pad");
      ++departures;
    } else if (use == World::GadgetUse::TeleportArrival) {
      check(pad == 1 && actor.x == 200, "arrival event at the destination pad");
      ++arrivals;
    }
  });

  const auto& actor = world.lemmings().front();
  for (int i = 0; i < 3; ++i) {
    world.advanceElapsedMs(200);
    check(actor.state == State::Teleporting && actor.x == 80 && actor.y == 40,
          "departure spin stays at its source for the existing delay");
  }
  world.advanceElapsedMs(200);
  check(departures == 1 && arrivals == 1, "teleport cues occur once, on entry and relocation");
  check(actor.teleportPadsLatched == std::vector<std::size_t>{0, 1},
        "arrival immediately latches the partner pad");

  for (int i = 0; i < 3; ++i) {
    check(actor.state == State::TeleportArrival && actor.frame == i && actor.x == 200 &&
              actor.y == 40 && actor.facing == Facing::Left,
          "arrival spin starts at frame zero and holds the destination pose");
    for (int s = int(Skill::Climber); s <= int(Skill::Digger); ++s)
      check(!world.canAssign(0, static_cast<Skill>(s)), "arrival rejects skill assignments");
    world.advanceElapsedMs(100);
    check(actor.state == State::TeleportArrival && actor.frame == i && actor.x == 200,
          "partial updates do not advance the arrival state or move the actor");
    world.advanceElapsedMs(100);
  }
  check(actor.state == State::Walker && actor.x == 200 && world.canAssign(0, Skill::Builder),
        "walking and skill eligibility resume after the spin");
  world.advanceElapsedMs(200);
  check(actor.state == State::Walker && actor.x < 200 && departures == 1 && arrivals == 1,
        "the actor walks out facing left without re-entering the partner pad");
}
