#pragma once
// Layout of one cached text line as the game's rasterizer (EN game.exe
// 0x7a2790, glyph blit 0x7a3720) writes it into its 640-pixel-wide texture.
// Sharp text draws the same glyphs at the same positions with a TrueType font.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace gurumin {
struct TextGlyph {
  int x = 0;          // left edge in game texels
  int width = 0;      // glyph box width (the advance minus the 1-texel gap)
  unsigned code = 0;  // Shift-JIS code, lead byte high
  unsigned color = 0; // ARGB4444 as the game packs it
};
struct TextSpan { // texels [x0, x1) of rows 0..16 filled with `color`
  int x0 = 0, x1 = 0;
  unsigned color = 0;
  bool clear = false; // the full-width space writes transparent black
};
struct TextLine {
  std::vector<TextGlyph> glyphs;
  std::vector<TextSpan> spans;
  int width = 0; // the rasterizer's return value
};
constexpr unsigned SjisSpace = 0x8140, SjisYen = 0x818f;
// Glyph box width of the blit (0x7a3720) for `code`; `stored` is the width in
// the font record, `digitWidth` the font object's field +0x2398.
inline int textGlyphWidth(unsigned code, int stored, int digitWidth) {
  if (code == SjisSpace)
    return 5;
  if (code == 0x8166 || code == 0x8144 || code == 0x8143)
    return 4;
  if (code == 0x8149)
    return 10;
  if (code >= 0x824f && code <= 0x8258)
    return digitWidth;
  return stored;
}
// Index of the 144-byte font record for `code`, as the blit computes it, with
// its fallback for codes outside the table.
// One pixel (0-7) of a font record: rows of 4 words, 5 pixels of 3 bits each.
inline int fontRecordPixel(const uint16_t *record, int column, int row) {
  return (record[row * 4 + column / 5] >> (column % 5 * 3)) & 7;
}
inline void setFontRecordPixel(uint16_t *record, int column, int row, int value) {
  uint16_t &word = record[row * 4 + column / 5];
  int shift = column % 5 * 3;
  word = uint16_t((word & ~(7 << shift)) | (value << shift));
}
inline int textGlyphRecord(unsigned code) {
  int words = (code < 0xe040 ? int(code) - 0x8141 : int(code) - 0x4043) * 0x48;
  if (words < 0 || words > 0x108840)
    words = 0x1c0;
  return words;
}
// `storedWidth(code)` returns the width bits of the font record.
template <class StoredWidth>
TextLine layoutGameText(const char *text, unsigned color, int digitWidth,
                        StoredWidth storedWidth) {
  TextLine line;
  if (!text)
    return line;
  int length = 0;
  while (text[length])
    ++length;
  int x = 0;
  auto glyph = [&](unsigned code, bool fixedDigit) {
    int w = textGlyphWidth(code, storedWidth(code), digitWidth);
    line.spans.push_back({x, x + w + 1, color, code == SjisSpace});
    if (code != SjisSpace)
      line.glyphs.push_back({x, w, code, color});
    x += fixedDigit ? digitWidth : w + 1;
  };
  for (int i = 0; i < length;) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    unsigned code = 0;
    if (c >= '0' && c <= '9') {
      glyph(0x824f + (c - '0'), true);
      ++i;
      continue;
    }
    switch (c) {
    case '-': code = 0x815d; break;
    case '.': code = 0x8144; break;
    case ':': code = 0x8146; break;
    case '!': code = 0x8149; break;
    case '?': code = 0x8148; break;
    case '<': code = 0x8183; break;
    case '>': code = 0x8184; break;
    case '(': code = 0x8169; break;
    case ')': code = 0x816a; break;
    case '|': code = 0x8168; break;
    case '^': code = 0x8143; break;
    case '\'': code = 0x8166; break;
    }
    if (code) {
      glyph(code, false);
      ++i;
      continue;
    }
    if (c == '_') { // a 1-texel gap (the game blits a dot the next glyph covers)
      line.spans.push_back({x, x + 1, color, false});
      ++x;
      ++i;
      continue;
    }
    if (c == '[') { // colour code: two decimal digits
      char digits[3] = {i + 1 < length ? text[i + 1] : char(0),
                        i + 2 < length ? text[i + 2] : char(0), 0};
      color = unsigned(std::atol(digits)) & 0xff;
      i += 3;
      continue;
    }
    if (c == 's' && i + 1 < length && text[i + 1] > '/' && text[i + 1] < ':') {
      char digits[4] = {text[i + 1], i + 2 < length ? text[i + 2] : char(0),
                        i + 3 < length ? text[i + 3] : char(0), 0};
      float target = float(std::atol(digits)) * 1.13636f;
      int next = x;
      while (float(next) < target)
        ++next;
      if (next > x)
        line.spans.push_back({x, next, color, false});
      x = int(target);
      i += 4;
      continue;
    }
    if (c == ' ')
      code = SjisSpace;
    else if (c >= 'A' && c <= 'Z')
      code = 0x8260 + (c - 'A');
    else if (c >= 'a' && c <= 'z')
      code = 0x8281 + (c - 'a');
    if (code) {
      glyph(code, false);
      ++i;
      continue;
    }
    // Everything else is a two-byte Shift-JIS character.
    unsigned char second = i + 1 < length ? static_cast<unsigned char>(text[i + 1]) : 0;
    glyph((unsigned(c) << 8) | second, false);
    i += 2;
  }
  line.spans.push_back({x, x + 4, color, false});
  line.width = x;
  return line;
}
// Left pixel of each glyph at `scale`. A run of glyphs starts where the game
// puts it and keeps the font's own advances (`advances`, pixels); a font wider
// than the bitmap font is tightened to the run's span in the game layout (to
// 80 % at most), a narrower one keeps its spacing (spreading its letters to
// the bitmap font's width looked gappy). With `spaceAdvance` (the font's width
// of the game's 6-texel space, pixels) runs continue across spaces.
inline std::vector<int> placeSharpGlyphs(const std::vector<TextGlyph> &glyphs,
                                         const std::vector<int> &advances, int scale,
                                         int spaceAdvance = -1) {
  std::vector<int> left(glyphs.size());
  auto gap = [&](std::size_t i) { // texels between box i-1 (with its gap) and box i
    return glyphs[i].x - (glyphs[i - 1].x + glyphs[i - 1].width + 1);
  };
  auto gapAdvance = [&](std::size_t i) {
    int g = gap(i);
    return g > 0 ? double(spaceAdvance) * g / 6 : 0.;
  };
  for (std::size_t first = 0; first < glyphs.size();) {
    std::size_t end = first + 1;
    while (end < glyphs.size() && gap(end) >= -1 &&
           gap(end) <= (spaceAdvance >= 0 ? 7 : 0))
      ++end;
    const TextGlyph &last = glyphs[end - 1];
    double span = double(last.x + last.width + 1 - glyphs[first].x) * scale, natural = 0;
    for (std::size_t i = first; i < end; ++i)
      natural += advances[i] + (i > first ? gapAdvance(i) : 0.);
    double k = natural > 0 ? span / natural : 1;
    k = k < .8 ? .8 : k > 1 ? 1 : k;
    double x = glyphs[first].x * scale;
    for (std::size_t i = first; i < end; ++i) {
      if (i > first)
        x += gapAdvance(i) * k;
      // The extra (or missing) room goes between letters; shapes keep their size.
      left[i] = int(std::lround(x + (advances[i] * k - advances[i]) / 2));
      x += advances[i] * k;
    }
    first = end;
  }
  return left;
}
constexpr int SharpTextPlain = 0, SharpTextOutline = 1, SharpTextShadow = 2;
inline bool validSharpTextEdge(int edge) { return edge >= SharpTextPlain && edge <= SharpTextShadow; }
// Alpha (0..255) of the edge drawn behind the letters, from their coverage
// (`width` x `height`): the letters grown by `reach` texels in every direction
// for an outline, or moved `reach` texels right and down for a drop shadow.
inline std::vector<uint8_t> sharpTextEdgeAlpha(const std::vector<uint8_t> &coverage, int width,
                                               int height, int edge, int reach) {
  std::vector<uint8_t> result(coverage.size(), 0);
  if (edge == SharpTextShadow) {
    for (int y = reach; y < height; ++y)
      for (int x = reach; x < width; ++x)
        result[size_t(y) * width + x] = coverage[size_t(y - reach) * width + (x - reach)];
  } else if (edge == SharpTextOutline) {
    std::vector<uint8_t> across(coverage.size(), 0);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        uint8_t strongest = 0;
        for (int nx = std::max(0, x - reach); nx <= std::min(width - 1, x + reach); ++nx)
          strongest = std::max(strongest, coverage[size_t(y) * width + nx]);
        across[size_t(y) * width + x] = strongest;
      }
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        uint8_t strongest = 0;
        for (int ny = std::max(0, y - reach); ny <= std::min(height - 1, y + reach); ++ny)
          strongest = std::max(strongest, across[size_t(ny) * width + x]);
        result[size_t(y) * width + x] = strongest;
      }
  }
  return result;
}
// Only light lines get an edge: the game draws its own darker copy of menu
// text (colour 0xa62 under 0xfff or 0xedb) as a shadow, and that copy stays as
// drawn.
inline bool sharpTextLineHasEdge(uint32_t rgb) {
  auto channel = [&](int shift) { return (rgb >> shift) & 0xff; };
  return (channel(16) * 299 + channel(8) * 587 + channel(0) * 114) / 1000 >= 160;
}
// A letter texel of colour `rgb` and coverage `letter` over a black edge
// texel of coverage `edge`.
inline uint32_t sharpTextOverEdge(uint32_t rgb, unsigned letter, unsigned edge) {
  unsigned alpha = letter + edge * (255 - letter) / 255;
  if (!alpha)
    return rgb & 0xffffff;
  auto mix = [&](int shift) {
    return ((((rgb >> shift) & 0xff) * letter + alpha / 2) / alpha) << shift;
  };
  return (alpha << 24) | mix(16) | mix(8) | mix(0);
}
// The game's ARGB4444 colour as 8-bit channels.
inline uint32_t argb4444To8888(unsigned c) {
  auto n = [&](int shift) { return uint32_t((c >> shift) & 0xf) * 17u; };
  return (n(12) << 24) | (n(8) << 16) | (n(4) << 8) | n(0);
}
// Full-width ASCII forms (the EN game stores Latin text that way) and the
// ideographic space become ASCII when the font lacks them (`fullWidth`), so
// Latin fonts draw their own letters; Japanese fonts keep the forms the
// bitmap font was made from.
inline wchar_t sharpTextCharacter(wchar_t c, bool fullWidth = false) {
  if (fullWidth)
    return c;
  if (c >= 0xff01 && c <= 0xff5e)
    return wchar_t(c - 0xff01 + 0x21);
  if (c == 0x3000)
    return L' ';
  if (c == 0x2019 || c == 0x2018)
    return L'\'';
  if (c == 0x201d || c == 0x201c)
    return L'"';
  return c;
}
// Texel scale of the sharp text texture: at least one texel per output pixel
// for text drawn at its native size (480 game lines to the output height).
inline int sharpTextScale(int outputHeight, int maxTextureWidth) {
  int scale = (outputHeight + 479) / 480;
  int limit = maxTextureWidth / 640;
  if (scale > limit)
    scale = limit;
  if (scale > 8)
    scale = 8;
  return scale < 1 ? 1 : scale;
}
inline bool validSharpTextFont(const char *name) {
  if (!name || !name[0])
    return false;
  int n = 0;
  for (; name[n]; ++n)
    if (static_cast<unsigned char>(name[n]) < 0x20 || n >= 31)
      return false;
  return true;
}
// Files in the `fonts` folder that Windows can load as TrueType/OpenType.
inline bool sharpTextFontFile(const wchar_t *name) {
  if (!name)
    return false;
  const wchar_t *dot = nullptr;
  for (const wchar_t *p = name; *p; ++p)
    if (*p == L'.')
      dot = p;
  if (!dot || dot == name)
    return false;
  auto lower = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? wchar_t(c + 32) : c; };
  for (const wchar_t *ext : {L".ttf", L".otf", L".ttc"}) {
    int i = 0;
    while (ext[i] && dot[i] && lower(dot[i]) == ext[i])
      ++i;
    if (!ext[i] && !dot[i])
      return true;
  }
  return false;
}
// The launcher's font list: the preferred fonts (those present, in order)
// first, then every other usable family alphabetically (vertical '@' families,
// names too long for the INI and `hidden` ones, such as a preferred font's
// localized name, left out), then the saved font if it is missing.
inline std::vector<std::string> orderSharpTextFonts(const std::vector<std::string> &available,
                                                     const std::vector<std::string> &preferred,
                                                     const char *saved,
                                                     const std::vector<std::string> &hidden = {}) {
  auto key = [](const std::string &s) {
    std::string k = s;
    for (char &c : k)
      if (c >= 'A' && c <= 'Z')
        c = char(c + 32);
    return k;
  };
  auto contains = [&](const std::vector<std::string> &list, const std::string &name) {
    for (const auto &item : list)
      if (key(item) == key(name))
        return true;
    return false;
  };
  std::vector<std::string> result, rest;
  for (const auto &name : preferred)
    if (!contains(result, name))
      result.push_back(name);
  for (const auto &name : available)
    if (!name.empty() && name[0] != '@' && validSharpTextFont(name.c_str()) &&
        !contains(result, name) && !contains(rest, name) && !contains(hidden, name))
      rest.push_back(name);
  std::sort(rest.begin(), rest.end(),
            [&](const std::string &a, const std::string &b) { return key(a) < key(b); });
  result.insert(result.end(), rest.begin(), rest.end());
  if (validSharpTextFont(saved) && !contains(result, saved))
    result.push_back(saved);
  return result;
}
} // namespace gurumin
