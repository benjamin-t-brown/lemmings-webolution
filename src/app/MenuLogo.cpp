#include "app/MenuLogo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace webo::app {
namespace {

constexpr int kLogoWidth = 640;
constexpr int kLogoHeight = 480;

// Subtitle vertical span in MAIN_LOGO.BMP (15 rows: y=147..161).
constexpr int kGlyphTop = 147;
constexpr int kGlyphHeight = 15;

// Original letter boxes in MAIN_LOGO.BMP.
constexpr int kRX0 = 228;
constexpr int kRWidth = 17;  // x=228..244
constexpr int kVX0 = 265;
constexpr int kVWidth = 21;  // x=265..285 (core starts at 266, top-right flare ends at 285)
constexpr int kEX0 = 248;
constexpr int kOX0 = 286;
constexpr int kNX1 = 406;

// Target letter placements for WEBOLUTION:
// - W spans x=221..244 (24 px), expanding leftward into clean space while keeping
//   the 3 px gap (x=245..247) before E.
// - B spans x=266..282 (17 px, matching R/O/U), centred with balanced gaps
//   between E (ends 261/262) and O (starts 286/287).
constexpr int kWX0 = 221;
constexpr int kWWidth = 24;
constexpr int kBX0 = 266;
constexpr int kBWidth = 17;

// Fitted drop-shadow parameters matching E, O, U, T, I, N in MAIN_LOGO.BMP.
constexpr double kShadowDx = 2.8;
constexpr double kShadowDy = 2.9;
constexpr double kShadowSigma = 1.25;
constexpr double kShadowOpacity = 0.80;

struct Rgb {
  double r = 0.0;
  double g = 0.0;
  double b = 0.0;
};

struct Mask {
  int width = 0;
  int height = 0;
  std::vector<double> alpha;

  double at(int x, int y) const {
    if (x < 0 || x >= width || y < 0 || y >= height) return 0.0;
    return alpha[static_cast<std::size_t>(y) * width + x];
  }

  void set(int x, int y, double v) {
    alpha[static_cast<std::size_t>(y) * width + x] = v;
  }

  double sample(double fx, double fy) const {
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const double tx = fx - x0;
    const double ty = fy - y0;
    double sum = 0.0;
    for (int j = 0; j < 2; ++j) {
      const int yy = std::clamp(y0 + j, 0, height - 1);
      const double wy = j ? ty : 1.0 - ty;
      for (int i = 0; i < 2; ++i) {
        const int xx = std::clamp(x0 + i, 0, width - 1);
        const double wx = i ? tx : 1.0 - tx;
        sum += at(xx, yy) * wx * wy;
      }
    }
    return sum;
  }

  double sampleZeroPadded(double fx, double fy) const {
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const double tx = fx - x0;
    const double ty = fy - y0;
    double sum = 0.0;
    for (int j = 0; j < 2; ++j) {
      const double wy = j ? ty : 1.0 - ty;
      for (int i = 0; i < 2; ++i) {
        const double wx = i ? tx : 1.0 - tx;
        sum += at(x0 + i, y0 + j) * wx * wy;
      }
    }
    return sum;
  }
};

Rgb readRgb(const Image& image, int x, int y) {
  const auto idx = (static_cast<std::size_t>(y) * image.width + x) * 4;
  return {static_cast<double>(image.rgba[idx]),
          static_cast<double>(image.rgba[idx + 1]),
          static_cast<double>(image.rgba[idx + 2])};
}

void writeRgb(Image& image, int x, int y, Rgb c) {
  const auto idx = (static_cast<std::size_t>(y) * image.width + x) * 4;
  image.rgba[idx] = static_cast<std::uint8_t>(std::clamp(std::lround(c.r), 0l, 255l));
  image.rgba[idx + 1] = static_cast<std::uint8_t>(std::clamp(std::lround(c.g), 0l, 255l));
  image.rgba[idx + 2] = static_cast<std::uint8_t>(std::clamp(std::lround(c.b), 0l, 255l));
}

/// Samples the per-row foreground letter colour from the untouched letters E..N.
std::array<Rgb, kGlyphHeight> sampleForegroundRows(const Image& orig) {
  std::array<Rgb, kGlyphHeight> rows{};
  for (int dy = 0; dy < kGlyphHeight; ++dy) {
    const int y = kGlyphTop + dy;
    Rgb sum{};
    int count = 0;
    for (int x = kEX0; x <= kNX1; ++x) {
      const Rgb c = readRgb(orig, x, y);
      if (c.r > 245.0 && c.g > 205.0 && c.b < 16.0) {
        sum.r += c.r;
        sum.g += c.g;
        sum.b += c.b;
        ++count;
      }
    }
    rows[dy] = count > 0
        ? Rgb{sum.r / count, sum.g / count, sum.b / count}
        : Rgb{251.0, 214.0, 9.0};
  }
  return rows;
}

template <class RowFn>
Rgb smoothRefPixel(const Image& orig, RowFn yForX, int x) {
  constexpr std::array<std::pair<int, double>, 3> kTaps{{{-1, 0.25}, {0, 0.50}, {1, 0.25}}};
  Rgb acc{};
  for (const auto& [dx, wt] : kTaps) {
    const Rgb c = readRgb(orig, x + dx, yForX(x + dx));
    acc.r += c.r * wt;
    acc.g += c.g * wt;
    acc.b += c.b * wt;
  }
  return acc;
}

/// Restores clean background inside [x0..x1] between topRow(x) and botRow(x).
template <class TopRowFn, class BotRowFn>
void restoreBackgroundBox(const Image& orig, Image& bg, int x0, int x1,
                          TopRowFn topRow, BotRowFn botRow) {
  for (int x = x0; x <= x1; ++x) {
    const int yt = topRow(x);
    const int yb = botRow(x);
    const Rgb cTop = smoothRefPixel(orig, topRow, x);
    const Rgb cBot = smoothRefPixel(orig, botRow, x);
    const double span = static_cast<double>(yb - yt);
    for (int y = yt + 1; y < yb; ++y) {
      const double t = static_cast<double>(y - yt) / span;
      writeRgb(bg, x, y, {
          cTop.r * (1.0 - t) + cBot.r * t,
          cTop.g * (1.0 - t) + cBot.g * t,
          cTop.b * (1.0 - t) + cBot.b * t,
      });
    }
  }
}

/// Extracts a normalised foreground coverage mask for [x0..x0+width-1, kGlyphTop..].
Mask extractLetterMask(const Image& orig, const Image& bg,
                       const std::array<Rgb, kGlyphHeight>& fgRows, int x0, int width) {
  Mask mask{width, kGlyphHeight, std::vector<double>(static_cast<std::size_t>(width) * kGlyphHeight)};
  for (int dy = 0; dy < kGlyphHeight; ++dy) {
    const int y = kGlyphTop + dy;
    const Rgb fg = fgRows[dy];
    for (int dx = 0; dx < width; ++dx) {
      const Rgb px = readRgb(orig, x0 + dx, y);
      const Rgb b = readRgb(bg, x0 + dx, y);
      const double fgGb = fg.g - fg.b;
      const double bgGb = std::max(0.0, b.g - b.b) * 0.6;
      const double pxGb = std::max(0.0, px.g - px.b);
      double a = 0.0;
      if (px.g < b.g + 20.0) {
        const double a1 = (px.g - b.g * 0.65) / (fg.g - b.g * 0.65);
        const double a2 = (pxGb - bgGb) / (fgGb - bgGb);
        a = std::min(a1, a2);
      } else {
        a = (px.g - b.g * 0.75) / (fg.g - b.g * 0.75);
      }
      a = std::clamp(a, 0.0, 1.0);
      if (a < 0.08) a = 0.0;
      mask.set(dx, dy, a);
    }
  }
  return mask;
}

/// Samples the bottom-row AA strength of untouched E (x=253..258, y=161) so B and W
/// match E/O's lower baseline.
double sampleEBottomEdge(const Image& orig, const std::array<Rgb, kGlyphHeight>& fgRows) {
  constexpr int y = kGlyphTop + kGlyphHeight - 1;
  const double fgG = fgRows[kGlyphHeight - 1].g;
  double sum = 0.0;
  for (int x = 253; x <= 258; ++x) {
    const double g = readRgb(orig, x, y).g;
    sum += std::clamp((g - 40.0) / (fgG - 40.0), 0.0, 1.0);
  }
  return sum / 6.0;
}

/// Builds B from R's stem and upper bowl mirrored vertically, matching E/O's bottom edge.
Mask buildMaskB(const Mask& maskR, double eBottomEdge) {
  Mask maskB{kBWidth, kGlyphHeight, std::vector<double>(static_cast<std::size_t>(kBWidth) * kGlyphHeight)};
  double topBarAvg = 0.0;
  for (int dx = 3; dx <= 11; ++dx) topBarAvg += maskR.at(dx, 0);
  topBarAvg /= 9.0;
  const double botScale = std::min(1.0, eBottomEdge / std::max(0.01, topBarAvg));

  for (int dy = 0; dy < kGlyphHeight; ++dy) {
    const int srcY = dy <= 7 ? dy : (kGlyphHeight - 1 - dy);
    for (int dx = 0; dx < kBWidth; ++dx) {
      double v = maskR.at(dx, srcY);
      if (dy == kGlyphHeight - 4 && dx >= 3 && dx <= 13) {
        // Match E/O's y=158 upper AA row of the bottom bar (~0.51).
        v = std::max(v, maskR.at(dx, 1) * 0.50);
      } else if (dy == kGlyphHeight - 3) {
        // Match E/O's solid y=159 row.
        v = std::max(v, maskR.at(dx, 1));
      } else if (dy == kGlyphHeight - 2) {
        v = dx <= 15 ? std::max(v, maskR.at(dx, 1) * 0.96) : v * 0.96;
      } else if (dy == kGlyphHeight - 1) {
        v *= botScale;
      }
      maskB.set(dx, dy, v);
    }
  }
  // Subtle right-edge waist indent so B reads clearly with two distinct bowls.
  maskB.set(kBWidth - 1, 7, maskB.at(kBWidth - 1, 7) * 0.25);
  maskB.set(kBWidth - 1, 6, maskB.at(kBWidth - 1, 6) * 0.85);
  maskB.set(kBWidth - 1, 8, maskB.at(kBWidth - 1, 8) * 0.85);
  return maskB;
}

/// Builds W from V mirrored and joined at the centre peak, preserving stroke thickness.
Mask buildMaskW(const Mask& maskV, const Mask& maskR, double eBottomEdge) {
  Mask maskW{kWWidth, kGlyphHeight, std::vector<double>(static_cast<std::size_t>(kWWidth) * kGlyphHeight)};

  // V diagonal segment in maskV coordinates (x=265..285, y=147..161).
  constexpr double vAx = 3.0, vAy = 12.8;
  constexpr double vBx = 17.5, vBy = 1.2;
  const double vLen = std::hypot(vBx - vAx, vBy - vAy);
  const double vUx = (vBx - vAx) / vLen;
  const double vUy = (vBy - vAy) / vLen;

  // W left diagonal segment in half-W coordinates (0..11).
  constexpr double wAx = 2.3, wAy = 12.8;
  constexpr double wBx = 11.2, wBy = 1.2;
  const double wLen = std::hypot(wBx - wAx, wBy - wAy);
  const double wUx = (wBx - wAx) / wLen;
  const double wUy = (wBy - wAy) / wLen;

  const double topEdgeRatio = std::clamp(maskV.at(17, 0) / std::max(0.01, maskV.at(17, 1)), 0.0, 1.0);

  for (int dy = 0; dy < kGlyphHeight; ++dy) {
    for (int dx = 0; dx < kWWidth; ++dx) {
      const int sx = dx <= 11 ? dx : (kWWidth - 1 - dx);
      // Outer vertical stems match R/N stem thickness and clean baseline.
      const double aStem = sx <= 3 ? maskR.at(std::min(3, sx), dy) : 0.0;

      // Diagonal mapped from V's diagonal at identical perpendicular distance.
      const double rx = static_cast<double>(sx) - wAx;
      const double ry = static_cast<double>(dy) - wAy;
      const double t = (rx * wUx + ry * wUy) / wLen;
      const double d = rx * (-wUy) + ry * wUx;

      double aDiag = 0.0;
      if (t >= -0.15 && t <= 1.20 && std::abs(d) <= 3.2) {
        const double tc = std::clamp(t, 0.12, 0.88);
        const double vx = vAx + tc * (vBx - vAx) + d * (-vUy);
        const double vy = vAy + tc * (vBy - vAy) + d * vUx;
        aDiag = maskV.sample(vx, vy);
        if (dy == 0) aDiag *= topEdgeRatio;
        else if (dy == kGlyphHeight - 1) aDiag *= eBottomEdge;
      }
      if (dy == kGlyphHeight - 1 && sx >= 4) aDiag *= 0.35;

      maskW.set(dx, dy, std::max(aStem, aDiag));
    }
  }

  // Keep the centre peak top flat and solid like V's upper-right stroke.
  for (int dy = 0; dy <= 1; ++dy) {
    for (int dx = 10; dx <= 13; ++dx) {
      const double ref = (dx == 11 || dx == 12) ? maskV.at(17, dy) : maskV.at(16, dy);
      maskW.set(dx, dy, std::max(maskW.at(dx, dy), ref));
    }
  }
  return maskW;
}

/// Composites a letter mask and its Gaussian drop shadow over `bg` into `out` within [clampX0, clampX1].
void compositeLetter(Image& out, const Image& bg, const std::array<Rgb, kGlyphHeight>& fgRows,
                     int x0, int y0, const Mask& mask, int clampX0, int clampX1) {
  constexpr int kPad = 5;
  constexpr int kRad = 4;

  std::array<double, (2 * kRad + 1) * (2 * kRad + 1)> kernel{};
  double ksum = 0.0;
  for (int ky = -kRad; ky <= kRad; ++ky) {
    for (int kx = -kRad; kx <= kRad; ++kx) {
      const double w = std::exp(-static_cast<double>(kx * kx + ky * ky) / (2.0 * kShadowSigma * kShadowSigma));
      kernel[static_cast<std::size_t>((ky + kRad) * (2 * kRad + 1) + (kx + kRad))] = w;
      ksum += w;
    }
  }

  const int gx0 = std::max(clampX0, x0 - kPad);
  const int gx1 = std::min(clampX1, x0 + mask.width - 1 + kPad);
  const int gy0 = std::max(0, y0 - kPad);
  const int gy1 = std::min(out.height - 1, y0 + mask.height - 1 + kPad);

  for (int y = gy0; y <= gy1; ++y) {
    const int dy = y - y0;
    const Rgb fg = (dy >= 0 && dy < kGlyphHeight) ? fgRows[dy] : Rgb{251.0, 214.0, 9.0};
    for (int x = gx0; x <= gx1; ++x) {
      const int dx = x - x0;
      double sh = 0.0;
      for (int ky = -kRad; ky <= kRad; ++ky) {
        for (int kx = -kRad; kx <= kRad; ++kx) {
          const double wk = kernel[static_cast<std::size_t>((ky + kRad) * (2 * kRad + 1) + (kx + kRad))];
          sh += mask.sampleZeroPadded(static_cast<double>(dx) - kShadowDx + kx,
                                      static_cast<double>(dy) - kShadowDy + ky) * wk;
        }
      }
      sh = std::min(1.0, sh / ksum) * kShadowOpacity;

      const double fa = mask.at(dx, dy);
      const Rgb base = readRgb(bg, x, y);
      const double sr = base.r * (1.0 - sh) + 12.0 * sh;
      const double sg = base.g * (1.0 - sh) + 8.0 * sh;
      const double sb = base.b * (1.0 - sh) + 8.0 * sh;
      writeRgb(out, x, y, {
          sr * (1.0 - fa) + fg.r * fa,
          sg * (1.0 - fa) + fg.g * fa,
          sb * (1.0 - fa) + fg.b * fa,
      });
    }
  }
}

void copyRect(const Image& src, Image& dst, int x0, int y0, int x1, int y1) {
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) writeRgb(dst, x, y, readRgb(src, x, y));
  }
}

}  // namespace

void rewriteMenuLogo(Image& logo) {
  if (logo.width != kLogoWidth || logo.height != kLogoHeight ||
      logo.rgba.size() != logo.pixelCount() * 4) {
    return;
  }

  const Image orig = logo;
  Image bg = logo;
  const auto fgRows = sampleForegroundRows(orig);

  // Restore clean background behind R (x=227..247) and V (x=265..285).
  restoreBackgroundBox(
      orig, bg, 227, 247,
      [](int x) { return x < 244 ? 145 : 146; },
      [](int x) { return x < 230 ? 164 : (x < 243 ? 165 : 166); });
  restoreBackgroundBox(
      orig, bg, 265, 285,
      [](int) { return 145; },
      [](int x) { return x < 276 ? 165 : 160; });

  const Mask maskR = extractLetterMask(orig, bg, fgRows, kRX0, kRWidth);
  const Mask maskV = extractLetterMask(orig, bg, fgRows, kVX0, kVWidth);
  const double eBottom = sampleEBottomEdge(orig, fgRows);

  const Mask maskW = buildMaskW(maskV, maskR, eBottom);
  const Mask maskB = buildMaskB(maskR, eBottom);

  copyRect(bg, logo, 227, 146, 247, 164);
  copyRect(bg, logo, 265, 146, 285, 164);

  compositeLetter(logo, bg, fgRows, kWX0, kGlyphTop, maskW, 219, kEX0 - 1);
  compositeLetter(logo, bg, fgRows, kBX0, kGlyphTop, maskB, kVX0, kOX0 - 1);
}

}  // namespace webo::app
