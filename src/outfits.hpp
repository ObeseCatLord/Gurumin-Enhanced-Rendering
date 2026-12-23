// The outfit table: the six PSP outfits (13..18) and custom outfits from
// outfit.ini files in the mod folders. Included after mod_files.hpp and
// before costume.hpp, which reads it.
#include "outfit_rules.hpp"

namespace outfits {
static gurumin::Outfit table[gurumin::OutfitLast + 1];
static bool loaded;
static std::vector<std::string> loadedFrom; // the outfit.ini files the table was read from
// The separate PSP Outfits mod (dinput8.dll next to the game) is loaded: it
// then does the PSP outfits' work and psp_outfits.hpp stays off.
static bool pspOutfitsDll;

// The DLL shows this title when it refuses an executable; no other dinput8.dll
// carries it.
static bool isPspOutfitsDll(HMODULE module) {
  wchar_t path[MAX_PATH];
  DWORD n = module ? GetModuleFileNameW(module, path, MAX_PATH) : 0;
  if (!n || n >= MAX_PATH)
    return false;
  FILE *file = _wfopen(path, L"rb");
  if (!file)
    return false;
  std::vector<char> bytes;
  char buffer[65536];
  size_t got;
  while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0 && bytes.size() < (16u << 20))
    bytes.insert(bytes.end(), buffer, buffer + got);
  fclose(file);
  static const wchar_t title[] = L"Gurumin PSP Outfits";
  const char *needle = reinterpret_cast<const char *>(title);
  size_t needleSize = sizeof(title) - sizeof(wchar_t);
  return std::search(bytes.begin(), bytes.end(), needle, needle + needleSize) != bytes.end();
}

static std::string readTextFile(const std::string &path) {
  std::string text;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file)
    return text;
  char buffer[4096];
  size_t got;
  while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0 && text.size() < 65536)
    text.append(buffer, got);
  fclose(file);
  return text;
}

// Reads the table once: the PSP outfits, then each outfit.ini (the first
// folder listed wins when two files use one number).
static void load() {
  if (loaded)
    return;
  loaded = true;
  loadedFrom = mod_files::outfitDefinitions();
  pspOutfitsDll = isPspOutfitsDll(GetModuleHandleA("dinput8.dll"));
  for (int number = gurumin::OutfitFirstPsp; number <= gurumin::OutfitLastPsp; ++number)
    table[number] = gurumin::pspOutfit(number);
  bool custom[gurumin::OutfitLast + 1] = {};
  for (const std::string &path : loadedFrom) {
    std::string error;
    gurumin::Outfit outfit = gurumin::parseOutfit(readTextFile(path), error);
    if (outfit.number < 0) {
      log("Outfits: %s not used: %s", path.c_str(), error.c_str());
      continue;
    }
    if (custom[outfit.number]) {
      log("Outfits: %s not used: outfit %d is already %s", path.c_str(), outfit.number,
          table[outfit.number].name);
      continue;
    }
    custom[outfit.number] = true;
    table[outfit.number] = gurumin::overridePspOutfit(outfit);
    log("Outfits: %d \"%s\" from %s (model %s, tool=%d, helmets=%d, voices=%d)", outfit.number,
        outfit.name, path.c_str(), outfit.model[0] ? outfit.model : "default", outfit.poponTool,
        !outfit.refusesHelmets, outfit.hasVoices);
  }
  log("Outfits: PSP Outfits dinput8.dll=%d", pspOutfitsDll);
}

// After the mod files changed (the launcher's mod manager): read again.
static void modFilesChanged() {
  if (!loaded || loadedFrom == mod_files::outfitDefinitions())
    return;
  for (auto &outfit : table)
    outfit = {};
  loaded = false;
  load();
}

// The outfit with this costume number, or null for the game's own costumes
// and numbers nothing defines.
static const gurumin::Outfit *find(int number) {
  load();
  return number >= gurumin::OutfitFirstPsp && number <= gurumin::OutfitLast &&
                 table[number].number == number
             ? &table[number]
             : nullptr;
}

// The model file of a costume for the player's base name (char02b).
static std::string modelFile(const char *base, int costume) {
  if (const gurumin::Outfit *outfit = find(costume))
    return gurumin::outfitModelFile(*outfit, base);
  char name[96];
  snprintf(name, sizeof(name), gurumin::costumeModelFormat(costume), base ? base : "", costume);
  return name;
}

// Whether a costume's model exists, in a mod folder or in 3ddata.
static bool modelPresent(const char *base, int costume) {
  if (!base)
    return false;
  std::string name = modelFile(base, costume);
  if (mod_files::hasReplacement(name.c_str()))
    return true;
  std::string path = mod_files::gameFolderA() + "3ddata\\" + name;
  DWORD attributes = GetFileAttributesA(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

// Popon (6) and the outfits that hold her scope tool (the Samurai's sword).
static bool holdsPoponTool(int costume) {
  if (costume == gurumin::CostumePopon)
    return true;
  const gurumin::Outfit *outfit = find(costume);
  return outfit && outfit->poponTool;
}

static bool refusesHelmets(int costume) {
  const gurumin::Outfit *outfit = find(costume);
  return outfit && outfit->refusesHelmets;
}

static const char *displayName(int costume) {
  const gurumin::Outfit *outfit = find(costume);
  return outfit ? outfit->name : gurumin::costumeDisplayName(costume);
}
}
