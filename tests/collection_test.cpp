#include "collection_rules.hpp"
#include "settings.hpp"
#include <cassert>
#include <cstdio>

using namespace gurumin;

static TriggerRow chestRow(int map, int flag, int condition = 0) {
  TriggerRow row{};
  row.map = map;
  row.flags[0] = condition;
  strcpy(row.name, "ABOX");
  row.values[6] = flag;
  return row;
}

static void testChests() {
  static int flags[ScriptFlagCount];
  std::vector<TriggerRow> rows = {
      chestRow(102, 2001, -2497), chestRow(102, 2002, 2497), // front and back version
      chestRow(102, 2001, 2497),                             // the same chest's other row
      chestRow(105, 2003), chestRow(105, 3700),              // 3700 refills
  };
  TriggerRow jar{};
  jar.map = 102;
  strcpy(jar.name, "TUBO");
  jar.values[6] = 2004;
  rows.push_back(jar);

  auto chests = permanentChests(rows.data(), int(rows.size()));
  assert(chests.size() == 3);
  Tally all = countOpenedChests(chests, flags);
  assert(all.done == 0 && all.total == 3);

  flags[2001] = (int)(ChestOpenedBit | 1);
  flags[2002] = ((7 << 8 | 2) << 5) | 1; // armed, not opened
  all = countOpenedChests(chests, flags);
  assert(all.done == 1 && all.total == 3);

  Tally front = countAreaChests(rows.data(), int(rows.size()), 102, flags);
  assert(front.done == 1 && front.total == 1);
  flags[2497] = 1;
  Tally back = countAreaChests(rows.data(), int(rows.size()), 102, flags);
  assert(back.total == 2 && back.done == 1);
  Tally other = countAreaChests(rows.data(), int(rows.size()), 105, flags);
  assert(other.total == 2 && other.done == 0);
}

static void testScriptFlagConditions() {
  static int flags[ScriptFlagCount];
  assert(scriptFlagPasses(flags, 0));
  assert(!scriptFlagPasses(flags, 5));
  assert(scriptFlagPasses(flags, -5));
  flags[5] = 3;
  assert(scriptFlagPasses(flags, 5) && !scriptFlagPasses(flags, -5));
  assert(!scriptFlagPasses(flags, 5000) && scriptFlagPasses(flags, -5000));
  assert(permanentChestFlag(2000) && !permanentChestFlag(3600) && !permanentChestFlag(3949) &&
         permanentChestFlag(3950) && !permanentChestFlag(0) && !permanentChestFlag(4000));
}

static void testDungeons() {
  static int flags[ScriptFlagCount];
  DungeonRecord record = decodeDungeonRecord(((4 * 100 + 31) * 100 + 2) * 100 + 5);
  assert(record.minutes == 4 && record.seconds == 31 && record.gameOvers == 2 && record.rank == 5);
  assert(dungeonRecordText(record) == "S+  4:31");
  assert(!decodeDungeonRecord(0).known());
  assert(!strcmp(dungeonRankName(0), "C") && !strcmp(dungeonRankName(3), "A+") &&
         !strcmp(dungeonRankName(7), "S+++") && !strcmp(dungeonRankName(9), "C"));

  assert(dungeons().size() == 27);
  const Dungeon *ruins = dungeonForMap("mp_103");
  assert(ruins && ruins->clearFlag == 2260 && ruins->recordFlag == 1201);
  const Dungeon *back = dungeonForMap("mp_103m");
  assert(back && back->clearFlag == 2276);
  assert(!dungeonForMap("mp_0C0") && !dungeonForMap(""));

  DungeonSummary summary = summarizeDungeons(flags);
  assert(summary.cleared == 0 && summary.total == 27 && summary.sRanks == 0);
  flags[2260] = 1;
  flags[1201] = 50 * 10000 + 4;
  flags[2261] = 3; // cleared with the bonus
  flags[1203] = 2;
  flags[2262] = 2; // bonus bit alone is not a clear
  summary = summarizeDungeons(flags);
  assert(summary.cleared == 2 && summary.sRanks == 1);
}

static void testPlayStats() {
  PlayStats stats;
  stats.enemiesDefeated = 120;
  stats.moneySpent = 99999;
  stats.secondsPlayed = 3725.6;
  stats.distanceWalked = 123456;
  PlayStats back = parsePlayStats(formatPlayStats(stats));
  assert(back.enemiesDefeated == 120 && back.moneySpent == 99999 && back.gameOvers == 0);
  assert(int(back.secondsPlayed) == 3726 && int(back.distanceWalked) == 123456);
  PlayStats junk = parsePlayStats("[Stats]\nGameOvers=-4\nNoSuchKey=3\nEnemiesDefeated\n");
  assert(junk.gameOvers == 0 && junk.enemiesDefeated == 0);

  DamageOutcome hit = damageOutcome(30, 22);
  assert(hit.damage == 8 && !hit.gameOver && !hit.extraLifeUsed);
  DamageOutcome out = damageOutcome(5, 0);
  assert(out.damage == 5 && out.gameOver);
  DamageOutcome saved = damageOutcome(5, 40);
  assert(saved.damage == 5 && saved.extraLifeUsed && !saved.gameOver);
  DamageOutcome blocked = damageOutcome(30, 30);
  assert(blocked.damage == 0 && !blocked.gameOver);
  assert(damageOutcome(0, 0).damage == 0);

  assert(freshDefeat(0) && freshDefeat(1000) && !freshDefeat(1));
  assert(walkedStep(3, 4, 120) == 5 && walkedStep(300, 0, 120) == 0);
  assert(playDuration(3725.6) == "1:02:05");
  assert(distanceText(123456) == "1.2 km" && distanceText(5000) == "50 m");
}

static void testDefaults() {
  ModernSettings settings;
  assert(settings.collectionTracker == CollectionOff && settings.playStatistics == 0);
  assert(validCollectionTracker(CollectionAlways) && !validCollectionTracker(3));
}

int main() {
  testChests();
  testScriptFlagConditions();
  testDungeons();
  testPlayStats();
  testDefaults();
  puts("collection tests passed");
}
