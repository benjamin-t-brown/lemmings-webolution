#pragma once

#include "assets/GameData.h"
#include "assets/Bitmap.h"
#include "app/LevelLayout.h"
#include "app/SkillPanel.h"
#include "save/SoundSettings.h"
#include "shell/HudText.h"
#include "shell/MenuRender.h"

#include <array>
#include <optional>
#include <vector>

namespace webo::app {

class SoundMenu {
 public:
  static std::expected<SoundMenu, std::string> load(const AssetLibrary& library,
                                                     const StringTable& strings);
  enum Row { Music, Sfx, UnlockAll, ReverseDrag, WindowSize, KeyboardShortcuts, Accept, RowCount };
  static constexpr bool rowEnabled(int row, LevelLayout viewport) {
    return !viewport.portrait() || row != WindowSize;
  }
  struct Hit {
    int row;
    int direction; // +/-1 for arrows and volume labels, zero for the other actions
  };
  std::optional<Hit> hit(int x, int y, int baseY, save::SoundSettings settings,
                          const WindowScaleMenu& window, LevelLayout viewport = {}) const;
  std::optional<int> hoverRowAt(int x, int y, int baseY, save::SoundSettings settings,
                                const WindowScaleMenu& window, LevelLayout viewport = {}) const;
  Image render(const Image& backdrop, const Image& font, int baseY, int focus,
                save::SoundSettings settings, const WindowScaleMenu& window,
                LevelLayout viewport = {}) const;
  struct Prepared {
    struct Row {
      shell::PreparedMenuRows label;
      std::vector<PreparedIconRegion> arrows;
      std::optional<std::array<shell::ScreenRect, 16>> meter;
    };
    std::vector<Row> rows;
    void draw(Image&) const;
  };
  Prepared prepare(const Image& font, int baseY, int focus, save::SoundSettings settings,
                   const WindowScaleMenu& window, LevelLayout viewport = {}) const;
  // The shortcut page text and Back plate, drawn over a darkened backdrop.
  struct PreparedShortcuts {
    std::vector<shell::HudLine> lines;
    shell::PreparedMenuRows back;
  };
  static PreparedShortcuts prepareShortcuts(const Image& font, LevelLayout viewport = {});
  static Image renderShortcuts(const Image& backdrop, const Image& font, LevelLayout viewport = {});
  static bool shortcutsBackAt(int x, int y, LevelLayout viewport = {});

 private:
  std::optional<Hit> pointerHit(int x, int y, int baseY, save::SoundSettings settings,
                                const WindowScaleMenu& window, LevelLayout viewport,
                                bool includeHoverBand) const;
  std::array<std::string, RowCount> labels(save::SoundSettings settings,
                                            const WindowScaleMenu& window, LevelLayout viewport) const;
  std::array<std::string, RowCount> labels_;
  std::array<Image, 2> arrows_;
};

}  // namespace webo::app
