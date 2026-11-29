#include "app/FrontendSession.h"

#include "assets/Bitmap.h"
#include "assets/Box.h"
#include "assets/GameData.h"
#include "sim/RetailLevel.h"
#include "shell/MenuRender.h"

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace webo;

namespace {
int checks = 0, failures = 0;
void check(bool ok, std::string_view what) {
  ++checks;
  if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
std::array<unsigned char, 4> pixel(const Image& img, int x, int y) {
  const auto p = (static_cast<std::size_t>(y) * img.width + x) * 4;
  return {img.rgba[p], img.rgba[p + 1], img.rgba[p + 2], img.rgba[p + 3]};
}
}

int main() {
  const char* configured = std::getenv("WEBOLUTION_GAME_DIR");
  if (!configured || !*configured) {
    std::cout << "FrontendSession: SKIPPED (set WEBOLUTION_GAME_DIR to retail assets)\n";
    return 0;
  }
  const fs::path game(configured);
  auto library = AssetLibrary::open(game / "lemmings.box", game / "patch.box");
  if (!library) { std::cerr << library.error() << '\n'; return 1; }
  auto make = [&]() -> std::optional<app::FrontendSession> {
    auto s = app::FrontendSession::create(*library);
    if (!s) { check(false, s.error()); return std::nullopt; }
    return std::move(*s);
  };
  using shell::Screen;

  auto s = make();
  if (!s) return 1;
  check(s->screen() == Screen::Menu && s->constructionCounter() == 3,
        "retail-backed session starts at menu construction 3");
  check(s->pointerX() == 320 && s->pointerY() == 240 &&
        s->cursorState() == app::CursorState::NoLemming,
        "frontend cursor starts centered in normal state");
  auto logo = loadTexture(*library, "TEXTURES\\MAIN_LOGO.BMP");
  auto font = loadTexture(*library, "TEXTURES\\^FONT.BMP");
  auto uk = loadStrings(*library, "UK");
  check(logo && font && uk, "menu oracle assets load");
  if (logo && font && uk) {
    std::vector<std::string> labels;
    for (auto i : shell::kLabelIndices) labels.emplace_back((*uk)[i]);
    const auto oracle = shell::renderMainMenu(*logo, *font, labels, {}, shell::fontCells());
    const auto inRewrittenLogoArea = [](int x, int y) {
      return y >= 145 && y <= 166 && ((x >= 219 && x <= 247) || (x >= 265 && x <= 285));
    };
    bool outsideUnchanged = s->image().rgba.size() == oracle.rgba.size();
    for (int y = 0; y < 480 && outsideUnchanged; ++y) {
      for (int x = 0; x < 640 && outsideUnchanged; ++x) {
        if (!inRewrittenLogoArea(x, y))
          outsideUnchanged &= pixel(s->image(), x, y) == pixel(oracle, x, y);
      }
    }
    check(outsideUnchanged, "menu image equals renderMainMenu outside the rewritten W and B letter regions");
    const auto wStem = pixel(s->image(), 223, 154);
    const auto bBar = pixel(s->image(), 274, 159);
    const auto vFlareCleared = pixel(s->image(), 284, 148);
    check(wStem[0] > 235 && wStem[1] > 195 && wStem[2] < 25 &&
          bBar[0] > 235 && bBar[1] > 195 && bBar[2] < 25 &&
          vFlareCleared[0] > 180 && vFlareCleared[1] < 60,
          "menu logo replaces R->W and V->B with yellow strokes and restored V-flare background");
    auto cursorArt = loadTexture(*library, "TEXTURES\\_curNoLem.BMP");
    auto pressedArt = loadTexture(*library, "TEXTURES\\_curMseDwn.BMP");
    if (cursorArt) {
      const auto composed = s->composeFrame();
      bool texelMatch = true, backgroundMatch = true;
      for (int cy = 0; cy < 32; ++cy) for (int cx = 0; cx < 32; ++cx) {
        const auto src = pixel(*cursorArt, cx, cy);
        const auto actual = pixel(composed, 304 + cx, 224 + cy);
        if (src[0] || src[1] || src[2]) texelMatch &= actual == src;
        else backgroundMatch &= actual == pixel(s->image(), 304 + cx, 224 + cy);
      }
      check(texelMatch, "normal frontend cursor presents every non-key texel independently");
      check(backgroundMatch, "black-key cursor leaves independent scene background texels unchanged");
      check(pixel(composed, 0, 0) == pixel(s->image(), 0, 0), "cursor composition preserves distant background");
    } else check(false, "frontend normal cursor artwork loads independently");
    s->setPointer(0, 0);
    const auto clipped = s->composeFrame();
    check(s->pointerX() == 0 && s->pointerY() == 0 &&
          clipped.width == 640 && clipped.height == 480 && cursorArt &&
          pixel(clipped, 0, 0) == pixel(*cursorArt, 16, 16) &&
          pixel(clipped, 16, 16) == pixel(s->image(), 16, 16),
          "cursor is clipped at inclusive top-left without altering adjacent background");
    s->setPointer(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
    check(s->pointerX() == 0 && s->pointerY() == 480,
          "pointer clamp safely handles signed integer extremes");
    s->setPointer(std::numeric_limits<int>::max(), std::numeric_limits<int>::min());
    check(s->pointerX() == 640 && s->pointerY() == 0,
          "pointer clamp safely handles reversed signed integer extremes");
    s->setPointer(640, 480);
    const auto bottomRight = s->composeFrame();
    bool bottomRightTexel = false;
    if (cursorArt) for (int cy = 0; cy < 16 && !bottomRightTexel; ++cy) {
      for (int cx = 0; cx < 16 && !bottomRightTexel; ++cx) {
        const auto source = pixel(*cursorArt, cx, cy);
        if (source[0] || source[1] || source[2]) {
          bottomRightTexel = pixel(bottomRight, 624 + cx, 464 + cy) == source;
        }
      }
    }
    check(bottomRightTexel && pixel(bottomRight, 623, 463) == pixel(s->image(), 623, 463),
          "cursor clips at inclusive bottom-right with adjacent background unchanged");
    s->setPointer(320, 240);
    s->setButtons(true, false);
    check(s->cursorState() == app::CursorState::MouseDown, "left-held frontend cursor uses MouseDown");
    if (pressedArt) {
      const auto pressed = s->composeFrame();
      bool pressedTexels = true, pressedBackground = true;
      for (int cy = 0; cy < 32; ++cy) for (int cx = 0; cx < 32; ++cx) {
        const auto src = pixel(*pressedArt, cx, cy);
        const auto actual = pixel(pressed, 304 + cx, 224 + cy);
        if (src[0] || src[1] || src[2]) pressedTexels &= actual == src;
        else pressedBackground &= actual == pixel(s->image(), 304 + cx, 224 + cy);
      }
      check(pressedTexels && pressedBackground,
            "held frontend cursor presents independent pressed texels and keyed background");
    } else check(false, "frontend pressed cursor artwork loads independently");
    s->setButtons(false, true);
    check(s->cursorState() == app::CursorState::MouseDown, "right-held frontend cursor is MouseDown, not Grab");
    s->setButtons(true, true);
    check(s->cursorState() == app::CursorState::MouseDown, "both held frontend buttons retain MouseDown");
    s->setButtons(false, true);
    check(s->cursorState() == app::CursorState::MouseDown, "releasing one button retains other held state");
    s->setButtons(false, false);
    check(s->cursorState() == app::CursorState::NoLemming, "releasing both restores normal cursor");
    s->setButtons(true, false);
    s->setFocused(false);
    check(s->cursorState() == app::CursorState::Hidden && !s->leftHeld() && !s->rightHeld(),
          "focus loss hides cursor and clears held buttons");
    check(s->composeFrame().rgba == s->image().rgba,
          "hidden frontend cursor composes exactly the cursor-free base image");
    s->setFocused(true);
    check(s->cursorState() == app::CursorState::NoLemming, "focus regain restores normal cursor");
  }
  check(!s->clickMap(206, 204) && s->screen() == Screen::Menu,
        "map click before map has no effect");
  check(!s->click(0, 0) && s->screen() == Screen::Menu, "unrelated menu click ignored");
  check(s->click(320, 333) && s->screen() == Screen::Confirm && s->constructionCounter() == 4,
        "New Game click opens confirmation at construction 4");
  check(s->image().width == 640 && s->image().height == 480, "confirmation is native canvas size");

  // Check intact backdrop outside text and panels, red heading ink and initial Yes highlighting.
  auto back = loadTexture(*library, "TEXTURES\\SMALL_BACK.BMP");
  if (back) {
    const auto& img = s->image();
    for (const auto& [x, y] : {std::pair{0, 0}, {639, 479}, {80, 250}, {500, 260}, {100, 400}})
      check(pixel(img, x, y) == pixel(*back, x, y), "confirmation preserves SMALL_BACK at exterior sample");
    bool redHeading = false;
    for (int y = 250; y < 279; ++y) for (int x = 180; x < 460; ++x) {
      const auto p = pixel(img, x, y);
      redHeading |= p[0] > 180 && p[1] < 40 && p[2] < 40;
    }
    check(redHeading, "UK[129] heading contributes red font pixels around y=250");
    check(pixel(img, 260, 250) == pixel(*back, 260, 250) &&
          pixel(img, 380, 250) == pixel(*back, 380, 250), "heading has no panel padding");
    check(pixel(img, 283, 301) == std::array<unsigned char, 4>{64,64,64,255}, "Yes panel border at derived origin");
    check(pixel(img, 285, 305) == std::array<unsigned char, 4>{224,128,0,255}, "initial Yes row is highlighted");
    check(pixel(img, 287, 330) == std::array<unsigned char, 4>{64,64,64,255}, "No panel border at derived origin");
    check(pixel(img, 288, 331) == std::array<unsigned char, 4>{224,10,0,255}, "No row is unselected");
    check(pixel(img, 300, 363) == pixel(*back, 300, 363), "choice panel ends below row bounds");
    check(pixel(img, 300, 329) == pixel(*back, 300, 329), "No panel does not start one row early");
    if (font) {
      const auto c = shell::fontCells()['C' - ' '];
      bool found = false;
      for (int y = 0; y < shell::kLineHeight && !found; ++y) for (int x = 0; x < c.width && !found; ++x) {
        const int alpha = pixel(*font, c.x + x, c.y + y)[3];
        if (alpha == 0) continue;
        auto expected = pixel(*back, 272 + x, 250 + y);
        for (int channel = 0; channel < 3; ++channel)
          expected[channel] = (expected[channel] * (255 - alpha) + (channel == 0 ? 255 : 0) * alpha + 127) / 255;
        check(pixel(img, 272 + x, 250 + y) == expected, "heading C glyph starts at exact derived anchor and red tint");
        found = true;
      }
      check(found, "heading glyph oracle found nontransparent C pixel");
    }
  } else check(false, "SMALL_BACK loads");

  auto cancel = make();
  if (!cancel) return 1;
  cancel->pressReturn();
  check(cancel->click(320, 340) && cancel->screen() == Screen::Menu &&
        cancel->constructionCounter() == 5, "No click routes from Confirm to Menu5");
  check(cancel->pressReturn() == shell::Outcome::Handled && cancel->screen() == Screen::Confirm &&
        cancel->constructionCounter() == 6, "Return from Menu5 returns to Confirm6");
  check(cancel->pressReturn() == shell::Outcome::Handled && cancel->screen() == Screen::Map &&
        cancel->constructionCounter() == 7, "Return from Confirm6 routes to Map7");

  auto route = make();
  if (!route) return 1;
  route->pressReturn();
  check(route->pressReturn() == shell::Outcome::Handled && route->screen() == Screen::Map &&
        route->constructionCounter() == 5, "ordinary Return sequence reaches map at construction 5");
  auto map = app::MapScene::build(*library, {});
  check(map.has_value(), "map base scene loads");
  if (map) {
    bool baseUnchanged = true;
    for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x)
      if (x < 205 || x >= 436 || y < 440 || y >= 469)
        baseUnchanged &= pixel(route->image(), x, y) == pixel(map->image(), x, y);
    check(baseUnchanged, "map base pixels outside footer unchanged");
    bool border = true;
    for (int y = 441; y < 468; ++y) for (int x = 205; x < 436; ++x)
      if (x == 205 || x == 435 || y == 441 || y == 467)
        border &= pixel(route->image(), x, y) == std::array<unsigned char, 4>{64,64,64,255};
    check(border, "all 512 footer border pixels match observed native border");
    check(pixel(route->image(), 206, 442) == std::array<unsigned char, 4>{224,128,0,255},
          "map footer initially selected");
    bool blackText = false;
    for (int y = 440; y < 469; ++y) for (int x = 224; x < 417; ++x)
      blackText |= pixel(route->image(), x, y) == std::array<unsigned char, 4>{0,0,0,255};
    check(blackText, "map footer includes black label glyphs");
  }
  check(!route->click(0, 0) && !route->selectedLevel(), "map background click ignored");
  check(route->openLevelMenu() == shell::Outcome::Ignored &&
        route->closeLevelMenu(false) == shell::Outcome::Ignored && route->constructionCounter() == 5,
        "session rejects menu lifecycle calls while Map owns the frontend root");
  check(route->click(206, 204) && route->selectedLevel() == std::optional<std::string>{"MM_CLIMB_002"},
        "node at 206,204 selects MM_CLIMB_002");
  check(route->screen() == Screen::Level && route->constructionCounter() == 5, "node selection enters level with construction counter unchanged");
  check(route->openLevelMenu() == shell::Outcome::Handled && route->screen() == Screen::Dialog &&
        route->constructionCounter() == 7, "session semantic menu open constructs root and page");
  check(route->openLevelMenu() == shell::Outcome::Ignored && route->constructionCounter() == 7,
        "session cannot construct a second root while menu is owned");
  check(route->closeLevelMenu(false) == shell::Outcome::Handled && route->screen() == Screen::Level &&
        route->constructionCounter() == 7 &&
        route->selectedLevel() == std::optional<std::string>{"MM_CLIMB_002"} &&
        route->completionFlags() == std::array<std::int32_t, 102>{} && !route->outcome(),
        "Resume closes root without count or selected-level/progress/outcome mutation");
  check(route->openLevelMenu() == shell::Outcome::Handled && route->closeLevelMenu(true) == shell::Outcome::Handled &&
        route->constructionCounter() == 9 && route->screen() == Screen::Level,
        "session O-close uses a fresh root and preserves paused distinction in shell state");
  check(!route->click(206, 204) && route->selectedLevel() == std::optional<std::string>{"MM_CLIMB_002"},
        "repeated selection click is ignored after leaving map");
  if (!route->selectedLevel()) return 1;
  auto setup = sim::loadRetailLevel(*library, *route->selectedLevel());
  check(setup.has_value(), "selected retail level loads through sim::loadRetailLevel");
  if (setup) {
    sim::World world(*setup);
    for (int i = 0; i < 20; ++i) world.tick();
    check(world.spawned() >= 1, "selected level World spawns from its loaded setup");
  }

  shell::Frontend continueMenu;
  continueMenu.setHighlight(1);
  check(continueMenu.press(shell::Key::Return) == shell::Outcome::Handled &&
        continueMenu.screen() == Screen::Map && continueMenu.counter() == 4,
        "highlight-1 Return selects Continue map page");
  check(continueMenu.confirmChoice(true) == shell::Outcome::Ignored && continueMenu.screen() == Screen::Map,
         "confirmChoice is a no-op outside confirmation");
  check(shell::Frontend{}.activateMapFooter() == shell::Outcome::Ignored,
        "map footer semantic action ignored outside map");
  auto focusedClick = make();
  if (!focusedClick) return 1;
  check(!focusedClick->moveMenuFocus(0) && !focusedClick->moveMenuFocus(2) &&
        focusedClick->menuFocus() == 0, "focus adapter rejects invalid directions");
  check(focusedClick->moveMenuFocus(1) && focusedClick->menuFocus() == 1 &&
        focusedClick->click(320, 333) && focusedClick->screen() == Screen::Confirm,
        "New Game click selects its own row, not stale keyboard Continue focus");
  const auto confirmYesImage = focusedClick->image();
  check(focusedClick->moveMenuFocus(1) && focusedClick->menuFocus() == 1 &&
        pixel(focusedClick->image(), 288, 331) == std::array<unsigned char, 4>{224,128,0,255} &&
        focusedClick->screen() == Screen::Confirm,
        "confirmation focus advances to No and renders selected row");
  const auto confirmNoImage = focusedClick->image();
  bool unchangedOutsideChoices = true;
  for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x)
    if (y < 300 || y >= 358)
      unchangedOutsideChoices &= pixel(confirmYesImage, x, y) == pixel(confirmNoImage, x, y);
  check(unchangedOutsideChoices, "focus redraw preserves heading and backdrop outside choices");
  check(focusedClick->moveMenuFocus(-1) && focusedClick->menuFocus() == 0 &&
        focusedClick->moveMenuFocus(1) && focusedClick->menuFocus() == 1 &&
        focusedClick->pressReturn() == shell::Outcome::Handled &&
        focusedClick->screen() == Screen::Menu && focusedClick->menuFocus() == 0 &&
        focusedClick->constructionCounter() == 5,
        "confirmation arrows toggle and Return No resets menu focus");
  check(focusedClick->pressReturn() == shell::Outcome::Handled && focusedClick->menuFocus() == 0 &&
        focusedClick->image().rgba == confirmYesImage.rgba,
        "new Confirm resets Yes and invalidates stale No image");
  shell::Frontend confirmModel;
  confirmModel.press(shell::Key::Return);
  confirmModel.setHighlight(1);
  check(confirmModel.press(shell::Key::Return) == shell::Outcome::Handled &&
        confirmModel.screen() == Screen::Menu && confirmModel.highlight() == 0 && confirmModel.counter() == 5,
        "shell Return agrees with session for focused No");

  // Seed nonzero progress for the source-side cases.
  auto confirmProgress = make();
  if (!confirmProgress) return 1;
  confirmProgress->pressReturn(); confirmProgress->pressReturn();
  check(confirmProgress->clickMap(206, 204) &&
        confirmProgress->completeLevel(*library, {"MM_CLIMB_002", 1, 1, 1, 10, true}).has_value() &&
        confirmProgress->click(320, 360) && confirmProgress->click(320, 455),
        "source progress setup reaches menu after earned completion");
  const auto beforeNoFlags = confirmProgress->completionFlags();
  const auto beforeNoStates = confirmProgress->mapStates();
  check(beforeNoFlags[0] == 1 && confirmProgress->pressReturn() == shell::Outcome::Handled &&
        confirmProgress->moveMenuFocus(1) && confirmProgress->pressReturn() == shell::Outcome::Handled &&
        confirmProgress->screen() == Screen::Menu && confirmProgress->completionFlags() == beforeNoFlags &&
        confirmProgress->mapStates() == beforeNoStates,
        "keyboard No preserves source nonzero progress and map states");
  check(confirmProgress->pressReturn() == shell::Outcome::Handled && confirmProgress->menuFocus() == 0 &&
        confirmProgress->pressReturn() == shell::Outcome::Handled && confirmProgress->screen() == Screen::Map &&
        confirmProgress->completionFlags() == std::array<std::int32_t, 102>{},
        "fresh Yes clears source nonzero progress after keyboard No");
  {
    shell::Frontend language;
    language.setHighlight(2);
    check(language.press(shell::Key::Return) == shell::Outcome::Handled &&
          language.screen() == Screen::Language && language.counter() == 4 &&
          language.highlight() == 0 && language.nodeVtable() == shell::kVtableLanguage,
          "Language Selection activates page 0x0C with English focused");
  }
  shell::Frontend soundMenu;
  soundMenu.setHighlight(3);
  check(soundMenu.press(shell::Key::Return) == shell::Outcome::Handled &&
        soundMenu.screen() == Screen::SoundOptions && soundMenu.counter() == 4 &&
        soundMenu.highlight() == 0 && soundMenu.nodeVtable() == 0x4B24A8,
        "Options activates sound page 9 with Music focused");
  shell::Frontend quitMenu;
  quitMenu.setHighlight(4);
  check(quitMenu.press(shell::Key::Return) == shell::Outcome::Handled &&
        quitMenu.quitRequested() && quitMenu.screen() == Screen::Menu && quitMenu.counter() == 3,
        "Quit requests process exit without replacing the page");
  auto footer = make();
  if (!footer) return 1;
  footer->pressReturn(); footer->pressReturn();
  for (const auto& [x, y] : {std::pair{204, 455}, {436, 455}, {320, 440}, {320, 468}})
    check(!footer->click(x, y) && footer->screen() == Screen::Map, "outside footer hitbox does not leave map");
  check(footer->click(320,455) && footer->screen() == Screen::Menu &&
        footer->constructionCounter() == 6 && !footer->selectedLevel(),
        "footer activation rebuilds main menu without selecting a level");
  footer->pressReturn(); footer->pressReturn();
  check(footer->screen() == Screen::Map && footer->constructionCounter() == 8,
        "new game remains reachable after map footer");
  check(footer->pressReturn() == shell::Outcome::Handled && footer->screen() == Screen::Menu &&
        footer->constructionCounter() == 9, "SDL Return adapter activates sole focused footer");

  // At x=320, the UK Start New Game panel is 166 px wide and Play Current Game is 191 px wide.
  // Check their hit regions independently of the production hit helpers.
  check(uk && (*uk)[125] == "Start New Game" && (*uk)[126] == "Play Current Game",
        "independent UK panel-coordinate fixture uses the full loaded labels");
  auto currentGame = make();
  if (!currentGame) return 1;
  for (const bool progressed : {false, true}) {
    if (progressed) {
      currentGame->pressReturn(); currentGame->pressReturn();
      check(currentGame->clickMap(206, 204) &&
            currentGame->completeLevel(*library, {"MM_CLIMB_002", 1, 1, 1, 10, true}).has_value() &&
            currentGame->click(320, 360) && currentGame->click(320, 455),
            "SOURCE injected LevelOutcome prepares nonzero menu (not natural gameplay)");
    }
    const auto flags = currentGame->completionFlags();
    const auto states = currentGame->mapStates();
    check(flags[0] == (progressed ? 1 : 0), "mouse fixture has independently expected completion");
    auto prepared = *currentGame;
    prepared.moveMenuFocus(1); prepared.pressReturn();
    const auto preparedMapImage = prepared.image().rgba;
    for (int row = 0; row < 2; ++row) {
      const int left = row == 0 ? 218 : 206, right = row == 0 ? 422 : 435;
      const int top = row == 0 ? 321 : 350, bottom = row == 0 ? 348 : 377;
      const int centreY = row == 0 ? 334 : 363;
      const std::array interior{std::pair{320, centreY}, std::pair{left, centreY},
          std::pair{right - 1, centreY}, std::pair{320, top}, std::pair{320, bottom - 1},
          std::pair{left, top}, std::pair{right - 1, top},
          std::pair{left, bottom - 1}, std::pair{right - 1, bottom - 1}};
      const std::array exterior{std::pair{left - 1, centreY}, std::pair{right, centreY},
          std::pair{right + 1, centreY}, std::pair{320, top - 1},
          std::pair{320, bottom}, std::pair{320, bottom + 1}};
      for (int priorFocus = 0; priorFocus < 5; ++priorFocus) {
        auto menu = *currentGame;
        for (int i = 0; i < priorFocus; ++i) menu.moveMenuFocus(1);
        const int counter = menu.constructionCounter();
        for (const auto& [x, y] : interior) {
          auto hit = menu;
          check(hit.click(x, y) && hit.screen() == (row == 0 ? Screen::Confirm : Screen::Map) &&
                hit.menuFocus() == row && hit.constructionCounter() == counter + 1 &&
                hit.completionFlags() == flags && hit.mapStates() == states && !hit.selectedLevel(),
                "supported centre/edge/corner activates own row from every prior focus, preserving progress");
          if (row == 1) check(hit.image().rgba == preparedMapImage,
                "Play Current Game presents the prepared current-progress map");
        }
        for (const auto& [x, y] : exterior) {
          auto miss = menu;
          check(!miss.click(x, y) && miss.screen() == Screen::Menu &&
                miss.menuFocus() == priorFocus && miss.constructionCounter() == counter &&
                miss.completionFlags() == flags && miss.mapStates() == states && !miss.selectedLevel(),
                "half-open right/bottom and adjacent exterior pixels preserve page/focus/progress");
        }
        for (const auto& [x, y] : {std::pair{320, 348}, {320, 349}, {320, 377}, {320, 378},
                                  {0, 0}, {639, 479}}) {
          auto miss = menu;
          check(!miss.click(x, y) && miss.screen() == Screen::Menu &&
                miss.menuFocus() == priorFocus && miss.constructionCounter() == counter &&
                miss.completionFlags() == flags && miss.mapStates() == states && !miss.selectedLevel(),
                "inter-row gaps and distant exterior do not mutate menu");
        }
        auto language = menu;
        check(language.click(320, 392) && language.screen() == Screen::Language &&
              language.constructionCounter() == counter + 1 && language.menuFocus() == 0 &&
              language.completionFlags() == flags && language.mapStates() == states &&
              !language.selectedLevel(),
              "Language Selection click opens the page from every prior focus and preserves progress");
        auto sound = menu;
        check(sound.click(320, 421) && sound.screen() == Screen::SoundOptions &&
              sound.constructionCounter() == counter + 1 && sound.menuFocus() == 0 &&
              sound.completionFlags() == flags && sound.mapStates() == states && !sound.selectedLevel(),
              "Options click opens the sound page from every prior focus and preserves progress");
        auto quit = menu;
        check(quit.click(320, 450) && quit.quitRequested() && quit.screen() == Screen::Menu &&
              quit.menuFocus() == 4 && quit.constructionCounter() == counter &&
              quit.completionFlags() == flags && quit.mapStates() == states && !quit.selectedLevel(),
              "Quit activates from every prior focus and preserves progress");
      }
    }
    auto no = *currentGame;
    check(no.click(320, 334) && no.completionFlags() == flags && no.mapStates() == states &&
          no.click(320, 340) && no.screen() == Screen::Menu && no.completionFlags() == flags &&
          no.mapStates() == states && !no.selectedLevel(), "New Game then No preserves mouse fixture progress");
    auto yes = *currentGame;
    check(yes.click(320, 334) && yes.completionFlags() == flags && yes.click(320, 310) &&
          yes.screen() == Screen::Map && yes.completionFlags() == std::array<std::int32_t, 102>{} &&
          yes.mapStates() == s->mapStates() && !yes.selectedLevel(),
          "only existing Yes action clears progress after New Game click");
  }

  std::cout << checks << " checks, " << failures << " failures\n";
  return failures ? 1 : 0;
}
