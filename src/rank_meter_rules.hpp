#pragma once
// Live rank meter (RankMeter): the pure part, unit tested in
// tests/rank_meter_test.cpp. rank_meter.hpp reads the inputs from the game.
// The rank is the result card's (decomp value_command.cpp, VALUE_SHOW_RESULT;
// Steam FUN_005ff130): one point each for 90 % of the enemies, 90 % of the
// chests and jars, and few enough game overs; when everything was found, one
// point for that and one each for the time, little damage and accuracy. Any
// game over gives C.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace gurumin {
constexpr int RankMeterOff = 0, RankMeterOn = 1;
inline bool validRankMeter(int value) { return value == RankMeterOff || value == RankMeterOn; }

// Record 90 of the map's record table, from the dungeon's REG lines in map.itm.
struct RankThresholds {
  int enemies, chests, jars, unused0;
  int gameOvers, time, unused1, accuracy; // time: minutes * 100 + seconds
};
static_assert(sizeof(RankThresholds) == 0x20, "two rows of a map record");

struct RankRun {
  int enemies = 0, found = 0; // already capped at the dungeon's totals
  int gameOvers = 0, seconds = 0, damage = 0, maxHealth = 0;
  int attacks = 0, otherAttacks = 0, hits = 0;
};

struct RankResult {
  bool enemies, found, gameOvers, everything, time, damage, accuracy;
  int points;
  int enemyGoal, foundGoal, damageLimit, accuracyScore;
};

// The game's accuracy value: (other * 30 + all * 100) / all + 100 percent of
// the hit percentage, where ordinary attacks count double.
inline float rankAccuracyScore(const RankRun &run) {
  int all = std::max(1, run.attacks + run.otherAttacks);
  int weighted = std::max(1, run.otherAttacks + run.attacks * 2);
  int bonus = (run.otherAttacks * 30 + all * 100) / all + 100;
  int hitPercent = run.hits * 100 / weighted;
  return float(bonus) / 100.0f * float(hitPercent);
}

inline RankResult rankFor(const RankRun &run, const RankThresholds &goal) {
  RankResult r{};
  r.enemyGoal = int(float(goal.enemies) * 0.9f);
  r.foundGoal = int(float(goal.chests + goal.jars) * 0.9f);
  r.damageLimit = run.maxHealth / 5;
  float accuracy = rankAccuracyScore(run);
  r.accuracyScore = int(accuracy);
  r.enemies = run.enemies >= r.enemyGoal;
  r.found = run.found >= r.foundGoal;
  r.gameOvers = run.gameOvers <= goal.gameOvers;
  r.everything = run.found + run.enemies >= goal.chests + goal.jars + goal.enemies;
  int minutes = std::min(run.seconds / 60, 99), seconds = run.seconds / 60 > 99 ? 0 : run.seconds % 60;
  r.time = minutes < goal.time / 100 || (minutes == goal.time / 100 && seconds <= goal.time % 100);
  r.damage = run.damage <= r.damageLimit;
  r.accuracy = accuracy >= float(goal.accuracy);
  r.points = r.enemies + r.found + r.gameOvers;
  if (r.everything)
    r.points += 1 + r.time + r.damage + r.accuracy;
  if (run.gameOvers != 0)
    r.points = 0;
  return r;
}

// The result card's letters: 0 C, 1 B, 2 A, 3 A+, 4 S ... 7 S+++.
inline const char *rankLetters(int points) {
  static const char *const names[] = {"C", "B", "A", "A+", "S", "S+", "S++", "S+++"};
  return names[std::clamp(points, 0, 7)];
}

// The bits the game counts: 31 per flag word.
inline int countFlagBits(const int *words, int count) {
  int bits = 0;
  for (int i = 0; i < count; ++i)
    for (int bit = 0; bit < 31; ++bit)
      bits += (words[i] >> bit) & 1;
  return bits;
}

inline std::string rankClock(int seconds) {
  char text[16];
  snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
  return text;
}
inline std::string rankGoalTime(int time) { return rankClock(time / 100 * 60 + time % 100); }
} // namespace gurumin
