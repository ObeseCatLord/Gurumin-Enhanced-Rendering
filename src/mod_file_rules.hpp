#pragma once
// Replacement files (mod\ folder): the pure parts (no Windows calls), unit tested.
// A file anywhere under a mod folder replaces the game file of the same name
// (no case, no folders): the game's ~4,400 files never share a name.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace gurumin {
constexpr int ModFilesOff = 0, ModFilesOn = 1, ModFilesLog = 2;
inline bool validModFiles(int mode) { return mode >= ModFilesOff && mode <= ModFilesLog; }

inline char lowerAscii(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
inline char upperAscii(char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }
inline bool endsWithNoCase(const std::string &text, const char *end) {
  size_t n = strlen(end);
  if (text.size() < n)
    return false;
  for (size_t i = 0; i < n; ++i)
    if (lowerAscii(text[text.size() - n + i]) != lowerAscii(end[i]))
      return false;
  return true;
}

// "C:\\Game\\bin\\Map.ITM" -> "map.itm".
inline std::string modFileKey(const char *path) {
  if (!path)
    return {};
  const char *name = path;
  for (const char *p = path; *p; ++p)
    if (*p == '\\' || *p == '/')
      name = p + 1;
  std::string key(name);
  for (char &c : key)
    c = lowerAscii(c);
  return key;
}

// "mod, extra;D:\\Mods\\" -> {"mod", "extra", "D:\\Mods"}.
inline std::vector<std::string> modFolderList(const char *list) {
  std::vector<std::string> folders;
  std::string current;
  auto finish = [&]() {
    size_t begin = current.find_first_not_of(" \t");
    size_t end = current.find_last_not_of(" \t\\/");
    if (begin != std::string::npos && end != std::string::npos && end >= begin)
      folders.push_back(current.substr(begin, end - begin + 1));
    current.clear();
  };
  for (const char *p = list ? list : ""; *p; ++p) {
    if (*p == ',' || *p == ';')
      finish();
    else
      current += *p;
  }
  finish();
  return folders;
}
// Language packs: languages\<name>\text replaces the game's text (scripts,
// fonts, title cards, the opening video) and languages\<name>\voices its voice
// files. English is the game's own files. Packs come before the mod folders.
constexpr const char *GameLanguage = "English";
inline bool sameNoCase(const char *a, const char *b) {
  for (; *a && *b; ++a, ++b)
    if (lowerAscii(*a) != lowerAscii(*b))
      return false;
  return *a == *b;
}
// Letters, digits, spaces, '-', '_' and brackets, so a name never splits a
// folder list or leaves the languages folder.
inline bool validLanguageName(const char *name) {
  size_t length = name ? strlen(name) : 0;
  if (length == 0 || length > 31 || name[0] == ' ')
    return false;
  for (const char *p = name; *p; ++p) {
    char c = lowerAscii(*p);
    bool allowed = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr(" -_()", c);
    if (!allowed)
      return false;
  }
  return true;
}
inline bool isGameLanguage(const char *name) {
  return !validLanguageName(name) || sameNoCase(name, GameLanguage);
}
// "languages\\Japanese\\text,languages\\Japanese\\voices"; empty for English.
inline std::string languageFolders(const char *textLanguage, const char *voiceLanguage) {
  std::string list;
  auto add = [&](const char *language, const char *part) {
    if (isGameLanguage(language))
      return;
    if (!list.empty())
      list += ',';
    list += std::string("languages\\") + language + "\\" + part;
  };
  add(textLanguage, "text");
  add(voiceLanguage, "voices");
  return list;
}
// Mod manager: the sub-folders of a mod folder are mods. ModOrder lists them
// first-wins, ModsOff the ones switched off; names are separated by '|', which
// no folder name contains.
constexpr char ModNameSeparator = '|';
inline std::vector<std::string> modNameList(const char *list) {
  std::vector<std::string> names;
  std::string current;
  auto finish = [&]() {
    size_t begin = current.find_first_not_of(' ');
    size_t end = current.find_last_not_of(' ');
    if (begin != std::string::npos)
      names.push_back(current.substr(begin, end - begin + 1));
    current.clear();
  };
  for (const char *p = list ? list : ""; *p; ++p) {
    if (*p == ModNameSeparator)
      finish();
    else
      current += *p;
  }
  finish();
  return names;
}
inline std::string joinModNames(const std::vector<std::string> &names) {
  std::string list;
  for (const std::string &name : names)
    list += (list.empty() ? "" : std::string(1, ModNameSeparator)) + name;
  return list;
}
// As much of a list as fits a setting of `capacity` bytes, cut between names.
inline std::string fitModNames(const std::string &list, size_t capacity) {
  if (list.size() < capacity)
    return list;
  size_t end = list.rfind(ModNameSeparator, capacity - 1);
  return end == std::string::npos ? std::string() : list.substr(0, end);
}
// The bytes of `text` without a UTF-8 character cut off at its end.
inline size_t wholeUtf8Length(const char *text, size_t size) {
  size_t lead = size;
  while (lead > 0 && size - lead < 4 && (uint8_t(text[lead - 1]) & 0xc0) == 0x80)
    --lead;
  if (lead == 0 || size - lead >= 4)
    return size;
  uint8_t first = uint8_t(text[lead - 1]);
  size_t needed = first >= 0xf0 ? 4 : first >= 0xe0 ? 3 : first >= 0xc0 ? 2 : 1;
  return size - (lead - 1) < needed ? lead - 1 : size;
}
inline bool modNameListed(const std::string &name, const std::vector<std::string> &list) {
  for (const std::string &listed : list)
    if (sameNoCase(listed.c_str(), name.c_str()))
      return true;
  return false;
}
inline bool lessNoCase(const std::string &a, const std::string &b) {
  for (size_t i = 0; i < a.size() && i < b.size(); ++i)
    if (lowerAscii(a[i]) != lowerAscii(b[i]))
      return lowerAscii(a[i]) < lowerAscii(b[i]);
  return a.size() < b.size();
}
// The mods found, in priority order: those named in ModOrder as listed, then
// the others (new ones) alphabetically.
inline std::vector<std::string> orderMods(std::vector<std::string> found,
                                          const std::vector<std::string> &order) {
  std::vector<std::string> ordered;
  for (const std::string &listed : order)
    for (size_t i = 0; i < found.size(); ++i)
      if (sameNoCase(found[i].c_str(), listed.c_str())) {
        ordered.push_back(found[i]);
        found.erase(found.begin() + long(i));
        break;
      }
  for (size_t i = 1; i < found.size(); ++i)
    for (size_t j = i; j > 0 && lessNoCase(found[j], found[j - 1]); --j)
      std::swap(found[j], found[j - 1]);
  ordered.insert(ordered.end(), found.begin(), found.end());
  return ordered;
}
inline bool modFolderAbsolute(const std::string &folder) {
  return (!folder.empty() && (folder[0] == '\\' || folder[0] == '/')) ||
         (folder.size() > 1 && folder[1] == ':');
}

// Notes and readmes that come with a mod, hidden files and folders such as
// .cache, images (no game file is a PNG or JPEG: mod folder images are
// texture-pack textures instead, see textures.hpp), programs and logs, tables
// of the mod itself, and saves and ghosts someone packed by mistake (a .sav
// here would hide the player's own save).
inline bool modFileIgnored(const std::string &name) {
  if (name.empty() || name[0] == '.')
    return true;
  for (const char *ext : {".txt", ".ini", ".md", ".png", ".jpg", ".jpeg", ".dll", ".exe", ".log",
                          ".sav", ".tsv", ".ghost"})
    if (endsWithNoCase(name, ext))
      return true;
  return false;
}

// The PSP outfit voices of one language, in a folder of that name anywhere in a
// mod folder. Only the chosen language's folder is used.
enum class PspVoiceFolder { None, English, Japanese };
constexpr const char *PspVoiceFolderEnglish = "PSP Voices English",
                     *PspVoiceFolderJapanese = "PSP Voices Japanese";
inline PspVoiceFolder pspVoiceFolder(const std::string &folderName) {
  if (sameNoCase(folderName.c_str(), PspVoiceFolderEnglish))
    return PspVoiceFolder::English;
  if (sameNoCase(folderName.c_str(), PspVoiceFolderJapanese))
    return PspVoiceFolder::Japanese;
  return PspVoiceFolder::None;
}

// CRT open modes that only read ("rb", "rt", "r"). MSVC's D deletes on close.
inline bool crtModeReadsOnly(const char *mode) {
  return mode && mode[0] == 'r' && !strpbrk(mode, "wa+D");
}
// mmioOpen flags of a plain read open: not MMIO_WRITE (1), MMIO_READWRITE (2),
// MMIO_CREATE (0x1000), MMIO_PARSE (0x100), MMIO_DELETE (0x200),
// MMIO_EXIST (0x4000) or MMIO_GETTEMP (0x20000).
inline bool mmioFlagsReadOnly(uint32_t flags) {
  return (flags & (0x1u | 0x2u | 0x1000u | 0x100u | 0x200u | 0x4000u | 0x20000u)) == 0;
}

// Files the game checks after reading them; a replacement that fails the
// check would stop the game, so the game's own file is used instead.
enum class ModFileCheck { None, Itm, De2 };
inline ModFileCheck modFileCheckFor(const std::string &key) {
  if (endsWithNoCase(key, ".de2"))
    return ModFileCheck::De2;
  // sound.itm has another format without the trailer.
  if (endsWithNoCase(key, ".itm") && key != "sound.itm")
    return ModFileCheck::Itm;
  return ModFileCheck::None;
}

// The first 8 characters of the upper-cased base name, zero padded: the key
// part of the .itm cipher and of the .de2 header check.
inline void nameKey8(const std::string &key, uint8_t out[8]) {
  memset(out, 0, 8);
  for (size_t i = 0; i < key.size() && i < 8 && key[i] != '.'; ++i)
    out[i] = uint8_t(upperAscii(key[i]));
}

// .itm (scripts, tables, sounds): body, then int32 type, uint32 sum of the
// plain bytes and uint32 0xDE2F xor every plain byte. The game refuses the
// file when either differs (ITM_FORMAT.md). The 15-byte key and 64-byte table
// are read from the game's memory.
struct ItmCipher {
  uint8_t key[15];
  uint8_t table[64];
};
inline uint8_t itmKeystream(const ItmCipher &cipher, const uint8_t name[8], size_t i) {
  size_t t = i & 63;
  uint8_t tableByte = t >= 8 && t < 16 ? name[t - 8] : cipher.table[t];
  return uint8_t((cipher.key[i % 15] + (i & 7)) * tableByte);
}
// Scrambling and unscrambling are the same operation: out = ~(in ^ keystream).
inline void itmScramble(uint8_t *bytes, size_t size, const std::string &key,
                        const ItmCipher &cipher) {
  uint8_t name[8];
  nameKey8(key, name);
  for (size_t i = 0; i < size; ++i)
    bytes[i] = uint8_t(~(bytes[i] ^ itmKeystream(cipher, name, i)));
}
inline uint32_t readU32(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline bool itmChecksumsMatch(const uint8_t *data, size_t size, const std::string &key,
                              const ItmCipher &cipher) {
  if (!data || size < 12)
    return false;
  size_t body = size - 12;
  uint8_t name[8];
  nameKey8(key, name);
  uint32_t sum = 0, mixed = 0;
  for (size_t i = 0; i < body; ++i) {
    uint8_t plain = uint8_t(~(data[i] ^ itmKeystream(cipher, name, i)));
    sum += plain;
    mixed ^= plain;
  }
  return readU32(data + body + 4) == sum && readU32(data + body + 8) == (0xDE2Fu ^ mixed);
}

// .de2 music: u32 sum and u32 xor of a key built from the upper-cased base
// name start the file (de2_header.py); a mismatch feeds the anti-tamper table
// and the game closes itself.
inline void de2ExpectedHeader(const std::string &key, uint32_t &sum, uint32_t &xorWord) {
  uint8_t p[8];
  nameKey8(key, p);
  uint8_t k[32] = {};
  k[1] = p[4] ^ 0x0D; k[0] = p[6] ^ 0x0F; k[2] = p[5] ^ 0x10; k[4] = p[5] ^ 0x11;
  k[3] = p[1] ^ 0x42; k[6] = p[7] ^ 0x3F; k[5] = p[3] ^ 0x2A; k[8] = p[3] ^ 0x23;
  k[7] = p[2] ^ 0x25; k[9] = p[1] ^ 0x49; k[10] = p[0] ^ 0x2B; k[14] = p[7] ^ 0x2B;
  k[15] = p[2] ^ 0x03; k[11] = p[1] ^ 0x57; k[12] = p[1] ^ 0x4D; k[19] = p[2] ^ 0x53;
  k[17] = k[6]; k[18] = p[4] ^ 0x0C; k[13] = p[4] ^ 0x11; k[25] = p[1] ^ 0x3E;
  k[16] = p[6] ^ 0x3F; k[24] = p[5] ^ 0x18; k[20] = p[5] ^ 0x35; k[28] = p[3] ^ 0x01;
  k[31] = p[4] ^ 0x17; k[21] = p[6] ^ 0x2C; k[22] = 0x0E; k[27] = 0x49; k[29] = 0x2C;
  k[23] = p[3] ^ 0x49; k[30] = p[0] ^ 0x71;
  int32_t total = 0, mixed = 0x37;
  for (uint8_t b : k) {
    int32_t s = int8_t(b);
    total += s;
    mixed ^= s;
  }
  sum = uint32_t(total);
  xorWord = uint32_t(mixed);
}
inline bool de2HeaderMatches(const uint8_t *data, size_t size, const std::string &key) {
  if (!data || size < 16)
    return false;
  uint32_t sum, xorWord;
  de2ExpectedHeader(key, sum, xorWord);
  return readU32(data) == sum && readU32(data + 4) == xorWord;
}
} // namespace gurumin
