#include "app/FrontendSession.h"
#include "app/MenuLogo.h"
#include "app/PreparedLevelLayers.h"

#include "app/EnglishStrings.h"
#include "shell/HudText.h"
#include "shell/MenuRender.h"
#include "shell/PauseCaption.h"

#include <string_view>
#include <cctype>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace webo::app {
namespace {

// The two original 640x480 backdrops leave black space around the splash.
constexpr LevelButton kMainSplash{104, 4, 432, 316};
constexpr LevelButton kConfirmSplash{164, 4, 312, 234};
constexpr int kSplashMargin = 12, kConfirmHeadingSpace = 37;

struct PortraitMenuLayout {
  LevelButton splash, source;
  int firstRowY, rowStep;

  LevelButton row(int index, std::string_view label) const {
    return portraitTextButton(label, firstRowY + index * rowStep, rowStep - 4);
  }
};

PortraitMenuLayout portraitMenuLayout(LevelLayout viewport, int rowCount, bool confirming) {
  const auto source = confirming ? kConfirmSplash : kMainSplash;
  const int rowStep = std::clamp(viewport.height() / 11, 34, 44);
  const int rowsHeight = rowCount * rowStep - 4;
  const int gap = kSplashMargin + (confirming ? kConfirmHeadingSpace : 0);
  const int availableHeight = viewport.height() - 2 * kSplashMargin - gap - rowsHeight;
  const int width = std::min(viewport.width() - 2 * kSplashMargin, availableHeight * source.width / source.height);
  const int height = width * source.height / source.width;
  const int top = (viewport.height() - height - gap - rowsHeight) / 2;
  return {{(viewport.width() - width) / 2, top, width, height}, source, top + height + gap, rowStep};
}

Image portraitSplash(const Image& original, LevelLayout viewport, const PortraitMenuLayout& layout) {
  Image frame{viewport.width(), viewport.height(), AlphaMode::Opaque, {}};
  frame.rgba.resize(frame.pixelCount() * 4);
  for (std::size_t i = 3; i < frame.rgba.size(); i += 4) frame.rgba[i] = 255;
  const auto& [left, top, width, height] = layout.splash;
  const auto& source = layout.source;
  for (int y = 0; y < height; ++y) {
    const int sy = source.y + y * source.height / height;
    for (int x = 0; x < width; ++x) {
      const int sx = source.x + x * source.width / width;
      const auto src = (std::size_t(sy) * original.width + sx) * 4;
      const auto dst = (std::size_t(top + y) * frame.width + left + x) * 4;
      std::copy_n(original.rgba.data() + src, 4, frame.rgba.data() + dst);
    }
  }
  return frame;
}

struct PortraitMapLayout {
  int titleY = -1;
  int hoverTop = -1;
  int mapTop = 0;
  int mapWidth = kPortraitWidth;
  int mapHeight = 293;
  int touchTarget = 48;
  LevelButton footerButton{};
};

PortraitMapLayout portraitMapLayout(LevelLayout viewport, std::string_view footerLabel) {
  const int mapWidth = viewport.width();
  const int mapHeight = (mapWidth * kGameHeight + kGameWidth / 2) / kGameWidth;
  const int buttonH = viewport.minTouchTarget(48);
  const int touchTarget = viewport.minTouchTarget(48);
  constexpr int titleH = shell::kLineHeight, titleGap = 8, hoverH = 91, hoverGap = 12, footerGap = 20;
  constexpr int fullH = titleH + titleGap + hoverH + hoverGap;
  int titleY = -1, hoverTop = -1, mapTop = 0, footerY = 0;
  if (viewport.height() >= fullH + mapHeight + footerGap + buttonH) {
    const int totalH = fullH + mapHeight + footerGap + buttonH;
    titleY = (viewport.height() - totalH) / 2;
    hoverTop = titleY + titleH + titleGap;
    mapTop = hoverTop + hoverH + hoverGap;
    footerY = mapTop + mapHeight + footerGap;
  } else {
    footerY = std::max(mapHeight + 8, viewport.height() - buttonH - 8);
    mapTop = std::max(0, (footerY - mapHeight) / 2);
    if (mapTop >= titleH + 8) titleY = 4;
    if (mapTop >= hoverH + 8) hoverTop = mapTop - hoverH - 4;
  }
  return {titleY, hoverTop, mapTop, mapWidth, mapHeight, touchTarget,
          portraitTextButton(footerLabel, footerY, buttonH)};
}

Image portraitScaledMap(const Image& source, LevelLayout viewport, int top, int width, int height) {
  Image frame{viewport.width(), viewport.height(), AlphaMode::Opaque, {}};
  frame.rgba.resize(frame.pixelCount() * 4);
  for (std::size_t i = 3; i < frame.rgba.size(); i += 4) frame.rgba[i] = 255;
  for (int y = 0; y < height && top + y < frame.height; ++y) {
    if (top + y < 0) continue;
    const double fy = std::clamp((y + 0.5) * source.height / height - 0.5, 0.0, double(source.height - 1));
    const int y0 = static_cast<int>(fy);
    const int y1 = std::min(y0 + 1, source.height - 1);
    const double wy = fy - y0;
    for (int x = 0; x < width && x < frame.width; ++x) {
      const double fx = std::clamp((x + 0.5) * source.width / width - 0.5, 0.0, double(source.width - 1));
      const int x0 = static_cast<int>(fx);
      const int x1 = std::min(x0 + 1, source.width - 1);
      const double wx = fx - x0;
      const auto* p00 = source.rgba.data() + (std::size_t(y0) * source.width + x0) * 4;
      const auto* p10 = source.rgba.data() + (std::size_t(y0) * source.width + x1) * 4;
      const auto* p01 = source.rgba.data() + (std::size_t(y1) * source.width + x0) * 4;
      const auto* p11 = source.rgba.data() + (std::size_t(y1) * source.width + x1) * 4;
      auto* dst = frame.rgba.data() + (std::size_t(top + y) * frame.width + x) * 4;
      for (int c = 0; c < 3; ++c) {
        const double topRow = p00[c] * (1.0 - wx) + p10[c] * wx;
        const double botRow = p01[c] * (1.0 - wx) + p11[c] * wx;
        dst[c] = static_cast<std::uint8_t>(std::lround(topRow * (1.0 - wy) + botRow * wy));
      }
      dst[3] = 255;
    }
  }
  return frame;
}

} // namespace

std::expected<FrontendSession, std::string> FrontendSession::create(
    const AssetLibrary& library, std::shared_ptr<save::SaveStore> store,
    std::shared_ptr<save::SaveSink> languageFile) {
  // Missing saves start empty. Unreadable or wrong-size saves report a
  // diagnostic and remain on disk until a successful write.
  save::SavedGame loadedImage;
  std::optional<std::string> loadError;
  if (store) {
    if (auto loaded = store->load()) {
      loadedImage = *loaded;
    } else {
#ifdef __EMSCRIPTEN__
      return std::unexpected("cannot load saved progress: " + loaded.error());
#else
      loadError = loaded.error();
      std::fprintf(stderr,
                   "save: %s; starting with empty progress (the file is left untouched until a "
                   "later save succeeds)\n", loadError->c_str());
#endif
    }
  }
  const auto loadedFlags = loadedImage.nodeFlags(MapScene::nodeMapping());

  auto logo = loadTexture(library, "TEXTURES\\MAIN_LOGO.BMP");
  auto background = loadTexture(library, "TEXTURES\\SMALL_BACK.BMP");
  auto font = loadTexture(library, "TEXTURES\\^FONT.BMP");
  auto strings = loadEnglishStrings(library);
  auto map = MapScene::build(library, loadedFlags);
  auto cursor = RuntimeCursor::load(library);
  if (!logo) return std::unexpected(logo.error());
  if (!background) return std::unexpected(background.error());
  if (!font) return std::unexpected(font.error());
  if (!strings) return std::unexpected(strings.error());
  if (!map) return std::unexpected(map.error());
  if (!cursor) return std::unexpected(cursor.error());
  if (logo->width != 640 || logo->height != 480 ||
      background->width != 640 || background->height != 480 || strings->size() <= 129)
    return std::unexpected("frontend requires native-size backgrounds and UK strings through 129");
  rewriteMenuLogo(*logo);

  FrontendSession result;
  auto sound = SoundMenu::load(library, *strings);
  if (!sound) return std::unexpected(sound.error());
  result.soundMenu_ = std::move(*sound);
  const auto& cells = shell::fontCells();
  for (const auto index : shell::kLabelIndices)
    result.menuLabels_.emplace_back((*strings)[index]);
  result.menuBackdrop_ = *logo;
  shell::MenuParams menuParams;
  menuParams.highlight = result.menuFocus();
  result.menu_ = shell::renderMainMenu(*logo, *font, result.menuLabels_, menuParams, cells);
  for (std::size_t row = 0; row < result.menuBoxes_.size(); ++row) {
    const auto& label = result.menuLabels_[row];
    const int left = shell::labelLeft(label, cells, menuParams.xWord);
    const int top = menuParams.baseY + static_cast<int>(row) * menuParams.rowStep + menuParams.panelTop;
    result.menuBoxes_[row] = {left - menuParams.panelPadX, top,
        left + shell::textWidth(label, cells) + menuParams.panelPadX, top + menuParams.panelHeight};
  }

  // Selector 0x0C uses MAIN_LOGO and the shared row origin (0x48E197).
  // UK[115] is the original first choice and the clone's only current language.
  result.languageLabels_ = {std::string((*strings)[115])};
  const auto& english = result.languageLabels_;
  const shell::MenuParams languageParams;
  result.languageImage_ = shell::renderMainMenu(*logo, *font, english, languageParams, cells);
  result.languageBoxes_[0] = shell::menuPlateBounds(
      shell::labelLeft(english[0], cells, languageParams.xWord), languageParams.baseY,
      shell::textWidth(english[0], cells), languageParams);

  // READ 0x49BB6B: base200 + shared row offset100, table 0x4C4514 = {21,22}.
  // Factory selector0x24 binds SMALL_BACK at 0x4879AD (pointer 0x4C08F0).
  shell::MenuParams choices;
  choices.baseY = 300;
  const std::array<std::string, 2> labels{std::string((*strings)[21]), std::string((*strings)[22])};
  result.confirmLabels_ = labels;
  result.confirmBackdrop_ = *background;
  result.confirm_ = shell::renderMainMenu(*background, *font, labels, choices, cells);
  for (int i = 0; i < 2; ++i) {
    const int left = shell::labelLeft(labels[i], cells, 640);
    const int top = choices.baseY + choices.rowStep * i + choices.panelTop;
    result.confirmBoxes_[i] = {left - choices.panelPadX, top,
        left + shell::textWidth(labels[i], cells) + choices.panelPadX, top + choices.panelHeight};
  }
  // 0x49BBD0..0x49BC0A draws standalone string129 at (320,250), RGB(255,0,0).
  // flags0x840 centres it horizontally without a vertical offset.
  const std::string question((*strings)[129]);
  result.confirmQuestion_ = question;
  const std::array<shell::HudLine, 1> heading{{
      {question, shell::labelLeft(question, cells, 640), 250, {255, 0, 0}}}};
  shell::drawHud(result.confirm_, *font, heading, cells);

  // 0x49AC6B/0x49AC90 build the shared row at base340 +100, table0x4C44E0 = UK127.
  shell::MenuParams footer;
  footer.baseY = 440;
  const std::array<std::string, 1> footerLabels{std::string((*strings)[127])};
  result.mapImage_ = shell::renderMainMenu(map->image(), *font, footerLabels, footer, cells);
  const int footerLeft = shell::labelLeft(footerLabels[0], cells, footer.xWord);
  const int footerTop = footer.baseY + footer.panelTop;
  result.mapFooterBox_ = {footerLeft - footer.panelPadX, footerTop,
      footerLeft + shell::textWidth(footerLabels[0], cells) + footer.panelPadX,
      footerTop + footer.panelHeight};
  result.map_ = std::move(*map);
  result.cursor_ = std::move(*cursor);
  result.font_ = std::move(*font);
  result.mapFooterLabel_ = footerLabels[0];
  result.completionFlags_ = loadedFlags;
  result.store_ = std::move(store);
  result.languageFile_ = std::move(languageFile);
  result.savedGame_ = loadedImage;
  result.saveLoadError_ = std::move(loadError);
  return result;
}

void FrontendSession::persist() {
  if (!store_) return;
  ++saveCount_;
  if (auto saved = store_->save(savedGame_)) {
    saveError_.reset();
  } else {
    // The in-memory progress and any results screen stay; the prior file is intact.
    saveError_ = saved.error();
    std::fprintf(stderr, "save: %s (progress kept in memory only)\n", saveError_->c_str());
  }
}

void FrontendSession::refreshMap() {
  map_.setProgress(completionFlags_, acceptedSound_.unlockAllLevels);
  shell::MenuParams footer;
  footer.baseY = 440;
  const std::array<std::string, 1> labels{mapFooterLabel_};
  mapImage_ = shell::renderMainMenu(map_.image(), font_, labels, footer, shell::fontCells());
  ++mapRevision_;
}

shell::Outcome FrontendSession::confirmChoice(bool yes) {
  const auto result = state_.confirmChoice(yes);
  if (result == shell::Outcome::Handled && yes) {
    // New Game resets the session and writes the zero image to the clone's own
    // store (0x49BCF4 reset 0x45F883, then 0x49BCFE write 0x45F94D; the reset
    // zeroes the flag and every A/B/C). Never touch the installed save.
    completionFlags_.fill(0);
    refreshMap();
    selectedNode_.reset(); selectedLevel_.reset(); outcome_.reset();
    results_.reset();
    savedGame_ = save::SavedGame{};
    persist();
  }
  return result;
}

const Image& FrontendSession::image() const {
  switch (screen()) {
    case shell::Screen::Menu:
      if (menuImageHighlight_ != menuFocus()) {
        shell::MenuParams params;
        params.highlight = menuFocus();
        menu_ = shell::renderMainMenu(menuBackdrop_, font_, menuLabels_, params, shell::fontCells());
        menuImageHighlight_ = menuFocus();
        ++menuRevision_;
      }
      return menu_;
    case shell::Screen::Confirm:
      if (confirmImageFocus_ != menuFocus()) {
        shell::MenuParams choices;
        choices.baseY = 300;
        choices.highlight = menuFocus();
        // Recompose the choices and independent red heading from owned assets.
        confirm_ = shell::renderMainMenu(confirmBackdrop_, font_, confirmLabels_, choices,
                                         shell::fontCells());
        const auto& question = confirmQuestion_;
        const std::array<shell::HudLine, 1> heading{{
            {question, shell::labelLeft(question, shell::fontCells(), 640), 250, {255, 0, 0}}}};
        shell::drawHud(confirm_, font_, heading, shell::fontCells());
        confirmImageFocus_ = menuFocus();
        ++confirmRevision_;
      }
      return confirm_;
    case shell::Screen::Language: return languageImage_;
    case shell::Screen::SoundOptions:
      soundImage_ = renderSoundOptions(menuBackdrop_);
      return soundImage_;
    case shell::Screen::KeyboardShortcuts:
      if (shortcutsImage_.rgba.empty())
        shortcutsImage_ = SoundMenu::renderShortcuts(menuBackdrop_, font_);
      return shortcutsImage_;
    case shell::Screen::Results: return results_->image(menuFocus());
    default: return mapImage_; // Level/Dialog composition belongs to the level renderer.
  }
}

std::span<const std::string> FrontendSession::portraitMenuLabels() const {
  switch (screen()) {
    case shell::Screen::Menu: return menuLabels_;
    case shell::Screen::Confirm: return confirmLabels_;
    case shell::Screen::Language: return languageLabels_;
    default: return {};
  }
}

void FrontendSession::ensurePortraitMenuBackdrop(
    LevelLayout viewport, int rowCount, bool confirming, shell::Screen backdropScreen) const {
  if (portraitBackdrop_.width == viewport.width() && portraitBackdrop_.height == viewport.height() &&
      portraitBackdropScreen_ == backdropScreen)
    return;
  const auto layout = portraitMenuLayout(viewport, rowCount, confirming);
  portraitBackdrop_ = portraitSplash(confirming ? confirmBackdrop_ : menuBackdrop_, viewport, layout);
  portraitBackdropScreen_ = backdropScreen;
  ++portraitBackdropRevision_;
}

Image FrontendSession::composePortraitMenu(LevelLayout viewport) const {
  if (screen() == shell::Screen::Results && results_)
    return results_->portraitImage(viewport, menuFocus());
  if (screen() == shell::Screen::Map) {
    const auto layout = portraitMapLayout(viewport, mapFooterLabel_);
    if (portraitBackdrop_.width != viewport.width() ||
        portraitBackdrop_.height != viewport.height() ||
        portraitBackdropScreen_ != shell::Screen::Map ||
        portraitMapRevision_ != mapRevision_) {
      portraitBackdrop_ = portraitScaledMap(map_.image(), viewport, layout.mapTop,
                                            layout.mapWidth, layout.mapHeight);
      portraitBackdropScreen_ = shell::Screen::Map;
      portraitMapRevision_ = mapRevision_;
      ++portraitBackdropRevision_;
    }
    Image frame = portraitBackdrop_;
    const auto& cells = shell::fontCells();
    if (layout.titleY >= 0) {
      constexpr std::string_view heading = "Level Select";
      const int tx = shell::labelLeft(heading, cells, viewport.width());
      const std::array<shell::HudLine, 2> title{{
          {std::string(heading), tx + 2, layout.titleY + 2, {0, 0, 0}},
          {std::string(heading), tx, layout.titleY, {255, 216, 120}},
      }};
      shell::drawHud(frame, font_, title, cells);
    }
    auto params = portraitButtonParams(layout.footerButton, mapFooterLabel_);
    params.highlight = 0;
    shell::drawMenuRows(frame, font_, std::span(&mapFooterLabel_, 1), params, cells);
    return frame;
  }
  const auto labels = portraitMenuLabels();
  const bool confirming = screen() == shell::Screen::Confirm;
  const auto backdropScreen = labels.empty() ? shell::Screen::Menu : screen();
  const int rowCount = static_cast<int>(labels.empty() ? menuLabels_.size() : labels.size());
  const auto layout = portraitMenuLayout(viewport, rowCount, confirming);
  ensurePortraitMenuBackdrop(viewport, rowCount, confirming, backdropScreen);
  if (screen() == shell::Screen::KeyboardShortcuts)
    return renderKeyboardShortcuts(portraitBackdrop_, viewport);
  Image frame = portraitBackdrop_;
  if (screen() == shell::Screen::SoundOptions) {
    shell::drawCaptionPanel(frame, {.rect = {0, 0, frame.width, frame.height}, .alpha = 170});
    return renderSoundOptions(frame, viewport);
  }
  const auto& cells = shell::fontCells();
  if (confirming) {
    const shell::HudLine heading{confirmQuestion_, shell::labelLeft(confirmQuestion_, cells, viewport.width()),
                                  layout.firstRowY - kConfirmHeadingSpace, {255, 0, 0}};
    shell::drawHud(frame, font_, std::span(&heading, 1), cells);
  }
  for (int row = 0; row < static_cast<int>(labels.size()); ++row) {
    auto params = portraitButtonParams(layout.row(row, labels[row]), labels[row]);
    params.highlight = row == menuFocus() ? 0 : -1;
    shell::drawMenuRows(frame, font_, labels.subspan(row, 1), params, cells);
  }
  return frame;
}

std::optional<std::size_t> FrontendSession::pickMapNode(int x, int y, LevelLayout viewport) const {
  if (!viewport.portrait()) return map_.pickNode(x, y);
  const auto layout = portraitMapLayout(viewport, mapFooterLabel_);
  return map_.pickPortraitNode(x, y, 0, layout.mapTop, layout.mapWidth,
                               layout.mapHeight, layout.touchTarget);
}

Image FrontendSession::composeFrame(LevelLayout viewport) const {
  Image composed = viewport.portrait() ? composePortraitMenu(viewport) : image();
  if (screen() == shell::Screen::Map && focused_) {
    // 49B2F6 shows the indexed-mask tooltip for state2/3. Compose over the base
    // map each frame. Provisional clone policy hides it while unfocused.
    if (const auto node = pickMapNode(pointerX_, pointerY_, viewport)) {
      if (viewport.portrait()) {
        const auto layout = portraitMapLayout(viewport, mapFooterLabel_);
        map_.drawPortraitHover(composed, font_, *node, layout.hoverTop, viewport.width());
      } else {
        map_.drawHover(composed, font_, *node);
      }
    }
  }
  cursor_.draw(composed, cursorState(), pointerX_, pointerY_);
  return composed;
}

PreparedPage FrontendSession::prepareFrame(PreparedLevelLayers& layers, LevelLayout viewport) const {
  const auto page = screen();
  if (viewport.portrait()) {
    if (page == shell::Screen::SoundOptions) {
      ensurePortraitMenuBackdrop(viewport, static_cast<int>(menuLabels_.size()), false, shell::Screen::Menu);
      layers.draws.emplace_back(shell::CaptionParams{.rect = {0, 0, viewport.width(), viewport.height()}, .alpha = 170});
      layers.draws.emplace_back(prepareSoundOptions(viewport));
      if (const auto icon = cursor_.prepare(cursorState(), pointerX_, pointerY_))
        layers.draws.emplace_back(*icon);
      return {&portraitBackdrop_, page, portraitBackdropRevision_};
    }
    const bool focusUsed = page == shell::Screen::Menu || page == shell::Screen::Confirm ||
                           page == shell::Screen::Results;
    if (portraitPage_.rgba.empty() || portraitPageScreen_ != page ||
        portraitPageWidth_ != viewport.width() || portraitPageHeight_ != viewport.height() ||
        (focusUsed && portraitPageFocus_ != menuFocus()) ||
        (page == shell::Screen::Results && portraitPageResultsRev_ != resultsRevision_) ||
        (page == shell::Screen::Map && portraitPageMapRev_ != mapRevision_)) {
      portraitPage_ = composePortraitMenu(viewport);
      portraitPageScreen_ = page;
      portraitPageWidth_ = viewport.width();
      portraitPageHeight_ = viewport.height();
      portraitPageFocus_ = menuFocus();
      portraitPageResultsRev_ = resultsRevision_;
      portraitPageMapRev_ = mapRevision_;
      ++portraitPageRevision_;
    }
    if (page == shell::Screen::Map && focused_) {
      if (const auto node = pickMapNode(pointerX_, pointerY_, viewport)) {
        const auto layout = portraitMapLayout(viewport, mapFooterLabel_);
        if (const auto hover = map_.layoutPortraitHover(*node, layout.hoverTop, viewport.width())) {
          layers.appendText(font_, hover->lines);
          layers.draws.emplace_back(PreparedIconRegion{&map_.hoverClock(), hover->clockPlacement});
        }
      }
    }
    if (const auto icon = cursor_.prepare(cursorState(), pointerX_, pointerY_))
      layers.draws.emplace_back(*icon);
    return {&portraitPage_, page, portraitPageRevision_};
  }
  const auto& base = page == shell::Screen::SoundOptions ? menuBackdrop_ : image();
  std::uint64_t revision = 0;
  switch (page) {
    case shell::Screen::Menu: revision = menuRevision_; break;
    case shell::Screen::Confirm: revision = confirmRevision_; break;
    case shell::Screen::Results: revision = resultsRevision_ * 4 + (menuFocus() + 1); break;
    case shell::Screen::SoundOptions:
      layers.draws.emplace_back(prepareSoundOptions());
      break;
    case shell::Screen::Map:
      revision = mapRevision_;
      if (focused_) if (const auto node = map_.pickNode(pointerX_, pointerY_)) {
        if (const auto lines = map_.layoutHover(*node)) {
          layers.appendText(font_, *lines);
          layers.draws.emplace_back(PreparedIconRegion{&map_.hoverClock(), {0,60,0,0,28,31}});
        }
      }
      break;
    default: break;
  }
  if (const auto icon = cursor_.prepare(cursorState(), pointerX_, pointerY_))
    layers.draws.emplace_back(*icon);
  return {&base, page, revision};
}

shell::Outcome FrontendSession::pressReturn(LevelLayout viewport) {
  if (screen() == shell::Screen::Language) {
    const auto outcome = state_.press(shell::Key::Return);
    if (outcome == shell::Outcome::Handled && languageFile_) {
      // This sidecar holds only an explicit choice. Display already uses UK.
      if (auto written = languageFile_->write(std::as_bytes(std::span(kEnglishLanguageCode)));
          !written)
        std::fprintf(stderr, "language settings: %s\n", written.error().c_str());
    }
    return outcome;
  }
  if (screen() == shell::Screen::SoundOptions) {
    if (!SoundMenu::rowEnabled(menuFocus(), viewport)) return shell::Outcome::Ignored;
    if (menuFocus() == SoundMenu::Accept) return closeSoundOptions(true);
    if (menuFocus() == SoundMenu::KeyboardShortcuts) return state_.openKeyboardShortcuts();
    if (menuFocus() == SoundMenu::UnlockAll)
      editingSound_.unlockAllLevels = !editingSound_.unlockAllLevels;
    else if (menuFocus() == SoundMenu::ReverseDrag)
      editingSound_.reverseDrag = !editingSound_.reverseDrag;
    else
      adjustSound(menuFocus() == SoundMenu::WindowSize ? 1 : -1, viewport);
    return shell::Outcome::Handled;
  }
  // SDL Return activates the footer row focused by the native shared builder.
  if (screen() == shell::Screen::Map) return state_.activateMapFooter();
  // 49BC59 dispatches the focused row. No returns to Menu5.
  if (screen() == shell::Screen::Confirm) return confirmChoice(menuFocus() == 0);
  return state_.press(shell::Key::Return);
}

shell::Outcome FrontendSession::pressEscape() {
  if (screen() == shell::Screen::SoundOptions) return closeSoundOptions(false);
  return state_.press(shell::Key::Esc);
}

bool FrontendSession::moveMenuFocus(int direction, LevelLayout viewport) {
  if (direction != -1 && direction != 1) return false;
  if (screen() == shell::Screen::SoundOptions) {
    constexpr int rows = SoundMenu::RowCount;
    int next = (menuFocus() + direction + rows) % rows;
    if (!SoundMenu::rowEnabled(next, viewport)) next = (next + direction + rows) % rows;
    state_.setHighlight(next);
    return true;
  }
  if (screen() != shell::Screen::Menu && screen() != shell::Screen::Confirm) return false;
  if (screen() == shell::Screen::Confirm) {
    // READ488A92/4891BB: both links of the two-row ring point to the other choice.
    state_.setHighlight((menuFocus() + direction + 2) % 2);
    return true;
  }
  constexpr int rows = static_cast<int>(shell::kLabelIndices.size());
  state_.setHighlight((menuFocus() + direction + rows) % rows);
  return true;
}

shell::Outcome FrontendSession::openLevelMenu() {
  return state_.openLevelMenu();
}

shell::Outcome FrontendSession::closeLevelMenu(bool paused) {
  if (screen() == shell::Screen::SoundOptions && state_.uiState() == shell::kUiDialog)
    finishSoundEdit(true); // O tears down UI2 directly and keeps the live values.
  return state_.closeLevelMenu(paused);
}

void FrontendSession::configureSound(save::SoundSettings levels, std::shared_ptr<save::SaveSink> file,
                                     std::function<void(save::SoundSettings, bool)> preview) {
  const bool unlockChanged = acceptedSound_.unlockAllLevels != levels.unlockAllLevels;
  acceptedSound_ = editingSound_ = levels;
  soundFile_ = std::move(file);
  previewSound_ = std::move(preview);
  if (unlockChanged) refreshMap();
}

int FrontendSession::soundBaseY() const {
  // Keep the existing Music position for each Options caller.
  return state_.uiState() == shell::kUiDialog ? 100 : 204;
}

shell::Outcome FrontendSession::openSoundOptions() {
  return state_.openSoundOptions();
}

void FrontendSession::finishSoundEdit(bool accept) {
  if (!accept) {
    editingSound_ = acceptedSound_;
    if (previewSound_) previewSound_(editingSound_, false);
    return;
  }
  soundWritePending_ |= acceptedSound_ != editingSound_;
  const bool unlockChanged = acceptedSound_.unlockAllLevels != editingSound_.unlockAllLevels;
  acceptedSound_ = editingSound_;
  if (unlockChanged) refreshMap();
  if (soundWritePending_ && soundFile_) {
    if (auto written = acceptedSound_.save(*soundFile_); !written) {
      std::fprintf(stderr, "sound settings: %s (kept in memory)\n", written.error().c_str());
    } else {
      soundWritePending_ = false;
    }
  }
}

shell::Outcome FrontendSession::closeSoundOptions(bool accept) {
  if (screen() != shell::Screen::SoundOptions) return shell::Outcome::Ignored;
  finishSoundEdit(accept);
  return state_.returnFromSoundOptions();
}

bool FrontendSession::adjustSound(int direction, LevelLayout viewport) {
  if (screen() != shell::Screen::SoundOptions || menuFocus() >= SoundMenu::KeyboardShortcuts ||
      !SoundMenu::rowEnabled(menuFocus(), viewport) ||
      (direction != -1 && direction != 1)) return false;
  if (menuFocus() == SoundMenu::UnlockAll) {
    editingSound_.unlockAllLevels = direction > 0;
    return true;
  }
  if (menuFocus() == SoundMenu::ReverseDrag) {
    editingSound_.reverseDrag = direction > 0;
    return true;
  }
  if (menuFocus() == SoundMenu::WindowSize) {
    constexpr int choices = kMaxFixedWindowScale + 1;
    editingSound_.windowScale = (editingSound_.windowScale + direction + choices) % choices;
    return true;
  }
  const bool sfx = menuFocus() == SoundMenu::Sfx;
  int& percent = sfx ? editingSound_.sfx : editingSound_.music;
  // Provisional SDL increment: one displayed segment per click or key press.
  const int step = std::clamp((percent * 16 + 50) / 100 + direction, 0, 16);
  percent = (step * 100 + 8) / 16;
  if (previewSound_) previewSound_(editingSound_, sfx);
  return true;
}

void FrontendSession::hoverSound(int x, int y, LevelLayout viewport) {
  if (screen() == shell::Screen::SoundOptions)
    if (auto row = soundMenu_.hoverRowAt(x, y, soundBaseY(), editingSound_, windowScaleMenu_, viewport))
      state_.setHighlight(*row);
}

Image FrontendSession::renderSoundOptions(const Image& backdrop, LevelLayout viewport) const {
  Image frame = backdrop;
  prepareSoundOptions(viewport).draw(frame);
  return frame;
}

SoundMenu::Prepared FrontendSession::prepareSoundOptions(LevelLayout viewport) const {
  return soundMenu_.prepare(font_, soundBaseY(), menuFocus(), editingSound_, windowScaleMenu_, viewport);
}

Image FrontendSession::renderKeyboardShortcuts(const Image& backdrop, LevelLayout viewport) const {
  return SoundMenu::renderShortcuts(backdrop, font_, viewport);
}

SoundMenu::PreparedShortcuts FrontendSession::prepareKeyboardShortcuts(LevelLayout viewport) const {
  return SoundMenu::prepareShortcuts(font_, viewport);
}

int FrontendSession::menuRowAt(int x, int y, LevelLayout viewport) const {
  if (screen() == shell::Screen::Results)
    return results_ ? results_->rowAt(x, y, viewport) : -1;
  if (viewport.portrait()) {
    const auto labels = portraitMenuLabels();
    if (labels.empty()) return -1;
    const auto layout = portraitMenuLayout(viewport, static_cast<int>(labels.size()),
                                            screen() == shell::Screen::Confirm);
    for (int row = 0; row < static_cast<int>(labels.size()); ++row)
      if (layout.row(row, labels[row]).contains(x, y)) return row;
    return -1;
  }
  switch (screen()) {
    case shell::Screen::Menu: return shell::menuPanelAt(menuBoxes_, x, y);
    case shell::Screen::Confirm: return shell::menuPanelAt(confirmBoxes_, x, y);
    case shell::Screen::Language: return shell::menuPanelAt(languageBoxes_, x, y);
    default: return -1;
  }
}

void FrontendSession::hoverMenu(int x, int y, LevelLayout viewport) {
  if (screen() == shell::Screen::Language) return;
  const int row = menuRowAt(x, y, viewport);
  if (row >= 0) state_.setHighlight(row);
}

bool FrontendSession::click(int x, int y, LevelLayout viewport) {
  if (screen() == shell::Screen::Menu) {
    const int row = menuRowAt(x, y, viewport);
    if (row < 0) return false;
    state_.setHighlight(row);
    return pressReturn() == shell::Outcome::Handled;
  }
  if (screen() == shell::Screen::Language)
    return menuRowAt(x, y, viewport) == 0 && pressReturn() == shell::Outcome::Handled;
  if (screen() == shell::Screen::SoundOptions) {
    const auto hit = soundMenu_.hit(x, y, soundBaseY(), editingSound_, windowScaleMenu_, viewport);
    if (!hit) return false;
    state_.setHighlight(hit->row);
    if (hit->direction == 0) return pressReturn(viewport) == shell::Outcome::Handled;
    return adjustSound(hit->direction, viewport);
  }
  if (screen() == shell::Screen::KeyboardShortcuts)
    return SoundMenu::shortcutsBackAt(x, y, viewport) && pressReturn() == shell::Outcome::Handled;
  if (screen() == shell::Screen::Confirm) {
    const int row = menuRowAt(x, y, viewport);
    return row >= 0 && confirmChoice(row == 0) == shell::Outcome::Handled;
  }
  if (screen() == shell::Screen::Map) {
    const bool footerHit = viewport.portrait()
        ? portraitMapLayout(viewport, mapFooterLabel_).footerButton.contains(x, y)
        : (x >= mapFooterBox_[0] && x < mapFooterBox_[2] &&
           y >= mapFooterBox_[1] && y < mapFooterBox_[3]);
    if (footerHit) return state_.activateMapFooter() == shell::Outcome::Handled;
    return clickMap(x, y, viewport);
  }
  if (screen() == shell::Screen::Results && results_) {
    switch (results_->actionAt(x, y, viewport)) {
      case ResultAction::Continue:
        selectedNode_.reset();
        return state_.activateResultsContinue() == shell::Outcome::Handled;
      case ResultAction::Retry:
        if (!outcome_ || state_.activateResultsRetry() != shell::Outcome::Handled) return false;
        selectedLevel_ = outcome_->level;
        levelIntroEnabled_ = false; // READ48656F: retry skips camera introduction.
        outcome_.reset();
        return true;
      case ResultAction::Quit:
        if (state_.activateResultsQuit() != shell::Outcome::Handled) return false;
        levelIntroEnabled_ = true; // READ48658A, independent of map destination.
        // Clear the selected launch. The native path at 5D59F0 requires a reload request.
        selectedLevel_.reset(); selectedNode_.reset(); outcome_.reset(); results_.reset();
        return true;
      case ResultAction::None: return false;
    }
  }
  return clickMap(x, y, viewport);
}

std::expected<void, std::string> FrontendSession::completeLevel(
    const AssetLibrary& library, const LevelOutcome& outcome) {
  // Compare launch IDs without ASCII case (MM_Block_Bomb_A / MM_BLOCK_BOMB_A),
  // matching the resolver. Retain the map spelling for retry.
  const auto sameId = [](std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
      return std::toupper(x) == std::toupper(y); });
  };
  if (screen() != shell::Screen::Level || !selectedLevel_ || !selectedNode_ ||
      !sameId(outcome.level, *selectedLevel_) || map_.levelForNode(*selectedNode_) != selectedLevel_)
    return std::unexpected("result does not belong to the selected level");
  if (outcome.saved < 0 || outcome.total < outcome.saved || outcome.required < 0 ||
      outcome.secondsRemaining < 0)
    return std::unexpected("inconsistent level outcome");
  // 445498 latches success at the trigger and publishes counts at completion.
  // Prepare results assets before committing state. READ485E55 marks only a win.
  auto results = ResultsScene::build(library, outcome);
  if (!results) return std::unexpected(results.error());
  if (state_.showResults(outcome.success) != shell::Outcome::Handled)
    return std::unexpected("cannot present result outside a level");
  results_ = std::move(*results);
  ++resultsRevision_;
  outcome_ = outcome;
  outcome_->level = *selectedLevel_;
  selectedLevel_.reset();
  if (outcome.success) {
    completionFlags_[*selectedNode_] = 1;
    refreshMap();
    // READ485E55 (0x485E2B..0x485E65) marks C of the winning (group, slot) then writes
    // the save. A failed write leaves the prepared results and in-memory progress intact.
    const auto& entry = MapScene::nodeMapping()[*selectedNode_];
    savedGame_.markComplete(entry[0], entry[1]);
    persist();
  }
  return {};
}

bool FrontendSession::startDirectLevel(std::string levelId) {
  if (screen() != shell::Screen::Menu || state_.enterLevel() != shell::Outcome::Handled)
    return false;
  selectedLevel_ = std::move(levelId);
  levelIntroEnabled_ = false;
  return true;
}

bool FrontendSession::retryLevel() {
  if ((screen() != shell::Screen::Level && screen() != shell::Screen::Dialog) ||
      !selectedLevel_) return false;
  if (screen() == shell::Screen::Dialog && state_.retryLevelMenu() != shell::Outcome::Handled)
    return false;
  levelIntroEnabled_ = false; // READ48F5ED, selected launch remains owned.
  outcome_.reset(); results_.reset();
  return true;
}

bool FrontendSession::abandonLevelToMap() {
  if (state_.abandonLevelToMap() != shell::Outcome::Handled) return false;
  selectedLevel_.reset(); selectedNode_.reset(); outcome_.reset(); results_.reset();
  // 48F601 preserves the intro preference. Return to the prepared current-progress map.
  return true;
}

bool FrontendSession::clickMap(int x, int y, LevelLayout viewport) {
  if (screen() != shell::Screen::Map) return false;
  const auto node = pickMapNode(x, y, viewport);
  if (!node) return false;
  const auto level = map_.levelForNode(*node);
  if (!level) return false;
  if (state_.press(shell::Key::MapNodeClick) != shell::Outcome::Handled) return false;
  selectedLevel_ = *level;
  selectedNode_ = *node;
  levelIntroEnabled_ = true; // READ49B1CC: every successful map activation.
  outcome_.reset();
  return true;
}

}  // namespace webo::app
