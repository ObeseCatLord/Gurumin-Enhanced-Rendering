#pragma once
// HD texture packs: the pure parts (no Windows calls), unit tested.
// Game files: 3ddata\<name>.iti textures and 3ddata\<name>.it3 models.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

namespace gurumin {
// Packs.dll ExecUnpack (statically linked into the EN game.exe): u32 size,
// u32 hint, then blocks of u16 length, an LZ77 block with 16-bit flag words,
// and a u8 more-blocks flag. Returns an empty vector on malformed input.
inline std::vector<uint8_t> gpackUnpack(const uint8_t *data, size_t length) {
  std::vector<uint8_t> out;
  if (length < 8)
    return out;
  uint32_t size = uint32_t(data[0] | data[1] << 8 | data[2] << 16 | uint32_t(data[3]) << 24);
  if (size > (64u << 20))
    return {};
  out.reserve(size);
  size_t pos = 8;
  bool bad = false;
  auto byte = [&]() -> unsigned {
    if (pos >= length) {
      bad = true;
      return 0;
    }
    return data[pos++];
  };
  while (out.size() < size && !bad) {
    pos += 2; // block length
    size_t blockStart = out.size();
    // One ignored byte, then 8 flag bits; afterwards 16 at a time.
    byte();
    unsigned bits = byte(), count = 8;
    auto bit = [&]() -> unsigned {
      if (!count) {
        bits = byte();
        bits |= byte() << 8;
        count = 16;
      }
      unsigned b = bits & 1;
      bits >>= 1;
      --count;
      return b;
    };
    auto take = [&](int k) {
      unsigned v = 0;
      while (k--)
        v = v * 2 + bit();
      return v;
    };
    for (;;) {
      if (bad)
        return {};
      if (!bit()) {
        out.push_back(uint8_t(byte()));
        continue;
      }
      unsigned offset;
      if (!bit())
        offset = byte();
      else {
        offset = take(5) * 256;
        offset += byte();
        if (offset == 0)
          break;
        if (offset == 1) {
          unsigned n;
          if (bit()) {
            n = take(4) * 256;
            n += byte();
          } else
            n = take(4);
          uint8_t c = uint8_t(byte());
          out.insert(out.end(), n + 14, c);
          continue;
        }
      }
      unsigned run;
      if (bit())
        run = 2;
      else if (bit())
        run = 3;
      else if (bit())
        run = 4;
      else if (bit())
        run = 5;
      else if (bit())
        run = take(3) + 6;
      else
        run = byte() + 14;
      if (offset > out.size() - blockStart || out.size() + run > size)
        return {};
      size_t from = out.size() - offset;
      for (unsigned i = 0; i < run; ++i)
        out.push_back(out[from + i]);
    }
    if (byte() == 0)
      break;
  }
  if (bad || out.size() < size)
    return {};
  return out;
}

// Lower-case file name without folders and extensions: "3ddata\\Char02b2.iti",
// "Char02b2.iti.png" and "char02b2" all give "char02b2".
inline std::string textureKey(const std::string &path) {
  size_t slash = path.find_last_of("\\/");
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  for (char &c : name)
    if (c >= 'A' && c <= 'Z')
      c = char(c + 32);
  for (const char *ext : {".png", ".iti", ".jpg", ".jpeg", ".it3"}) {
    size_t n = strlen(ext);
    if (name.size() > n && name.compare(name.size() - n, n, ext) == 0)
      name.resize(name.size() - n);
  }
  return name;
}
inline bool replacementImageFile(const std::string &name) {
  std::string lower = name;
  for (char &c : lower)
    if (c >= 'A' && c <= 'Z')
      c = char(c + 32);
  for (const char *ext : {".png", ".jpg", ".jpeg"}) {
    size_t n = strlen(ext);
    if (lower.size() > n && lower.compare(lower.size() - n, n, ext) == 0)
      return true;
  }
  return false;
}

// Texture names used by a model's materials (MAT4 chunks: u32 count, u32
// packed size, ExecUnpack data of count 0x180-byte records with the texture
// name at +0x40 and a second texture at +0x100).
inline std::vector<std::string> it3TextureNames(const std::vector<uint8_t> &file) {
  std::set<std::string> names;
  size_t off = 0;
  auto u32 = [&](size_t at) {
    return uint32_t(file[at] | file[at + 1] << 8 | file[at + 2] << 16 | uint32_t(file[at + 3]) << 24);
  };
  while (off + 8 <= file.size()) {
    uint32_t size = u32(off + 4);
    if (size > file.size() - off - 8)
      break;
    if (!memcmp(&file[off], "MAT4", 4) && size >= 8) {
      uint32_t count = u32(off + 8), packed = u32(off + 12);
      if (count && count < 4096 && packed <= size - 8) {
        auto raw = gpackUnpack(&file[off + 16], packed);
        for (uint32_t i = 0; i < count && (i + 1) * 0x180 <= raw.size(); ++i)
          for (size_t field : {size_t(0x40), size_t(0x100)}) {
            const char *s = reinterpret_cast<const char *>(&raw[i * 0x180 + field]);
            std::string name(s, strnlen(s, 0x40));
            if (!name.empty())
              names.insert(textureKey(name));
          }
      }
    }
    off += 8 + size;
  }
  return {names.begin(), names.end()};
}

// An .iti texture whose pixels are stored raw (types 0 and 1, and 888/889,
// which keep a raw copy after their JPEG). Packed types 666/667 need the
// game's own decoder and are captured when the game loads them.
struct ItiImage {
  int type = -1, width = 0, height = 0;
  std::vector<uint8_t> rgb, alpha; // 3 bytes per pixel each (blue first); alpha grey
  bool ok() const { return !rgb.empty(); }
};
inline ItiImage decodeIti(const std::vector<uint8_t> &d) {
  ItiImage img;
  if (d.size() < 12)
    return img;
  auto u32 = [&](size_t at) {
    return at + 4 <= d.size()
               ? uint32_t(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | uint32_t(d[at + 3]) << 24)
               : 0xffffffffu;
  };
  img.type = int(u32(0));
  img.width = int(u32(4));
  img.height = int(u32(8));
  if (img.width <= 0 || img.height <= 0 || img.width > 8192 || img.height > 8192)
    return img;
  size_t size = size_t(img.width) * img.height * 3, off = 12;
  bool alpha = false;
  if (img.type == 0 || img.type == 1)
    alpha = img.type == 1;
  else if (img.type == 888 || img.type == 889) {
    uint32_t n = u32(12);
    if (n > d.size())
      return img;
    off = 16 + size_t(n);
    if (img.type == 889) {
      uint32_t n2 = u32(off);
      if (n2 > d.size())
        return img;
      off += 4 + size_t(n2);
      alpha = true;
    }
  } else
    return img;
  if (off + size * (alpha ? 2 : 1) > d.size())
    return img;
  img.rgb.assign(d.begin() + off, d.begin() + off + size);
  if (alpha)
    img.alpha.assign(d.begin() + off + size, d.begin() + off + 2 * size);
  return img;
}

// Folder for a texture in the export ("Characters/Parin", "Maps/mp_01", ...),
// from its own name and the models that use it. Character names are those of
// the English release's character table.
struct CharacterBase {
  const char *base, *name;
};
constexpr CharacterBase CharacterBases[] = {
    {"char02b", "Parin"}, {"char02c", "Fake Parin"}, {"char02", "Parin"}, {"charpj", "Parin"},
    {"char06", "Fan"}, {"char07", "Disk"}, {"char08", "Pamela"}, {"char09", "Cylinder"},
    {"char10", "Hyperbolic"}, {"char11", "Prince"}, {"char12", "Cream"}, {"char14", "Popon"},
    {"g_003", "Poco"}, {"g_004", "Pino"}, {"g_005", "Puku"}, {"g_006", "Doug"}, {"g_007", "Motoro"},
    {"g_008", "Pierre"}, {"g_009", "Rocko"}, {"g_010", "Digby"}, {"g_011", "Pecky"}, {"g_012", "Doc"},
    {"g_013", "Chucky"}, {"en_001", "Slime"}, {"en_005", "Fish"}, {"en_006b", "Soccer Ball"},
    {"en_007", "Turtle"}, {"en_008", "Winged"}, {"en_009", "Horned"}, {"en_010", "Spinyspine"},
    {"en_011", "Blackbean"}, {"en_012", "Wizard"}, {"en_013", "King Fish"}, {"en_014", "Shield"},
    {"en_015", "Tree"}, {"en_016", "Armor Slime"}, {"en_017", "Jarhead"}, {"en_018", "Merman"},
    {"en_019", "Box"}, {"en_020", "Blacky"}, {"en_021", "Bug"}, {"en_022", "Gashroom"},
    {"en_023", "Bat"}, {"en_024", "Try Flap"}, {"en_025", "Pumpkin"}, {"en_026", "Bee"},
    {"en_027", "Salaman"}, {"en_028", "Gap Lurker"}, {"en_029", "I.C."}, {"en_030", "Naycorn"},
    {"e_010c", "Rockrock"}, {"o_056", "Spikey Shield"}, {"o_057", "Spiny Ball"},
    {"bs_001b", "Armored Boss Sap"}, {"bs_001", "Boss Sap"}, {"bs_002", "Roger"},
    {"bs_003", "Tokaron"}, {"bs_004", "Mosby"}, {"bs_005", "Giga"}, {"bs_006", "Tokaron"},
};
inline const CharacterBase *characterFor(const std::string &key) {
  const CharacterBase *best = nullptr;
  for (const auto &c : CharacterBases) {
    size_t n = strlen(c.base);
    if (key.compare(0, n, c.base) == 0 && (!best || n > strlen(best->base)))
      best = &c;
  }
  return best;
}
inline std::string characterFolder(const CharacterBase &c) {
  std::string base = c.base;
  const char *kind = base.compare(0, 2, "bs") == 0                             ? "Bosses"
                     : base.compare(0, 2, "en") == 0 || base.compare(0, 2, "e_") == 0 ||
                             base.compare(0, 2, "o_") == 0
                         ? "Enemies"
                         : "Characters";
  return std::string(kind) + "/" + c.name;
}
inline std::string textureGroup(const std::string &key, const std::vector<std::string> &models) {
  if (auto c = characterFor(key))
    return characterFolder(*c);
  // Face textures: cfNN_* belong to charNN (cf02 = Parin).
  if (key.size() > 4 && key[0] == 'c' && key[1] == 'f' && isdigit((unsigned char)key[2]) &&
      isdigit((unsigned char)key[3])) {
    if (auto c = characterFor("char" + key.substr(2, 2) + (key.compare(2, 2, "02") == 0 ? "b" : "")))
      return characterFolder(*c);
    return "Characters/Faces";
  }
  auto starts = [&](const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; };
  if (starts(key, "mp_") && key.size() >= 5)
    return "Maps/" + key.substr(0, 5);
  static const std::pair<const char *, const char *> prefixes[] = {
      {"mp", "Maps"},          {"ksk", "Furniture"},   {"door", "Objects"},  {"o_", "Objects"},
      {"h_", "Objects"},       {"e_", "Objects"},      {"tekiata", "Objects"}, {"eeq", "Equipment"},
      {"eqq", "Equipment"},    {"eq_", "Equipment"},   {"it_", "Items"},     {"kane", "Items"},
      {"okane", "Items"},      {"drill", "Items"},     {"betyo", "Items"},   {"gf", "Interface"},
      {"bdend", "Interface"},  {"menu", "Interface"},  {"waku", "Interface"}, {"fukida", "Interface"},
      {"ico", "Interface"},    {"tit", "Interface"},   {"me_", "Interface"}, {"ef", "Effects"},
      {"celef", "Effects"},    {"zanzo", "Effects"},   {"zanri", "Effects"}, {"kemu", "Effects"},
      {"ripple", "Effects"},   {"awa", "Effects"},     {"honoo", "Effects"}, {"lens", "Effects"},
      {"galaxy", "Effects"},   {"zapa", "Effects"},    {"kumo", "Sky"},      {"env", "Sky"},
      {"umi", "Sky"},          {"bs", "Bosses"},       {"en", "Enemies"},    {"char", "Characters"},
      {"g_", "Characters"},
  };
  auto byName = [&](const std::string &s) -> std::string {
    if (auto c = characterFor(s))
      return characterFolder(*c);
    if (starts(s, "mp_") && s.size() >= 5)
      return "Maps/" + s.substr(0, 5);
    const char *best = nullptr;
    size_t bestLength = 0;
    for (const auto &p : prefixes)
      if (starts(s, p.first) && strlen(p.first) > bestLength) {
        best = p.second;
        bestLength = strlen(p.first);
      }
    return best ? best : "";
  };
  std::string own = byName(key);
  if (!own.empty())
    return own;
  // Otherwise the models decide; a texture several groups use is "Shared".
  std::set<std::string> groups;
  for (const auto &m : models) {
    std::string g = byName(m);
    groups.insert(g.empty() ? "Other" : g);
  }
  if (groups.size() == 1)
    return *groups.begin();
  if (groups.size() > 1) {
    bool maps = true;
    for (auto &g : groups)
      maps = maps && starts(g, "Maps/");
    return maps ? "Maps/Shared" : "Shared";
  }
  return "Other";
}
// "bs_001 (Boss Sap)" for a model of a known character, else the name.
inline std::string modelLabel(const std::string &model) {
  if (auto c = characterFor(model))
    return model + " (" + c->name + ")";
  return model;
}

// Pack folders to use, highest priority first: the names in `list` (comma
// separated), or every folder (`available`, sorted) when the list is empty or
// "*". Folders starting with '_' or '.' (the export) are never packs.
inline std::vector<std::string> texturePackOrder(const std::string &list,
                                                 std::vector<std::string> available) {
  auto usable = [](const std::string &n) { return !n.empty() && n[0] != '_' && n[0] != '.'; };
  std::vector<std::string> result;
  std::string item;
  auto trim = [](std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
      s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
      ++i;
    return s.substr(i);
  };
  std::vector<std::string> named;
  for (size_t i = 0; i <= list.size(); ++i) {
    if (i == list.size() || list[i] == ',') {
      item = trim(item);
      if (!item.empty())
        named.push_back(item);
      item.clear();
    } else
      item += list[i];
  }
  if (named.empty() || (named.size() == 1 && named[0] == "*")) {
    std::sort(available.begin(), available.end());
    for (auto &n : available)
      if (usable(n))
        result.push_back(n);
    return result;
  }
  for (auto &n : named)
    if (usable(n) && std::find(result.begin(), result.end(), n) == result.end())
      result.push_back(n);
  return result;
}

inline std::string htmlEscape(const std::string &s) {
  std::string out;
  for (char c : s)
    switch (c) {
    case '&': out += "&amp;"; break;
    case '<': out += "&lt;"; break;
    case '>': out += "&gt;"; break;
    case '"': out += "&quot;"; break;
    default: out += c;
    }
  return out;
}
// A replacement image the game can take: both sides 1..limit texels.
inline bool replacementSizeAllowed(unsigned width, unsigned height, int limit) {
  return width && height && limit > 0 && width <= unsigned(limit) && height <= unsigned(limit);
}
// Reads a replacement image: `readSize(width, height)` from its header, then,
// only for a size within `limit`, `readPixels(bgra)` into a buffer of
// width*height*4 bytes. Running out of memory is a failure like any other, so
// the caller keeps the game's own texture.
template <class ReadSize, class ReadPixels>
inline bool readReplacementImage(int limit, ReadSize readSize, ReadPixels readPixels, int &w,
                                 int &h, std::vector<uint8_t> &bgra) {
  unsigned width = 0, height = 0;
  bool ok = readSize(width, height);
  w = int(std::min(width, 0x7fffffffu));
  h = int(std::min(height, 0x7fffffffu));
  if (!ok || !replacementSizeAllowed(width, height, limit))
    return false;
  try {
    bgra.resize(size_t(width) * height * 4);
    return readPixels(bgra);
  } catch (const std::bad_alloc &) {
    std::vector<uint8_t>().swap(bgra);
    return false;
  }
}
} // namespace gurumin
