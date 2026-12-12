#pragma once
// Outfits beyond the game's own costumes 0..12: the six PSP outfits (13..18)
// and custom outfits (19..63) described by outfit.ini files in mod folders.
// No game or Windows code here, so the rules can be tested on their own.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace gurumin {
constexpr int OutfitFirstPsp = 13, OutfitLastPsp = 18, OutfitFirstCustom = 19, OutfitLast = 63;
constexpr int OutfitVoiceCount = 15;
// How an outfit becomes available. A custom outfit is always available: the
// game's unlock word has 16 bits and the PSP outfits use bits 10..14.
constexpr int OutfitUnlockAlways = -1, OutfitUnlockChristmas = -2, OutfitUnlockNewYear = -3;
// Helmet rule for the outfit's voices: any helmet (or none), or one helmet item.
constexpr int OutfitVoiceAnyHelmet = -1;

struct Outfit {
  int number = -1;
  char name[48] = "";
  char model[64] = "";      // model file name; "" = <base><number>.it3
  int unlock = OutfitUnlockAlways;
  bool unlockGiven = false; // the file set Unlock
  bool poponTool = false;   // holds Popon's scope tool (the Samurai's sword)
  char toolModel[32] = "";  // used instead of spscop.it3 when poponTool
  char toolName[32] = "";   // shown instead of "Drill" when poponTool
  bool refusesHelmets = false;
  bool hasVoices = false;
  int voiceHelmet = OutfitVoiceAnyHelmet;
  char voices[OutfitVoiceCount][16] = {};
};

inline bool outfitNumberValid(int number) {
  return number >= OutfitFirstPsp && number <= OutfitLast;
}

// The PSP outfits as the PSP Outfits mod (dinput8.dll) defines them. Their
// voices are the pspv rows of the PSP map, handled with the costume voices.
inline Outfit pspOutfit(int number) {
  struct Row { const char *name; int unlock; };
  static const Row rows[] = {{"Vampire Outfit", 10}, {"Samurai Outfit", 11},
                             {"Princess Dress", 12}, {"Armor", 13},
                             {"Witch Outfit", 14},   {"Santa Outfit", OutfitUnlockChristmas}};
  Outfit outfit;
  if (number < OutfitFirstPsp || number > OutfitLastPsp)
    return outfit;
  const Row &row = rows[number - OutfitFirstPsp];
  outfit.number = number;
  snprintf(outfit.name, sizeof(outfit.name), "%s", row.name);
  outfit.unlock = row.unlock;
  if (number == 14) {
    outfit.poponTool = true;
    snprintf(outfit.toolModel, sizeof(outfit.toolModel), "spscop2.it3");
    snprintf(outfit.toolName, sizeof(outfit.toolName), "Samurai Sword");
  }
  outfit.refusesHelmets = number == 18;
  return outfit;
}

inline std::string outfitTrim(const std::string &text) {
  size_t first = text.find_first_not_of(" \t\r\n");
  size_t last = text.find_last_not_of(" \t\r\n");
  return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
}
inline std::string outfitLower(std::string text) {
  for (char &c : text)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  return text;
}
inline bool outfitYes(const std::string &value) {
  std::string v = outfitLower(value);
  return v == "1" || v == "yes" || v == "true" || v == "on";
}
// A decimal or 0x-prefixed number; false when the text is not one.
inline bool outfitNumber(const std::string &value, int &out) {
  if (value.empty())
    return false;
  char *end = nullptr;
  long n = strtol(value.c_str(), &end, 0);
  if (!end || *end)
    return false;
  out = int(n);
  return true;
}
// A file name without folders, as the game asks for it.
inline bool outfitFileName(const std::string &value) {
  return !value.empty() && value.find_first_of("\\/:") == std::string::npos;
}

// Reads one outfit.ini ([Outfit] section). Returns an outfit with number -1
// and the reason in `error` when the file cannot be used.
inline Outfit parseOutfit(const std::string &text, std::string &error) {
  Outfit outfit;
  Outfit invalid;
  bool inSection = false, sawSection = false, numbered = false;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    std::string line = outfitTrim(text.substr(start, end == std::string::npos ? std::string::npos
                                                                              : end - start));
    start = end == std::string::npos ? text.size() + 1 : end + 1;
    if (line.empty() || line[0] == ';' || line[0] == '#')
      continue;
    if (line[0] == '[') {
      inSection = outfitLower(line) == "[outfit]";
      sawSection = sawSection || inSection;
      continue;
    }
    size_t equals = line.find('=');
    if (!inSection || equals == std::string::npos)
      continue;
    std::string key = outfitLower(outfitTrim(line.substr(0, equals)));
    std::string value = outfitTrim(line.substr(equals + 1));
    if (key == "number") {
      if (!outfitNumber(value, outfit.number) || !outfitNumberValid(outfit.number)) {
        error = "Number must be 13 to 63";
        return invalid;
      }
      numbered = true;
    } else if (key == "name") {
      snprintf(outfit.name, sizeof(outfit.name), "%s", value.c_str());
    } else if (key == "model") {
      if (!outfitFileName(value)) {
        error = "Model must be a file name such as char02b19.it3";
        return invalid;
      }
      snprintf(outfit.model, sizeof(outfit.model), "%s", value.c_str());
    } else if (key == "unlock") {
      std::string v = outfitLower(value);
      int bit;
      outfit.unlockGiven = true;
      if (v == "always")
        outfit.unlock = OutfitUnlockAlways;
      else if (v == "christmas")
        outfit.unlock = OutfitUnlockChristmas;
      else if (v == "newyear" || v == "new year")
        outfit.unlock = OutfitUnlockNewYear;
      else if (outfitNumber(v, bit) && bit >= 0 && bit <= 15)
        outfit.unlock = bit;
      else {
        error = "Unlock must be always, christmas, newyear or a bit 0 to 15";
        return invalid;
      }
    } else if (key == "tool") {
      outfit.poponTool = outfitLower(value) == "popon";
    } else if (key == "toolmodel") {
      if (!outfitFileName(value)) {
        error = "ToolModel must be a file name such as spscop2.it3";
        return invalid;
      }
      snprintf(outfit.toolModel, sizeof(outfit.toolModel), "%s", value.c_str());
    } else if (key == "toolname") {
      snprintf(outfit.toolName, sizeof(outfit.toolName), "%s", value.c_str());
    } else if (key == "helmets") {
      outfit.refusesHelmets = outfitLower(value) == "no";
    } else if (key == "voicehelmet") {
      int helmet;
      if (outfitLower(value) == "any")
        outfit.voiceHelmet = OutfitVoiceAnyHelmet;
      else if (outfitNumber(value, helmet) && helmet > 0 && helmet < 0x100)
        outfit.voiceHelmet = helmet;
      else {
        error = "VoiceHelmet must be any or a helmet item number";
        return invalid;
      }
    } else if (key == "voices") {
      int count = 0;
      size_t from = 0;
      while (from <= value.size() && count <= OutfitVoiceCount) {
        size_t comma = value.find(',', from);
        std::string name = outfitTrim(value.substr(from, comma == std::string::npos
                                                             ? std::string::npos
                                                             : comma - from));
        from = comma == std::string::npos ? value.size() + 1 : comma + 1;
        std::string lower = outfitLower(name);
        if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".itm") == 0)
          name.resize(name.size() - 4);
        if (name.empty() || name.size() >= sizeof(outfit.voices[0]) || !outfitFileName(name)) {
          error = "Voices must be 15 voice file names, separated by commas";
          return invalid;
        }
        if (count < OutfitVoiceCount)
          snprintf(outfit.voices[count], sizeof(outfit.voices[0]), "%s", name.c_str());
        ++count;
      }
      if (count != OutfitVoiceCount) {
        error = "Voices must be 15 voice file names, separated by commas";
        return invalid;
      }
      outfit.hasVoices = true;
    }
  }
  if (!sawSection || !numbered) {
    error = "no [Outfit] section with a Number";
    return invalid;
  }
  if (!outfit.name[0])
    snprintf(outfit.name, sizeof(outfit.name), "Outfit %d", outfit.number);
  return outfit;
}

// The outfit a custom file gives for a PSP number keeps the PSP outfit's
// unlock unless the file sets one: a save's PSP unlocks stay meaningful.
inline Outfit overridePspOutfit(const Outfit &custom) {
  Outfit merged = custom;
  if (custom.number >= OutfitFirstPsp && custom.number <= OutfitLastPsp && !custom.unlockGiven)
    merged.unlock = pspOutfit(custom.number).unlock;
  return merged;
}

// The model file of an outfit for the player's base model name (char02b).
inline std::string outfitModelFile(const Outfit &outfit, const char *base) {
  if (outfit.model[0])
    return outfit.model;
  char name[96];
  snprintf(name, sizeof(name), "%s%d.it3", base ? base : "", outfit.number);
  return name;
}

// Whether the outfit may be worn now. `unlocked` is the game's unlock word,
// `season` what the game's SeasonalEvent() returns (1 Christmas, 2 New Year).
inline bool outfitAvailable(const Outfit &outfit, unsigned unlocked, int season) {
  if (outfit.unlock == OutfitUnlockAlways)
    return true;
  if (outfit.unlock == OutfitUnlockChristmas)
    return season == 1;
  if (outfit.unlock == OutfitUnlockNewYear)
    return season == 2;
  return (unlocked >> outfit.unlock) & 1;
}

// The voice variant the outfit's voices play with (1, the variant the voice
// remap uses), or 0 when the outfit's helmet rule is not met.
inline int outfitVoiceVariant(const Outfit &outfit, int helmet, bool voicesReady) {
  if (!voicesReady)
    return 0;
  return outfit.voiceHelmet == OutfitVoiceAnyHelmet || helmet == outfit.voiceHelmet ? 1 : 0;
}

// The tool name as the game's text wants it: spaces become the full-width
// Shift-JIS space the game's own names use.
inline std::string outfitGameText(const char *text, bool lowercase) {
  std::string out;
  for (const char *p = text; *p; ++p) {
    if (*p == ' ')
      out += "\x81\x40";
    else
      out += lowercase && *p >= 'A' && *p <= 'Z' ? char(*p - 'A' + 'a') : *p;
  }
  return out;
}
}
