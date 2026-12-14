#include "rank_meter_rules.hpp"
#include "settings.hpp"
#include <cassert>
#include <cstdio>

using namespace gurumin;

// Meter Corridor's REG lines: 30 enemies, 1 + 50 chests and jars, no game
// overs, 6:00, accuracy 900.
static const RankThresholds corridor{30, 1, 50, 0, 0, 600, 5, 900};

static RankRun perfectRun() {
  RankRun run;
  run.enemies = 36, run.found = 58, run.seconds = 5 * 60 + 59, run.maxHealth = 100;
  run.attacks = 50, run.otherAttacks = 50, run.hits = 700; // accuracy 2.15 * 466 = 1001
  return run;
}

static void testRanks() {
  RankResult best = rankFor(perfectRun(), corridor);
  assert(best.points == 7 && std::string(rankLetters(best.points)) == "S+++");
  assert(best.enemyGoal == 27 && best.foundGoal == 45 && best.damageLimit == 20);

  RankRun slow = perfectRun();
  slow.seconds = 6 * 60 + 1;
  assert(rankFor(slow, corridor).points == 6);
  slow.seconds = 6 * 60; // 6:00 itself still counts
  assert(rankFor(slow, corridor).points == 7);

  RankRun partial = perfectRun();
  partial.enemies = 30, partial.found = 45; // 90 %, but not everything: no time, damage or accuracy points
  RankResult r = rankFor(partial, corridor);
  assert(r.found && !r.everything && r.points == 3 && std::string(rankLetters(3)) == "A+");

  RankRun hurt = perfectRun();
  hurt.damage = 21;
  assert(rankFor(hurt, corridor).points == 6);

  RankRun died = perfectRun();
  died.gameOvers = 1;
  assert(rankFor(died, corridor).points == 0 && std::string(rankLetters(0)) == "C");

  RankRun fresh;
  fresh.maxHealth = 100;
  assert(rankFor(fresh, corridor).points == 1); // only "no game overs"
}

static void testAccuracy() {
  RankRun run;
  run.attacks = 10, run.otherAttacks = 0, run.hits = 20; // 100 % of weighted 20
  assert(int(rankAccuracyScore(run)) == 200);
  run.otherAttacks = 10, run.hits = 30; // weighted 30, bonus (300 + 2000) / 20 + 100 = 215
  assert(int(rankAccuracyScore(run)) == 215);
  RankRun none;
  assert(rankAccuracyScore(none) == 0);
}

static void testHelpers() {
  int words[2] = {0x7fffffff, int(0x80000001u)}; // bit 31 is not counted
  assert(countFlagBits(words, 2) == 32);
  assert(rankClock(359) == "5:59" && rankGoalTime(600) == "6:00" && rankGoalTime(1030) == "10:30");
  assert(validRankMeter(1) && !validRankMeter(2));
  ModernSettings settings;
  assert(settings.rankMeter == RankMeterOff);
}

int main() {
  testRanks();
  testAccuracy();
  testHelpers();
  puts("rank meter tests passed");
}
