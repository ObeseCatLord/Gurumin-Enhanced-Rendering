#pragma once
// Collection tracker (CollectionTracker) and play statistics (PlayStatistics):
// the pure part, unit tested in tests/collection_test.cpp. The game side is in
// collection.hpp.
// - Chests: the "ABOX" rows of map.itm's #MapEventTrigger table (all maps are
//   loaded at once). values[6] is the chest's script flag: armed with its item
//   when the map loads, and the game sets bit 31 when Parin opens it. Flags
//   3600-3949 are temporary and refill, so they are not counted.
// - Dungeons: clear flag 2260 + stage (bit 0 cleared), and two record flags:
//   A = (enemies * 100 + chests) * 1000 + jars,
//   B = ((minutes * 100 + seconds) * 100 + game overs) * 100 + rank.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace gurumin {
constexpr int CollectionOff = 0, CollectionAtAreaEntry = 1, CollectionAlways = 2;
inline bool validCollectionTracker(int mode) { return mode >= CollectionOff && mode <= CollectionAlways; }

constexpr int ScriptFlagCount = 4000;
constexpr uint32_t ChestOpenedBit = 0x80000000u;
constexpr int TemporaryChestFirstFlag = 3600, TemporaryChestLastFlag = 3949;

inline bool chestOpened(int flagValue) { return (uint32_t(flagValue) & ChestOpenedBit) != 0; }
inline bool permanentChestFlag(int flag) {
  return flag > 0 && flag < ScriptFlagCount &&
         !(flag >= TemporaryChestFirstFlag && flag <= TemporaryChestLastFlag);
}
// Game::TestScriptFlag: 0 always passes, negative must be clear, out of range
// is clear.
inline bool scriptFlagPasses(const int *flags, int index) {
  if (index < 0)
    return -index >= ScriptFlagCount || flags[-index] == 0;
  if (index == 0)
    return true;
  return index < ScriptFlagCount && flags[index] != 0;
}

// The first 0x48 bytes of a trigger row (GameTrigger, 0xc8 bytes a row).
struct TriggerRow {
  int map;
  int flags[4];
  int event;
  char name[16];
  int values[8];
};
static_assert(sizeof(TriggerRow) == 0x48, "GameTrigger up to its labels");
inline bool isChestRow(const TriggerRow &row) { return !strncmp(row.name, "ABOX", 16); }
inline bool rowConditionsPass(const TriggerRow &row, const int *flags) {
  for (int flag : row.flags)
    if (!scriptFlagPasses(flags, flag))
      return false;
  return true;
}

struct Chest {
  int map, flag;
};
// Every permanent chest once, by its flag (a chest can have a row for the
// front and the back version of a map).
inline std::vector<Chest> permanentChests(const TriggerRow *rows, int count) {
  std::vector<Chest> chests;
  std::map<int, bool> seen;
  for (int i = 0; i < count; ++i) {
    const TriggerRow &row = rows[i];
    int flag = row.values[6];
    if (!isChestRow(row) || !permanentChestFlag(flag) || seen[flag])
      continue;
    seen[flag] = true;
    chests.push_back({row.map, flag});
  }
  return chests;
}

struct Tally {
  int done = 0, total = 0;
};
inline Tally countOpenedChests(const std::vector<Chest> &chests, const int *flags) {
  Tally tally;
  for (const Chest &chest : chests) {
    ++tally.total;
    tally.done += chestOpened(flags[chest.flag]);
  }
  return tally;
}
// Chests of the current map whose rows are in effect now (front or back
// version, story conditions), temporary ones included.
inline Tally countAreaChests(const TriggerRow *rows, int count, int map, const int *flags) {
  Tally tally;
  std::map<int, bool> seen;
  for (int i = 0; i < count; ++i) {
    const TriggerRow &row = rows[i];
    int flag = row.values[6];
    if (!isChestRow(row) || row.map != map || flag <= 0 || flag >= ScriptFlagCount || seen[flag] ||
        !rowConditionsPass(row, flags))
      continue;
    seen[flag] = true;
    ++tally.total;
    tally.done += chestOpened(flags[flag]);
  }
  return tally;
}

// Dungeons: the clear flag, the time and rank record flag (B), and the map
// names it covers (map.txt #MapTable; "m" maps are the back versions).
struct Dungeon {
  int clearFlag, recordFlag;
  const char *name;
  const char *maps[3];
};
inline const std::vector<Dungeon> &dungeons() {
  static const std::vector<Dungeon> list = {
      {2260, 1201, "Meter Corridor", {"mp_102", "mp_103", "mp_104"}},
      {2261, 1203, "Centimeter Hall", {"mp_105"}},
      {2286, 1251, "Nanometer Shrine", {"mp_111", "mp_112", "mp_113"}},
      {2262, 1205, "Cheery Forest Path", {"mp_501", "mp_502"}},
      {2271, 1207, "Eerie Way", {"mp_503", "mp_504"}},
      {2263, 1209, "Forest Ballroom", {"mp_505"}},
      {2264, 1211, "Bracken Hollow", {"mp_201", "mp_202"}},
      {2273, 1213, "Forgotten Den", {"mp_203", "mp_204", "mp_205"}},
      {2265, 1215, "Ancient Lagoon", {"mp_206"}},
      {2266, 1217, "Fairies' Nest", {"mp_601", "mp_602", "mp_603"}},
      {2272, 1219, "Sky Steps", {"mp_604", "mp_605"}},
      {2267, 1221, "Star Ridge", {"mp_606"}},
      {2268, 1223, "Crystal Way", {"mp_301", "mp_302", "mp_303"}},
      {2269, 1225, "Sapphire Line", {"mp_304", "mp_305"}},
      {2292, 1263, "Topaz Path", {"mp_306"}},
      {2270, 1227, "Great Fang", {}},
      {2276, 1229, "Mile Palace", {"mp_102m", "mp_103m", "mp_104m"}},
      {2287, 1253, "Kilometer Path", {"mp_111m", "mp_112m", "mp_113m"}},
      {2278, 1233, "Bats' Hideaway", {"mp_501m", "mp_502m"}},
      {2277, 1231, "Serpent Road", {"mp_503m", "mp_504m"}},
      {2280, 1237, "Shadow Grotto", {"mp_201m", "mp_202m"}},
      {2279, 1235, "Tumultuous Cave", {"mp_203m", "mp_204m", "mp_205m"}},
      {2282, 1241, "Heaven's Hill", {"mp_601m", "mp_602m", "mp_603m"}},
      {2281, 1239, "Dragon's Back", {"mp_604m", "mp_605m"}},
      {2284, 1245, "Amethyst Road", {"mp_301m", "mp_302m", "mp_303m"}},
      {2283, 1243, "Ruby Cave", {"mp_304m", "mp_305m"}},
      {2285, 1249, "Oblivion Abyss", {}},
  };
  return list;
}
inline const Dungeon *dungeonForMap(const std::string &mapName) {
  for (const Dungeon &dungeon : dungeons())
    for (const char *map : dungeon.maps)
      if (map && mapName == map)
        return &dungeon;
  return nullptr;
}
inline bool dungeonCleared(const int *flags, const Dungeon &dungeon) {
  return (flags[dungeon.clearFlag] & 1) != 0;
}

struct DungeonRecord {
  int minutes = 0, seconds = 0, gameOvers = 0, rank = 0;
  bool known() const { return rank != 0 || minutes != 0 || seconds != 0; }
};
inline DungeonRecord decodeDungeonRecord(int value) {
  DungeonRecord record;
  if (value <= 0)
    return record;
  record.rank = value % 100;
  record.gameOvers = value / 100 % 100;
  record.seconds = value / 10000 % 100;
  record.minutes = value / 1000000;
  return record;
}
// The result screen's rank letters: 1 B, 2 A, 3 A+, 4 S ... 7 S+++, else C.
inline const char *dungeonRankName(int rank) {
  static const char *names[] = {"C", "B", "A", "A+", "S", "S+", "S++", "S+++"};
  return rank >= 1 && rank <= 7 ? names[rank] : "C";
}
constexpr int RankS = 4;
inline std::string dungeonRecordText(const DungeonRecord &record) {
  char text[48];
  snprintf(text, sizeof(text), "%s  %d:%02d", dungeonRankName(record.rank), record.minutes,
           record.seconds);
  return text;
}

struct DungeonSummary {
  int cleared = 0, total = 0, sRanks = 0;
};
inline DungeonSummary summarizeDungeons(const int *flags) {
  DungeonSummary summary;
  for (const Dungeon &dungeon : dungeons()) {
    ++summary.total;
    if (!dungeonCleared(flags, dungeon))
      continue;
    ++summary.cleared;
    if (decodeDungeonRecord(flags[dungeon.recordFlag]).rank >= RankS)
      ++summary.sRanks;
  }
  return summary;
}

// Play statistics, kept for all play in stats\play statistics.ini.
struct PlayStats {
  long long enemiesDefeated = 0, damageTaken = 0, gameOvers = 0, extraLivesUsed = 0,
            chestsOpened = 0, moneyEarned = 0, moneySpent = 0, areasEntered = 0;
  double secondsPlayed = 0, distanceWalked = 0;
};
struct PlayStatField {
  const char *key;
  long long PlayStats::*count;
};
inline const std::vector<PlayStatField> &playStatCounts() {
  static const std::vector<PlayStatField> fields = {
      {"EnemiesDefeated", &PlayStats::enemiesDefeated}, {"DamageTaken", &PlayStats::damageTaken},
      {"GameOvers", &PlayStats::gameOvers},             {"ExtraLivesUsed", &PlayStats::extraLivesUsed},
      {"ChestsOpened", &PlayStats::chestsOpened},       {"MoneyEarned", &PlayStats::moneyEarned},
      {"MoneySpent", &PlayStats::moneySpent},           {"AreasEntered", &PlayStats::areasEntered},
  };
  return fields;
}
inline std::string formatPlayStats(const PlayStats &stats) {
  std::string text = "; Gurumin Enhanced Rendering play statistics (all saves together)\r\n[Stats]\r\n";
  char line[96];
  for (const PlayStatField &field : playStatCounts()) {
    snprintf(line, sizeof(line), "%s=%lld\r\n", field.key, stats.*field.count);
    text += line;
  }
  snprintf(line, sizeof(line), "SecondsPlayed=%.0f\r\nDistanceWalked=%.0f\r\n", stats.secondsPlayed,
           stats.distanceWalked);
  return text + line;
}
inline PlayStats parsePlayStats(const std::string &text) {
  PlayStats stats;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    size_t equals = line.find('=');
    if (equals == std::string::npos)
      continue;
    std::string key = line.substr(0, equals);
    double value = atof(line.c_str() + equals + 1);
    if (value < 0)
      continue;
    for (const PlayStatField &field : playStatCounts())
      if (key == field.key)
        stats.*field.count = (long long)value;
    if (key == "SecondsPlayed")
      stats.secondsPlayed = value;
    if (key == "DistanceWalked")
      stats.distanceWalked = value;
  }
  return stats;
}

// Player_TakeDamage: health before and after the call. An extra life refills
// health at 0, so a rise means the hit took the rest of her health.
struct DamageOutcome {
  int damage = 0;
  bool gameOver = false, extraLifeUsed = false;
};
inline DamageOutcome damageOutcome(int healthBefore, int healthAfter) {
  DamageOutcome outcome;
  if (healthBefore <= 0)
    return outcome;
  if (healthAfter > healthBefore) {
    outcome.damage = healthBefore;
    outcome.extraLifeUsed = true;
  } else {
    outcome.damage = healthBefore - healthAfter;
    outcome.gameOver = healthAfter <= 0;
  }
  return outcome;
}
// Enemy_Defeat acts only on a fresh defeat (phase 0, or 1000 when delayed).
inline bool freshDefeat(int phase) { return phase == 0 || phase == 1000; }

// One frame of walking: horizontal distance, ignoring jumps of a map change
// or a warp (more than `largestStep` units).
inline double walkedStep(double dx, double dy, double largestStep) {
  double step = __builtin_sqrt(dx * dx + dy * dy);
  return step <= largestStep ? step : 0;
}
// Shown in metres at an estimated 100 units a metre.
constexpr double UnitsPerMetre = 100;

inline std::string playDuration(double seconds) {
  long long total = (long long)seconds;
  char text[32];
  snprintf(text, sizeof(text), "%lld:%02lld:%02lld", total / 3600, total / 60 % 60, total % 60);
  return text;
}
inline std::string distanceText(double units) {
  char text[32];
  double metres = units / UnitsPerMetre;
  if (metres >= 1000)
    snprintf(text, sizeof(text), "%.1f km", metres / 1000);
  else
    snprintf(text, sizeof(text), "%.0f m", metres);
  return text;
}
} // namespace gurumin
