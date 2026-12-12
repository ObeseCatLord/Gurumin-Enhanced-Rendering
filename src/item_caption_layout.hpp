#pragma once
// Item captions on the status screen (pure part, unit tested). The game draws
// an item's description and, for equipment, "Lv.N Effect:" with its ability
// list ("A・B・C") on one line that scrolls when it is too long. Here the
// abilities wrap onto more lines at the "・" separators instead, and the text
// gets smaller only when the lines would not fit the box.
#include <cctype>
#include <string>
#include <vector>

namespace gurumin {
const char AbilitySeparator[] = "\x81\x45"; // ・ in Shift-JIS

inline bool shiftJisLeadByte(unsigned char c) {
  return (c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc);
}
// The abilities of a Shift-JIS ability list, split at the separators.
inline std::vector<std::string> splitAbilities(const std::string &list) {
  std::vector<std::string> abilities(1);
  for (size_t at = 0; at < list.size();) {
    size_t length = shiftJisLeadByte(static_cast<unsigned char>(list[at])) && at + 1 < list.size() ? 2 : 1;
    if (list.compare(at, length, AbilitySeparator) == 0)
      abilities.emplace_back();
    else
      abilities.back() += list.substr(at, length);
    at += length;
  }
  return abilities;
}

struct CaptionLayout {
  float scale = 0;                      // of the effect lines
  std::vector<std::string> effectLines; // the first one starts with the "Lv.N Effect:" prefix
  float descriptionY = 0;               // top of the description line
  float firstEffectY = 0;               // top of the first effect line
  float effectSpacing = 0;              // from one effect line's top to the next
  bool fits = false;                    // false: the smallest scale still did not fit
};

struct CaptionBox {
  float top, bottom;      // game pixels
  int effectWidth;        // from the effect line's left edge to the box's right edge
  float cellRows;         // font cell height at scale 1
  float largestScale;     // the game's caption scale (the description keeps it)
  float smallestScale;
  float scaleStep;
};

// The part of the effect prefix up to its last tab code ("sNNN"), where the
// label after the level starts: wrapped lines start there.
inline std::string prefixUpToTab(const std::string &prefix) {
  size_t end = 0;
  for (size_t at = 0; at < prefix.size();) {
    unsigned char c = static_cast<unsigned char>(prefix[at]);
    if (shiftJisLeadByte(c)) {
      at += 2;
      continue;
    }
    if (c == 's' && at + 3 < prefix.size() && isdigit(static_cast<unsigned char>(prefix[at + 1])) &&
        isdigit(static_cast<unsigned char>(prefix[at + 2])) &&
        isdigit(static_cast<unsigned char>(prefix[at + 3]))) {
      end = at + 4;
      at += 4;
      continue;
    }
    ++at;
  }
  return prefix.substr(0, end);
}

// Lays out `prefix` + `abilities` below the description. `width(text, scale)`
// is the drawn width of game text. The game's own layout (one line at its
// scale where the game puts it) is kept whenever it fits; otherwise the
// abilities wrap at the separators onto lines starting at the prefix's tab,
// at the largest scale whose lines fit the box.
template <class TextWidth>
CaptionLayout layoutCaption(const std::string &prefix, const std::vector<std::string> &abilities,
                            const CaptionBox &box, float gameDescriptionY, float gameEffectY,
                            TextWidth width) {
  CaptionLayout layout;
  std::string tab = prefixUpToTab(prefix);
  float descriptionSpacing = box.cellRows * box.largestScale + 2;
  for (float scale = box.largestScale; scale >= box.smallestScale - 0.001f; scale -= box.scaleStep) {
    int firstWidth = box.effectWidth - width(prefix, scale);
    int nextWidth = box.effectWidth - width(tab, scale);
    std::vector<std::string> lines;
    bool fits = true;
    std::string current;
    for (const auto &ability : abilities) {
      int available = lines.empty() ? firstWidth : nextWidth;
      std::string joined = current.empty() ? ability : current + AbilitySeparator + ability;
      if (current.empty() || width(joined, scale) <= available) {
        current = joined;
      } else {
        lines.push_back(current);
        current = ability;
        available = nextWidth;
      }
      if (width(current, scale) > available)
        fits = false;
    }
    lines.push_back(current);
    lines[0] = prefix + lines[0];
    float spacing = box.cellRows * scale + 2;
    float height = descriptionSpacing + spacing * float(lines.size());
    layout.scale = scale;
    layout.effectLines = lines;
    layout.effectSpacing = spacing;
    layout.fits = fits && height <= box.bottom - box.top;
    if (lines.size() == 1 && fits && scale == box.largestScale) {
      layout.descriptionY = gameDescriptionY;
      layout.firstEffectY = gameEffectY;
      return layout;
    }
    layout.descriptionY = box.top + (box.bottom - box.top - height) / 2 + 1;
    layout.firstEffectY = layout.descriptionY + descriptionSpacing;
    if (layout.fits)
      return layout;
  }
  return layout;
}
} // namespace gurumin
