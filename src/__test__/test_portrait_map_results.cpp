#include "app/FrontendSession.h"
#include "app/LevelLayout.h"
#include "app/MapScene.h"
#include "app/ResultsScene.h"
#include "assets/Box.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>

using namespace webo;

namespace {

int failCount = 0;

void check(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    ++failCount;
  }
}

bool hasBrightPixel(const Image& image, int x0, int y0, int x1, int y1) {
  for (int y = std::max(0, y0); y < std::min(image.height, y1); ++y) {
    for (int x = std::max(0, x0); x < std::min(image.width, x1); ++x) {
      const auto* px = image.rgba.data() + (static_cast<std::size_t>(y) * image.width + x) * 4;
      if (px[0] > 80 || px[1] > 80 || px[2] > 80) return true;
    }
  }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  const std::filesystem::path game = argc > 1 ? argv[1] : "Lemmings Revolution";
  auto lib = AssetLibrary::open(game / "lemmings.box", game / "patch.box");
  if (!lib) {
    std::cerr << lib.error() << '\n';
    return 1;
  }

  // 1. LevelLayout::minTouchTarget scales up when CSS width < kPortraitWidth.
  const app::LevelLayout phone390{844, 390};
  const app::LevelLayout phone320{692, 320};
  const app::LevelLayout landscape{};
  check(phone390.minTouchTarget(48) == 48, "390 CSS px keeps 48 render px touch target");
  check(phone320.minTouchTarget(48) == 59, "320 CSS px scales 48 CSS px up to 59 render px");
  check(phone320.minTouchTarget(48) * 320 >= 48 * 390, "scaled target stays >= 48 CSS px");
  check(landscape.minTouchTarget(48) == 48, "landscape minTouchTarget unchanged");

  // 2. MapScene::pickPortraitNode: >= 48 CSS px targets, nearest-wins overlap, locked nodes unselectable.
  const std::array<std::int32_t, 102> initialFlags{};
  auto map = app::MapScene::build(*lib, initialFlags);
  check(map.has_value(), "MapScene builds");
  if (map) {
    constexpr int mapTop = 311, mapW = 390, mapH = 293, target = 48;
    const auto center0 = map->nodeCenter(0);
    const auto center1 = map->nodeCenter(1);
    const auto center2 = map->nodeCenter(2);
    const auto p0x = static_cast<int>(std::lround(center0[0] * mapW / 640.0));
    const auto p0y = static_cast<int>(std::lround(mapTop + center0[1] * mapH / 480.0));
    const auto p1y = static_cast<int>(std::lround(mapTop + center1[1] * mapH / 480.0));
    const auto p2x = static_cast<int>(std::lround(center2[0] * mapW / 640.0));
    const auto p2y = static_cast<int>(std::lround(mapTop + center2[1] * mapH / 480.0));

    check(map->pickPortraitNode(p0x - 24, p0y, 0, mapTop, mapW, mapH, target) == 0,
          "node 0 left 48px edge hits");
    check(map->pickPortraitNode(p0x + 24, p0y, 0, mapTop, mapW, mapH, target) == 0,
          "node 0 right 48px edge hits");
    check(map->pickPortraitNode(p0x, p0y - 24, 0, mapTop, mapW, mapH, target) == 0,
          "node 0 top 48px edge hits");
    check(!map->pickPortraitNode(p0x - 26, p0y, 0, mapTop, mapW, mapH, target).has_value(),
          "outside node 0 48px box misses");

    check(map->pickPortraitNode(p2x - 24, p2y, 0, mapTop, mapW, mapH, target) == 2,
          "node 2 left 48px edge hits");
    check(map->pickPortraitNode(p2x, p2y + 24, 0, mapTop, mapW, mapH, target) == 2,
          "node 2 bottom 48px edge hits");

    // Overlap between node 0 and node 1 picks nearest center.
    const int midY = (p0y + p1y) / 2;
    check(map->pickPortraitNode(p0x, midY - 2, 0, mapTop, mapW, mapH, target) == 0,
          "overlap closer to node 0 picks node 0");
    check(map->pickPortraitNode(p0x, midY + 2, 0, mapTop, mapW, mapH, target) == 1,
          "overlap closer to node 1 picks node 1");

    // Locked node center (node 50) stays unselectable.
    const auto lockedC = map->nodeCenter(50);
    const int lx = static_cast<int>(std::lround(lockedC[0] * mapW / 640.0));
    const int ly = static_cast<int>(std::lround(mapTop + lockedC[1] * mapH / 480.0));
    check(!map->pickPortraitNode(lx, ly, 0, mapTop, mapW, mapH, target).has_value(),
          "locked node center stays unselectable");

    // drawPortraitHover even with topY < 0 stays readable (draws bright text, not black-on-black).
    auto font = loadTexture(*lib, "TEXTURES\\^FONT.BMP");
    check(font.has_value(), "font loads");
    if (font) {
      Image targetImg{390, 460, AlphaMode::Opaque, std::vector<std::uint8_t>(390u * 460u * 4u, 0)};
      for (std::size_t i = 3; i < targetImg.rgba.size(); i += 4) targetImg.rgba[i] = 255;
      map->drawPortraitHover(targetImg, *font, 0, -1, 390);
      check(hasBrightPixel(targetImg, 0, 0, 390, 100),
            "drawPortraitHover remains readable when topY < 0");
    }
  }

  // 3. ResultsScene portrait layout: readable counts/message and stacked buttons >= 48 CSS px.
  const app::LevelOutcome winOutcome{"MM_CLIMB_002", 3, 10, 1, 200, true};
  const app::LevelOutcome lossOutcome{"MM_CLIMB_002", 0, 10, 1, 0, false};
  auto winResults = app::ResultsScene::build(*lib, winOutcome);
  auto lossResults = app::ResultsScene::build(*lib, lossOutcome);
  check(winResults.has_value() && lossResults.has_value(), "ResultsScene builds win and loss");
  if (winResults && lossResults) {
    for (const auto& vp : {phone390, phone320}) {
      const Image winImg = winResults->portraitImage(vp);
      const Image lossImg = lossResults->portraitImage(vp);
      check(winImg.width == vp.width() && winImg.height == vp.height(), "win portrait image size");
      check(lossImg.width == vp.width() && lossImg.height == vp.height(), "loss portrait image size");

      // Find Continue button on win results by scanning center column x = width / 2.
      int winHitCount = 0;
      for (int y = 0; y < vp.height(); ++y) {
        if (winResults->actionAt(vp.width() / 2, y, vp) == app::ResultAction::Continue) ++winHitCount;
      }
      check(winHitCount >= vp.minTouchTarget(48), "win Continue button >= minTouchTarget tall");

      // Find stacked Retry, Continue, Quit buttons on loss results.
      int retryMinY = vp.height(), retryMaxY = -1;
      int contMinY = vp.height(), contMaxY = -1;
      int quitMinY = vp.height(), quitMaxY = -1;
      for (int y = 0; y < vp.height(); ++y) {
        const auto act = lossResults->actionAt(vp.width() / 2, y, vp);
        if (act == app::ResultAction::Retry) { retryMinY = std::min(retryMinY, y); retryMaxY = std::max(retryMaxY, y); }
        else if (act == app::ResultAction::Continue) { contMinY = std::min(contMinY, y); contMaxY = std::max(contMaxY, y); }
        else if (act == app::ResultAction::Quit) { quitMinY = std::min(quitMinY, y); quitMaxY = std::max(quitMaxY, y); }
      }
      const int minH = vp.minTouchTarget(48);
      check(retryMaxY - retryMinY + 1 >= minH && contMaxY - contMinY + 1 >= minH &&
                quitMaxY - quitMinY + 1 >= minH,
            "all loss buttons >= minTouchTarget tall");
      check(retryMaxY < contMinY && contMaxY < quitMinY, "loss buttons stacked top-to-bottom");
    }

    // Landscape ResultsScene remains 640x480 and unchanged hit area.
    check(winResults->image().width == 640 && winResults->image().height == 480, "landscape results size");
    check(winResults->actionAt(320, 360) == app::ResultAction::Continue, "landscape Continue hit");
    check(lossResults->actionAt(320, 360) == app::ResultAction::Retry &&
              lossResults->actionAt(320, 390) == app::ResultAction::Continue &&
              lossResults->actionAt(320, 420) == app::ResultAction::Quit,
          "landscape loss buttons unchanged");
  }

  // 4. FrontendSession portrait map -> level -> results -> Retry/Continue/Quit flow.
  auto session = app::FrontendSession::create(*lib);
  check(session.has_value(), "FrontendSession creates");
  if (session) {
    session->pressReturn(phone390);
    session->pressReturn(phone390);
    check(session->screen() == shell::Screen::Map, "navigated to Map");
    const Image portraitMap = session->composeFrame(phone390);
    check(portraitMap.width == 390 && portraitMap.height == 844, "portrait map frame size");

    // Edge tap on node 0 enters level; locked node does not.
    check(!session->click(280, 455, phone390) && session->screen() == shell::Screen::Map,
          "portrait locked node tap ignored");
    check(session->click(104, 435, phone390) && session->screen() == shell::Screen::Level &&
              session->selectedLevel() == "MM_CLIMB_002",
          "portrait unlocked node 48px edge tap starts MM_CLIMB_002");

    check(session->completeLevel(*lib, lossOutcome).has_value() &&
              session->screen() == shell::Screen::Results,
          "completeLevel loss enters Results");
    const Image portraitLoss = session->composeFrame(phone390);
    check(portraitLoss.width == 390 && portraitLoss.height == 844, "portrait loss results size");

    // Tap Retry (y = 596 on 390x844).
    check(session->click(195, 596, phone390) && session->screen() == shell::Screen::Level &&
              session->selectedLevel() == "MM_CLIMB_002",
          "portrait Retry restarts level");

    check(session->completeLevel(*lib, winOutcome).has_value() &&
              session->screen() == shell::Screen::Results,
          "completeLevel win enters Results");
    const Image portraitWin = session->composeFrame(phone390);
    check(portraitWin.width == 390 && portraitWin.height == 844, "portrait win results size");
    // Tap Continue (y = 623 on 390x844).
    check(session->click(195, 623, phone390) && session->screen() == shell::Screen::Map,
          "portrait win Continue returns to Map");
  }

  std::cout << "test_portrait_map_results: " << failCount << " failures\n";
  return failCount ? 1 : 0;
}
