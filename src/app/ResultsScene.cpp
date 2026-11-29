#include "app/ResultsScene.h"

#include "app/EnglishStrings.h"
#include "shell/HudText.h"
#include "shell/MenuRender.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace webo::app {
namespace {
constexpr int firstVisibleRowY = 349;
constexpr LevelButton kResultsSplash{164, 4, 312, 234};

std::vector<std::string> wrapMessage(std::string_view text, int maxWidth) {
  const auto& cells = shell::fontCells();
  std::vector<std::string> out;
  std::size_t start = 0;
  do {
    const auto caret = text.find('^', start);
    auto segment = text.substr(start, caret == std::string_view::npos ? caret : caret - start);
    while (!segment.empty()) {
      int width = 0;
      std::size_t count = 0;
      std::size_t lastSpace = std::string_view::npos;
      for (; count < segment.size(); ++count) {
        const auto ch = static_cast<unsigned char>(segment[count]);
        if (ch == ' ') lastSpace = count;
        const unsigned idx = ch - shell::kFirstChar;
        const int advance = idx < cells.size() ? cells[idx].width : 0;
        if (width + advance > maxWidth && count > 0) break;
        width += advance;
      }
      if (count < segment.size() && lastSpace != std::string_view::npos && lastSpace > 0) {
        out.emplace_back(segment.substr(0, lastSpace));
        const auto next = segment.find_first_not_of(' ', lastSpace);
        if (next == std::string_view::npos) break;
        segment.remove_prefix(next);
      } else {
        out.emplace_back(segment.substr(0, count));
        const auto next = segment.find_first_not_of(' ', count);
        if (next == std::string_view::npos) break;
        segment.remove_prefix(next);
      }
    }
    if (caret == std::string_view::npos) break;
    start = caret + 1;
  } while (start <= text.size());
  return out;
}

struct PortraitResultsLayout {
  LevelButton splash{};
  std::vector<shell::HudLine> lines;
  std::vector<LevelButton> buttons;
};

PortraitResultsLayout buildPortraitLayout(
    LevelLayout viewport, std::string_view titleText, std::string_view neededText,
    std::string_view savedText, const std::vector<std::string>& labels) {
  const auto& cells = shell::fontCells();
  const int width = viewport.width();
  const auto messageLines = wrapMessage(titleText, width - 24);
  const int buttonH = viewport.minTouchTarget(48);
  constexpr int buttonGap = 8;
  const int buttonStep = buttonH + buttonGap;
  const int buttonsH = labels.empty()
      ? 0
      : static_cast<int>(labels.size()) * buttonH +
        static_cast<int>(labels.size() - 1) * buttonGap;
  const int messageH = static_cast<int>(messageLines.size()) * shell::kLineHeight;
  constexpr int countStep = shell::kLineHeight + 1;
  constexpr int countsH = shell::kLineHeight + countStep;
  constexpr int messageGap = 14, countsGap = 18, splashGap = 14, margin = 14;
  const int contentH = messageH + messageGap + countsH + countsGap + buttonsH;
  const int availableSplashH = std::max(0, viewport.height() - 2 * margin - splashGap - contentH);
  const int splashW = std::min(width - 2 * margin,
                               availableSplashH * kResultsSplash.width / kResultsSplash.height);
  const int splashH = splashW > 0 ? splashW * kResultsSplash.height / kResultsSplash.width : 0;
  const int totalH = (splashH > 0 ? splashH + splashGap : 0) + contentH;
  const int top = std::max(0, (viewport.height() - totalH) / 2);

  PortraitResultsLayout layout;
  layout.splash = {(width - splashW) / 2, top, splashW, splashH};
  int y = top + (splashH > 0 ? splashH + splashGap : 0);
  const auto addLine = [&](std::string text, int lineY) {
    const int x = shell::labelLeft(text, cells, width);
    layout.lines.push_back({std::move(text), x, lineY, {255, 0, 0}});
  };
  for (const auto& line : messageLines) {
    addLine(line, y);
    y += shell::kLineHeight;
  }
  y += messageGap;
  addLine(std::string(neededText), y);
  addLine(std::string(savedText), y + countStep);
  y += countsH + countsGap;
  for (std::size_t i = 0; i < labels.size(); ++i)
    layout.buttons.push_back(portraitTextButton(labels[i], y + static_cast<int>(i) * buttonStep, buttonH));
  return layout;
}
}  // namespace

std::expected<ResultsScene, std::string> ResultsScene::build(
    const AssetLibrary& library, const LevelOutcome& outcome) {
  auto background = loadTexture(library, "TEXTURES\\SMALL_BACK.BMP");
  auto font = loadTexture(library, "TEXTURES\\^FONT.BMP");
  auto strings = loadEnglishStrings(library);
  if (!background) return std::unexpected(background.error());
  if (!font) return std::unexpected(font.error());
  if (!strings) return std::unexpected(strings.error());
  if (background->width != 640 || background->height != 480 || strings->size() <= 122)
    return std::unexpected("results require native-size SMALL_BACK and UK strings through122");

  ResultsScene result;
  const auto& cells = shell::fontCells();
  // Native row0 is an empty widget whose draw bit is cleared. Start at row1
  // rather than painting a blank panel, and don't guess repaired focus.
  shell::MenuParams buttons;
  buttons.baseY = firstVisibleRowY;
  if (outcome.success) {
    result.labels_.emplace_back((*strings)[47]);
    result.actions_[0] = ResultAction::Continue;
  } else {
    result.labels_ = {std::string((*strings)[48]), std::string((*strings)[47]), std::string((*strings)[43])};
    result.actions_ = {ResultAction::Retry, ResultAction::Continue, ResultAction::Quit};
  }
  for (std::size_t i = 0; i < result.labels_.size(); ++i) {
    const auto& label = result.labels_[i];
    const int left = shell::labelLeft(label, cells, 640);
    const int top = buttons.baseY + static_cast<int>(i) * buttons.rowStep + buttons.panelTop;
    result.boxes_[i] = {left - buttons.panelPadX, top,
        left + shell::textWidth(label, cells) + buttons.panelPadX, top + buttons.panelHeight};
  }
  std::vector<shell::HudLine> lines;
  const auto addLine = [&](const std::string& text, int y) {
    lines.push_back({text, shell::labelLeft(text, cells, 640), y, {255, 0, 0}});
  };
  const std::string title((*strings)[outcome.success ? 50 : 49]);
  std::size_t start = 0;
  int y = 220;
  do {
    const auto end = title.find('^', start);
    addLine(title.substr(start, end == std::string::npos ? end : end - start), y);
    if (end == std::string::npos) break;
    start = end + 1;
    y += shell::kLineHeight;
  } while (start <= title.size());
  result.titleText_ = title;
  result.neededText_ = std::string((*strings)[121]) + " " + std::to_string(outcome.required);
  result.savedText_ = std::string((*strings)[122]) + " " + std::to_string(outcome.saved);
  addLine(result.neededText_, 280);
  addLine(result.savedText_, 310);
  result.rawBackdrop_ = *background;
  result.backdrop_ = std::move(*background);
  result.font_ = std::move(*font);
  shell::drawHud(result.backdrop_, result.font_, lines, cells);
  return result;
}

const Image& ResultsScene::image(int highlight) const {
  if (image_.rgba.empty() || highlight != imageHighlight_) {
    shell::MenuParams buttons;
    buttons.baseY = firstVisibleRowY;
    buttons.highlight = highlight;
    image_ = shell::renderMainMenu(backdrop_, font_, labels_, buttons, shell::fontCells());
    imageHighlight_ = highlight;
  }
  return image_;
}

Image ResultsScene::portraitImage(LevelLayout viewport, int highlight) const {
  const auto layout = buildPortraitLayout(viewport, titleText_, neededText_, savedText_, labels_);
  Image frame{viewport.width(), viewport.height(), AlphaMode::Opaque, {}};
  frame.rgba.resize(frame.pixelCount() * 4);
  for (std::size_t i = 3; i < frame.rgba.size(); i += 4) frame.rgba[i] = 255;
  if (layout.splash.width > 0 && layout.splash.height > 0) {
    const auto& [left, top, width, height] = layout.splash;
    for (int y = 0; y < height; ++y) {
      const int sy = kResultsSplash.y + y * kResultsSplash.height / height;
      for (int x = 0; x < width; ++x) {
        const int sx = kResultsSplash.x + x * kResultsSplash.width / width;
        const auto src = (std::size_t(sy) * rawBackdrop_.width + sx) * 4;
        const auto dst = (std::size_t(top + y) * frame.width + left + x) * 4;
        std::copy_n(rawBackdrop_.rgba.data() + src, 4, frame.rgba.data() + dst);
      }
    }
  }
  const auto& cells = shell::fontCells();
  shell::drawHud(frame, font_, layout.lines, cells);
  for (std::size_t i = 0; i < labels_.size(); ++i) {
    auto params = portraitButtonParams(layout.buttons[i], labels_[i]);
    params.highlight = static_cast<int>(i) == highlight ? 0 : -1;
    shell::drawMenuRows(frame, font_, std::span(&labels_[i], 1), params, cells);
  }
  return frame;
}

int ResultsScene::rowAt(int x, int y, LevelLayout viewport) const {
  if (viewport.portrait()) {
    const auto layout = buildPortraitLayout(viewport, titleText_, neededText_, savedText_, labels_);
    for (std::size_t i = 0; i < layout.buttons.size(); ++i)
      if (layout.buttons[i].contains(x, y)) return static_cast<int>(i);
    return -1;
  }
  return shell::menuPanelAt(boxes_, x, y);
}

ResultAction ResultsScene::actionAt(int x, int y, LevelLayout viewport) const {
  const int row = rowAt(x, y, viewport);
  return row < 0 ? ResultAction::None : actions_[row];
}

} // namespace webo::app
