#pragma once
// Characters beyond Shift-JIS for translations. Translated text stores each
// such character as an unassigned Shift-JIS code (a placeholder), and
// text\characters.tsv next to gurumin.exe says which character each
// placeholder stands for: one "<code in hex><TAB><character>" line each.
#include <cstdint>
#include <string>
#include <vector>

namespace gurumin {
struct UnicodeCharacter {
  unsigned code;     // the placeholder, lead byte high
  wchar_t character; // what it stands for
};
// Codes CP932 leaves unassigned that still have a record in the game's font
// table (0x8141..0xbc09): 0x84bf-0x84fc, rows 0x85 and 0x86, 0x879d-0x87fc and
// 0x8840-0x889e; 628 in all.
inline bool unicodePlaceholderCode(unsigned code) {
  unsigned lead = code >> 8, trail = code & 0xff;
  if (code > 0xffff || trail < 0x40 || trail == 0x7f || trail > 0xfc)
    return false;
  switch (lead) {
  case 0x84: return trail >= 0xbf;
  case 0x85:
  case 0x86: return true;
  case 0x87: return trail >= 0x9d;
  case 0x88: return trail <= 0x9e;
  default: return false;
  }
}
// Codes a language pack's characters.tsv may use: the placeholders, and the
// kanji 0x889f-0x9ffc, which a pack whose text does not use them can give
// characters of its own (more than the 628 placeholders).
inline bool languageCharacterCode(unsigned code) {
  unsigned lead = code >> 8, trail = code & 0xff;
  if (unicodePlaceholderCode(code))
    return true;
  if (code > 0xffff || trail < 0x40 || trail == 0x7f || trail > 0xfc)
    return false;
  return (lead == 0x88 && trail >= 0x9f) || (lead >= 0x89 && lead <= 0x9f);
}
// One character from UTF-8 (BMP only); `used` is the number of bytes read, 0
// when the bytes are not one valid character.
inline wchar_t decodeUtf8Character(const std::string &text, size_t at, size_t &used) {
  used = 0;
  if (at >= text.size())
    return 0;
  auto byte = [&](size_t i) { return static_cast<unsigned char>(text[i]); };
  unsigned first = byte(at), value = 0;
  size_t length = first < 0x80 ? 1 : (first & 0xe0) == 0xc0 ? 2 : (first & 0xf0) == 0xe0 ? 3 : 0;
  if (!length || at + length > text.size())
    return 0;
  value = length == 1 ? first : length == 2 ? first & 0x1f : first & 0x0f;
  for (size_t i = 1; i < length; ++i) {
    if ((byte(at + i) & 0xc0) != 0x80)
      return 0;
    value = (value << 6) | (byte(at + i) & 0x3f);
  }
  bool overlong = (length == 2 && value < 0x80) || (length == 3 && value < 0x800);
  if (overlong || (value >= 0xd800 && value <= 0xdfff) || !value)
    return 0;
  used = length;
  return wchar_t(value);
}
// The lines of a characters.tsv file. Blank lines and lines starting with #
// are skipped; `error` names the first bad line (that line is skipped).
inline std::vector<UnicodeCharacter> parseUnicodeCharacters(const std::string &file,
                                                           std::string &error) {
  std::vector<UnicodeCharacter> result;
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
    unsigned code = 0;
    bool hex = tab == 4;
    for (size_t i = 0; hex && i < 4; ++i) {
      char c = line[i];
      int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      hex = digit >= 0;
      code = code * 16 + unsigned(digit);
    }
    size_t used = 0;
    wchar_t character = hex ? decodeUtf8Character(line, tab + 1, used) : 0;
    if (!hex || !languageCharacterCode(code) || !character || tab + 1 + used != line.size()) {
      if (error.empty())
        error = "line " + std::to_string(number) + ": " + line;
      continue;
    }
    result.push_back({code, character});
  }
  return result;
}
} // namespace gurumin
