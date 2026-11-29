#include "app/AppEntry.h"
#include "assets/Box.h"
#include "assets/GameData.h"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace webo;

namespace {

void push(SDL_Event event) {
  if (SDL_PushEvent(&event) != 1) {
    std::cerr << "queue SDL menu input: " << SDL_GetError() << '\n';
    std::exit(1);
  }
}

void motion(int x, int y) {
  SDL_Event event{};
  event.type = SDL_MOUSEMOTION;
  event.motion.x = x;
  event.motion.y = y;
  event.motion.xrel = 1;
  push(event);
}

void click(int x, int y) {
  SDL_Event event{};
  event.type = SDL_MOUSEBUTTONDOWN;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.x = x;
  event.button.y = y;
  push(event);
  event.type = SDL_MOUSEBUTTONUP;
  push(event);
}

void tapBlank() {
  SDL_Event event{};
  event.type = SDL_FINGERDOWN;
  event.tfinger.touchId = 4;
  event.tfinger.fingerId = 1;
  event.tfinger.x = 0.875f;
  event.tfinger.y = 0.75f;
  push(event);
  event.type = SDL_FINGERUP;
  push(event);
}

void key(SDL_Scancode scancode, SDL_Keycode sym) {
  SDL_Event event{};
  event.type = SDL_KEYDOWN;
  event.key.keysym.scancode = scancode;
  event.key.keysym.sym = sym;
  push(event);
}

bool orange(const Image& image, int x, int y) {
  const auto* pixel = &image.rgba[(std::size_t(y) * image.width + x) * 4];
  return pixel[0] == 224 && pixel[1] == 128 && pixel[2] == 0;
}

bool musicMeterHasSegments(const Image& image, int lit) {
  const auto green = [&](int segment) {
    const int x = 232 + segment * 11;
    return image.rgba[(std::size_t(140) * image.width + x) * 4 + 1];
  };
  return green(lit - 1) == 255 && green(lit) == 0;
}

}  // namespace

int main() {
  const char* game = std::getenv("WEBOLUTION_GAME_DIR");
  if (!game || !*game) return 1;
  bool ok = true;
  const auto check = [&](bool condition, std::string_view message) {
    if (!condition) {
      std::cerr << message << '\n';
      ok = false;
    }
  };

  using app::SoundMenu;
  using shell::Screen;
  const auto root = std::filesystem::path(game);
  const auto library = AssetLibrary::open(root / "lemmings.box", root / "patch.box");
  if (!library) return 1;
  const auto strings = loadStrings(*library, "UK");
  if (!strings) return 1;
  const auto sound = SoundMenu::load(*library, *strings);
  if (!sound) return 1;
  for (const auto viewport : {app::LevelLayout{}, app::LevelLayout{720, 390}}) {
    const Image font{};
    const auto prepared = sound->prepare(font, 100, 0, {}, {}, viewport);
    const auto& music = prepared.rows[SoundMenu::Music];
    const auto& sfx = prepared.rows[SoundMenu::Sfx];
    for (int side = 0; side < 2; ++side)
      check(music.arrows[side].placement.destX == sfx.arrows[side].placement.destX,
            "volume arrows share columns");
    for (const int i : {SoundMenu::Music, SoundMenu::Sfx}) {
      const auto& row = prepared.rows[i];
      const auto& left = row.arrows[0].placement;
      const auto& right = row.arrows[1].placement;
      const auto& meter = *row.meter;
      const int lineY = left.destY + 12;
      const int gapX = (row.label.rows[0].border.bounds[2] + right.destX) / 2;
      for (const auto& [x, y] : {std::pair{left.destX, lineY}, {right.destX + right.width - 1, lineY},
                                {gapX, lineY}, {meter.front().bounds[0], meter.front().bounds[1]},
                                {meter.back().bounds[2] - 1, meter.back().bounds[3] - 1}})
        check(sound->hoverRowAt(x, y, 100, {}, {}, viewport) == i, "position hovers its volume row");
      const auto less = sound->hit(left.destX, lineY, 100, {}, {}, viewport);
      const auto more = sound->hit(right.destX, lineY, 100, {}, {}, viewport);
      const auto label = sound->hit(viewport.width() / 2, lineY, 100, {}, {}, viewport);
      check(less && less->row == i && less->direction == -1 && more && more->row == i &&
            more->direction == 1 && label && label->row == i && label->direction == -1,
            "volume click directions are left and label down, right up");
      check(!sound->hit(meter.front().bounds[0], meter.front().bounds[1], 100, {}, {}, viewport),
            "meter hover region has no click action");
      if (!viewport.portrait()) {
        const int paddingX = row.label.rows[0].border.bounds[2] - shell::MenuParams{}.panelPadX + 1;
        check(sound->hoverRowAt(paddingX, lineY, 100, {}, {}, viewport) == i &&
              !sound->hit(paddingX, lineY, 100, {}, {}, viewport),
              "landscape volume label padding highlights without changing the bus");
        check(!sound->hit(gapX, lineY, 100, {}, {}, viewport), "arrow gap has no click action");
      }
    }

    const auto& [left, top, right, bottom] =
        prepared.rows[SoundMenu::Accept].label.rows[0].border.bounds;
    const int middleX = (left + right) / 2;
    const int middleY = (top + bottom) / 2;
    for (const auto& [x, y] : {std::pair{left, middleY}, {right - 1, middleY},
                              {middleX, top}, {middleX, bottom - 1}}) {
      check(sound->hoverRowAt(x, y, 100, {}, {}, viewport) == SoundMenu::Accept,
            "painted Accept edge takes hover focus");
      const auto hit = sound->hit(x, y, 100, {}, {}, viewport);
      check(hit && hit->row == SoundMenu::Accept && hit->direction == 0,
            "painted Accept edge activates the row");
    }
    for (const auto& [x, y] : {std::pair{left - 1, middleY}, {right, middleY},
                              {middleX, top - 1}, {middleX, bottom}}) {
      check(!sound->hoverRowAt(x, y, 100, {}, {}, viewport) &&
            !sound->hit(x, y, 100, {}, {}, viewport), "one pixel outside the Accept plate misses");
    }
  }

  int phase = 0;
  constexpr int segmentsAfterFrontendClick = 6;
  const auto frontend = [&](const app::FrontendSession& session, int) {
    switch (phase++) {
      case 0: motion(320, 421); break;
      case 1:
        check(session.screen() == Screen::Menu && session.menuFocus() == 3 &&
              session.pointerX() == 320 && session.pointerY() == 421, "main menu hover follows cursor");
        click(320, 421);
        break;
      case 2:
        check(session.screen() == Screen::SoundOptions, "one main menu click opens Options");
        motion(320, 271);
        break;
      case 3:
        check(session.menuFocus() == SoundMenu::Sfx && session.pointerX() == 320 &&
              session.pointerY() == 271, "frontend Options hover follows cursor");
        motion(232, 241);
        break;
      case 4: {
        check(session.menuFocus() == SoundMenu::Music, "frontend Music meter takes hover focus");
        const auto slides = session.prepareSoundOptions();
        const auto& arrow = slides.rows[SoundMenu::Music].arrows[1].placement;
        click(arrow.destX + 1, arrow.destY + 1);
        break;
      }
      case 5: {
        const auto slides = session.prepareSoundOptions();
        const auto& meter = *slides.rows[SoundMenu::Music].meter;
        check(meter[segmentsAfterFrontendClick - 1].colour == std::array<std::uint8_t, 3>{0, 255, 0} &&
              meter[segmentsAfterFrontendClick].colour == std::array<std::uint8_t, 3>{255, 0, 0},
              "one frontend arrow click adds a Music meter segment");
        key(SDL_SCANCODE_UP, SDLK_UP); // Music wraps to Accept.
        key(SDL_SCANCODE_RETURN, SDLK_RETURN);
        break;
      }
      case 6:
        check(session.screen() == Screen::Menu, "Return on Accept leaves frontend Options");
        key(SDL_SCANCODE_RETURN, SDLK_RETURN);
        break;
      case 7: key(SDL_SCANCODE_RETURN, SDLK_RETURN); break;
      case 8: click(206, 204); break;
      default: check(false, "unexpected frontend frame"); push(SDL_Event{.type = SDL_QUIT}); break;
    }
  };

  int lastLevelFrame = -1;
  std::optional<int> pauseMenuCounter;
  const auto level = [&](const app::LevelFrameView& frame) {
    lastLevelFrame = frame.frame;
    check(frame.levelName == "MM_CLIMB_002", "opened Just Climb");
    switch (frame.frame) {
      case 0:
        key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
        motion(272, 170);
        break;
      case 1:
        pauseMenuCounter = frame.frontendConstructionCounter;
        check(frame.levelMenuOpen && frame.cursorX == 272 && frame.cursorY == 170 &&
              orange(frame.image, 364, 171), "in-level Options plate padding highlights");
        click(272, 170);
        break;
      case 2: {
        const bool opened = pauseMenuCounter && frame.frontendConstructionCounter == *pauseMenuCounter + 1;
        check(opened, "one click on painted Options opens it");
        break;
      }
      case 3:
        tapBlank();
        motion(320, 168);
        break;
      case 4:
        check(frame.cursorX == 320 && frame.cursorY == 168 && orange(frame.image, 300, 184),
              "mouse hover after a touch tap draws the cursor over SFX");
        motion(369, 112);
        break;
      case 5:
        check(frame.cursorX == 369 && frame.cursorY == 112 && orange(frame.image, 274, 108),
              "Music takes hover focus in the gap toward the right arrow");
        motion(320, 168);
        break;
      case 6: motion(232, 137); break;
      case 7:
        check(frame.cursorX == 232 && frame.cursorY == 137 && orange(frame.image, 274, 108),
              "Music takes hover focus at the meter");
        click(232, 137);
        break;
      case 8:
        check(musicMeterHasSegments(frame.image, segmentsAfterFrontendClick),
              "meter click leaves Music volume alone");
        click(371, 101);
        break;
      case 9:
        check(frame.cursorX == 371 && frame.cursorY == 101 &&
              musicMeterHasSegments(frame.image, segmentsAfterFrontendClick + 1),
              "one in-level Music arrow click adds one meter segment at the drawn cursor");
        key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
        motion(272, 170);
        break;
      case 10:
        check(frame.levelMenuOpen && frame.cursorX == 272 && frame.cursorY == 170 &&
              orange(frame.image, 364, 171), "queued hover reaches the dialog after leaving Options");
        click(272, 170);
        break;
      case 11:
        key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
        click(272, 170);
        break;
      case 12:
        check(pauseMenuCounter && frame.frontendConstructionCounter == *pauseMenuCounter + 5 &&
              frame.cursorX == 272 && frame.cursorY == 170,
              "one queued click reopens Options after leaving it in the same event batch");
        check(musicMeterHasSegments(frame.image, segmentsAfterFrontendClick),
              "Escape discards the in-level preview and restores the last accepted volume");
        push(SDL_Event{.type = SDL_QUIT});
        break;
    }
  };
  std::vector<std::string> args{"menupointer", "--frontend", "--frames", "14", "--game-dir", game};
  std::vector<char*> argv;
  for (auto& arg : args) argv.push_back(arg.data());
  const int result = app::runApplication(static_cast<int>(argv.size()), argv.data(), frontend, level);
  check(result == 0 && phase == 9 && lastLevelFrame == 12, "production menu input sequence completed");
  return ok ? 0 : 1;
}
