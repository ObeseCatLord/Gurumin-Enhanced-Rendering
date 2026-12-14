#pragma once
// Text scripts in language packs (pure part, unit tested). A translator can
// leave a script as text in languages\<Language>\text: "map.itm.txt" (as the
// script editor saves it) or "map.txt" (as itm_tool.py decodes it) stands for
// the game's map.itm. UTF-8 text (with or without a BOM) is turned into the
// game's Shift-JIS, letters Shift-JIS lacks getting spare codes; text that is
// not UTF-8 is taken as Shift-JIS already. The mod then encodes it as .itm.
#include "mod_file_rules.hpp"
#include "unicode_text_map.hpp"

namespace gurumin {
// "map.itm.txt" and "map.txt" -> "map.itm"; "" for other names.
inline std::string textScriptGameName(const std::string &name) {
  if (!endsWithNoCase(name, ".txt") || name.size() <= 4)
    return {};
  std::string base = modFileKey(name.substr(0, name.size() - 4).c_str());
  if (!endsWithNoCase(base, ".itm"))
    base += ".itm";
  if (base.size() <= 4 || modFileCheckFor(base) != ModFileCheck::Itm)
    return {};
  return base;
}
// A language pack's text folder: "...\languages\<name>\text".
inline bool languageTextFolder(const std::string &path) {
  std::string lower;
  for (char c : path)
    lower += c == '/' ? '\\' : lowerAscii(c);
  size_t at = lower.rfind("languages\\");
  return endsWithNoCase(lower, "\\text") && at != std::string::npos &&
         (at == 0 || lower[at - 1] == '\\');
}

// Whether `text` is UTF-8 throughout (4-byte sequences included).
inline bool validUtf8(const std::string &text) {
  for (size_t at = 0; at < text.size();) {
    unsigned char first = static_cast<unsigned char>(text[at]);
    size_t length = first < 0x80 ? 1 : (first & 0xe0) == 0xc0 ? 2 : (first & 0xf0) == 0xe0 ? 3
                  : (first & 0xf8) == 0xf0 ? 4 : 0;
    if (!length || at + length > text.size() || (length == 2 && first < 0xc2))
      return false;
    for (size_t i = 1; i < length; ++i)
      if ((static_cast<unsigned char>(text[at + i]) & 0xc0) != 0x80)
        return false;
    at += length;
  }
  return true;
}
inline bool hasNonAscii(const std::string &text) {
  for (char c : text)
    if (static_cast<unsigned char>(c) >= 0x80)
      return true;
  return false;
}

struct ScriptText {
  std::string bytes;   // as the game reads it
  bool fromUtf8 = false;
  std::wstring missing; // characters no code could be found for (left out)
};
// The game's bytes for a text script. `gameBytes(c)` gives the Shift-JIS (or
// spare) code of a non-ASCII BMP character, "" when there is none.
template <class GameBytes>
ScriptText scriptTextToGame(const std::string &file, GameBytes gameBytes) {
  ScriptText result;
  bool bom = file.compare(0, 3, "\xef\xbb\xbf") == 0;
  std::string text = bom ? file.substr(3) : file;
  if (!bom && !(hasNonAscii(text) && validUtf8(text))) {
    result.bytes = text;
    return result;
  }
  result.fromUtf8 = true;
  for (size_t at = 0; at < text.size();) {
    unsigned char first = static_cast<unsigned char>(text[at]);
    if (first < 0x80) {
      result.bytes += char(first);
      ++at;
      continue;
    }
    size_t used = 0;
    wchar_t c = decodeUtf8Character(text, at, used);
    if (!used) { // outside the BMP (or broken): no game code can hold it
      size_t skip = 1;
      while (at + skip < text.size() && (static_cast<unsigned char>(text[at + skip]) & 0xc0) == 0x80)
        ++skip;
      result.missing += L'?';
      at += skip;
      continue;
    }
    at += used;
    std::string bytes = gameBytes(c);
    if (bytes.empty())
      result.missing += c;
    else
      result.bytes += bytes;
  }
  return result;
}

// The .itm file of `plain` under the game name `key`: the scrambled body, then
// the content type (1, text), the byte sum and 0xDE2F xor every byte.
inline std::vector<uint8_t> itmEncode(const std::string &plain, const std::string &key,
                                      const ItmCipher &cipher) {
  std::vector<uint8_t> file(plain.begin(), plain.end());
  uint32_t sum = 0, mixed = 0;
  for (uint8_t byte : file) {
    sum += byte;
    mixed ^= byte;
  }
  itmScramble(file.data(), file.size(), key, cipher);
  for (uint32_t word : {1u, sum, 0xDE2Fu ^ mixed})
    for (int shift = 0; shift < 32; shift += 8)
      file.push_back(uint8_t(word >> shift));
  return file;
}
// The spare codes for characters beyond Shift-JIS, in the order they are given
// out (as tools/unicode_text.py does).
inline std::vector<unsigned> placeholderCodesInOrder() {
  std::vector<unsigned> codes;
  for (unsigned lead : {0x85u, 0x86u, 0x84u, 0x87u, 0x88u})
    for (unsigned trail = 0x40; trail <= 0xfc; ++trail)
      if (unicodePlaceholderCode(lead << 8 | trail))
        codes.push_back(lead << 8 | trail);
  return codes;
}
} // namespace gurumin
