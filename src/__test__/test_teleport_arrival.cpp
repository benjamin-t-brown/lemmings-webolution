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

void checkWalkerArrival() {
  LevelSetup setup;
  setup.terrain = Terrain(256, 96);
  setup.terrain.fillBox(0, 41, 256, 55, Material::Earth);
  setup.teleports = {{74, 32, 12, 8, 200, 40, 0.35}, {194, 32, 12, 8, 80, 40, 0.0}};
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
  // teleport-timing-001: the pull-in and the hidden pad wait both keep the source pose.
  const int departureTicks = world.rules().teleportPullTicks + 2;  // 350 ms rounds up at 5 Hz
  for (int i = 0; i < departureTicks; ++i) {
    world.advanceElapsedMs(200);
    check(actor.state == State::Teleporting && actor.x == 80 && actor.y == 40,
          "departure holds the source cell through the spin and authored wait");
    check(departures == 1 && arrivals == 0, "arrival cue waits for relocation");
  }
  world.advanceElapsedMs(200);
  check(departures == 1 && arrivals == 1, "teleport cues occur once, on entry and relocation");
  check(actor.teleportPadsLatched == std::vector<std::size_t>{0, 1},
        "arrival immediately latches the partner pad");

  for (int i = 0; i < world.rules().teleportArrivalTicks; ++i) {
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
  check(actor.state == State::Walker && actor.x == 194 && world.canAssign(0, Skill::Builder),
        "walking and skill eligibility resume six cells out in the incoming facing");
  world.advanceElapsedMs(200);
  check(actor.state == State::Walker && actor.x < 194 && departures == 1 && arrivals == 1,
        "the actor walks out facing left without re-entering the partner pad");
}

World makePadWorld(int startX) {
  LevelSetup setup;
  setup.terrain = Terrain(256, 96);
  setup.terrain.fillBox(0, 41, 256, 55, Material::Earth);
  setup.teleports = {{40, 36, 4, 4, 100, 40, 0.0}, {94, 32, 12, 8, 40, 40, 0.0}};
  setup.skills.fill(1);
  World world(std::move(setup));
  Lemming lemming;
  lemming.x = startX;
  lemming.y = 40;
  lemming.state = State::Walker;
  world.place(lemming);
  return world;
}

void checkBuilderCapture() {
  auto world = makePadWorld(39);
  check(world.assign(0, Skill::Builder), "assign Builder just before the source pad");
  const auto& actor = world.lemmings().front();
  int departures = 0;
  int arrivals = 0;
  world.setGadgetObserver([&](World::GadgetUse use, std::size_t pad, const Lemming& lemming) {
    if (use == World::GadgetUse::TeleportDeparture) {
      check(pad == 0 && lemming.state == State::Builder && lemming.x == 40 && lemming.y == 39,
            "the first stair moves the Builder's feet inside the pad");
      ++departures;
    } else if (use == World::GadgetUse::TeleportArrival) {
      check(pad == 1 && lemming.x == 100 && lemming.y == 40, "the Builder reaches the partner");
      ++arrivals;
    }
  });

  for (int i = 0; i < 60 && actor.x <= 106; ++i)
    world.advanceElapsedMs(200);
  check(departures == 1 && arrivals == 1 && actor.state == State::Walker && actor.x > 106,
        "the Builder cancels its skill, exits the partner as a Walker, and does not re-enter");
  check(actor.bricksLeft == 0 && world.terrain().at(40, 40) == Material::Built &&
            !world.terrain().solid(41, 39),
        "the completed brick remains and capture stops the next brick");
  world.advanceElapsedMs(200);
  check(actor.teleportPadsLatched.empty(), "the partner rearms after the actor leaves it");
}

void checkBuilderClearsPad() {
  auto world = makePadWorld(35);
  check(world.assign(0, Skill::Builder), "assign Builder early enough to clear the pad");
  const auto& actor = world.lemmings().front();
  for (int i = 0; i < 60 && actor.x <= 44; ++i) {
    world.advanceElapsedMs(200);
    check(actor.state == State::Builder, "the pad does not interrupt the stairs above it");
    if (actor.x >= 40)
      check(actor.y < 36, "the Builder's feet clear the top face as it crosses the pad");
  }
  check(actor.x == 45, "the Builder crosses the full width of the pad");
}

void checkBlockerCapture() {
  auto world = makePadWorld(40);
  check(world.assign(0, Skill::Blocker) && world.terrain().blockerField(40, 40),
        "assign Blocker inside the pad and stamp its field");
  world.advanceElapsedMs(200);
  check(world.lemmings().front().state == State::Teleporting &&
            !world.terrain().blockerField(40, 40),
        "capturing the Blocker removes its field from the source");
}
}  // namespace

int main() {
  checkWalkerArrival();
  checkBuilderCapture();
  checkBuilderClearsPad();
  checkBlockerCapture();
}
