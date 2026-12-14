#pragma once
// Translated menus. The menus, help lines and messages built into game.exe are
// ASCII strings in .rdata. A language pack's text\menus.tsv (UTF-8) gives a
// translation for each: one "<English as in game.exe><TAB><translation>" line.
#include "unicode_text_map.hpp"
#include <string>
#include <vector>

namespace gurumin {
struct MenuTranslation {
  std::string english;     // exactly as stored in game.exe
  std::string translation; // UTF-8
};
// The lines of a menus.tsv file. Blank lines, lines starting with # and lines
// without a translation are skipped; `error` names the first line that has no
// tab (that line is skipped).
inline std::vector<MenuTranslation> parseMenuTable(const std::string &file, std::string &error) {
  std::vector<MenuTranslation> result;
  size_t start = file.compare(0, 3, "\xef\xbb\xbf") == 0 ? 3 : 0;
  int number = 0;
  while (start < file.size()) {
    size_t end = file.find('\n', start);
    if (end == std::string::npos)
      end = file.size();
    std::string line = file.substr(start, end - start);
    start = end + 1;
    ++number;
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.empty() || line[0] == '#')
      continue;
    size_t tab = line.find('\t');
    if (tab == std::string::npos || tab == 0) {
      if (error.empty())
        error = "line " + std::to_string(number) + ": " + line;
      continue;
    }
    std::string translation = line.substr(tab + 1);
    if (!translation.empty())
      result.push_back({line.substr(0, tab), translation});
  }
  return result;
}
// ASCII the game's text drawing (0x7a2790) reads as one byte: letters, digits,
// the space, the punctuation it maps to full-width glyphs, and its codes ('_'
// gap, '[' colour, 's' spacing). Any other byte starts a two-byte character.
inline bool singleByteGameCharacter(char c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
    return true;
  for (char allowed : std::string(" -.:!?<>()|^'_["))
    if (c == allowed)
      return true;
  return false;
}
// UTF-8 text as the game draws it. ASCII the game reads as one byte stays;
// other ASCII becomes its full-width form; everything else goes through
// `doubleByte(character)`, which returns the Shift-JIS (or characters.tsv)
// code, 0 when there is none. `missing` collects characters without a code.
template <class DoubleByte>
std::string menuGameText(const std::string &utf8, DoubleByte doubleByte, std::wstring &missing) {
  std::string out;
  for (size_t at = 0; at < utf8.size();) {
    size_t used = 0;
    wchar_t c = decodeUtf8Character(utf8, at, used);
    if (!used) {
      ++at;
      continue;
    }
    at += used;
    if (c < 0x80 && singleByteGameCharacter(char(c))) {
      out += char(c);
      continue;
    }
    unsigned code = doubleByte(c < 0x80 && c > 0x20 ? wchar_t(c + 0xfee0) : c);
    if (!code) {
      missing += c;
      continue;
    }
    out += char(code >> 8);
    out += char(code & 0xff);
  }
  return out;
}
} // namespace gurumin
