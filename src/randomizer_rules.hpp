#pragma once
// Seeded randomizer (Randomizer, RandomizerSeed): the pure part, unit tested
// in tests/randomizer_test.cpp. The game side is in randomizer.hpp.
// - Chests: the consumables of 50 chests (Cookie, Chocolate, Power Oil,
//   Shortcake, Energy Oil) are shuffled among those chests. Quest, medal,
//   helmet and mystery bag chests are never touched.
// - Enemy drops: each ordinary enemy kind gets three drop items (2% each)
//   from the consumables and coins.
// - Prices: every item's price is scaled by 50%-150%, in steps of 10.
// The same seed always gives the same game.
#include <algorithm>
#include <cstdint>
#include <ctime>
#include <map>
#include <vector>

namespace gurumin {
constexpr int RandomizerOff = 0, RandomizerOn = 1;
inline bool validRandomizer(int mode) { return mode == RandomizerOff || mode == RandomizerOn; }

// SplitMix64: small, fast and the same everywhere.
class SeededRandom {
public:
  explicit SeededRandom(uint64_t seed) : state_(seed) {}
  uint64_t next() {
    uint64_t z = (state_ += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  int below(int count) { return count > 0 ? int(next() % uint64_t(count)) : 0; }

private:
  uint64_t state_;
};
// Separate streams for chests, drops and prices, so one changing does not
// move the others.
constexpr uint64_t ChestStream = 1, DropStream = 2, PriceStream = 3;
inline SeededRandom randomStream(uint32_t seed, uint64_t stream) {
  return SeededRandom((uint64_t(seed) << 8) ^ (stream * 0x2545f4914f6cdd1dull));
}

// RandomizerSeed=0: the day's seed (YYYYMMDD), the same for everyone that day.
inline uint32_t dailySeed(const tm &day) {
  return uint32_t((day.tm_year + 1900) * 10000 + (day.tm_mon + 1) * 100 + day.tm_mday);
}

constexpr int Cookie = 4, Chocolate = 5, PowerOil = 19, Shortcake = 20, EnergyOil = 22;
constexpr int Gold1 = 81, Gold500 = 86;
inline bool chestConsumable(int item) {
  return item == Cookie || item == Chocolate || item == PowerOil || item == Shortcake ||
         item == EnergyOil;
}
// Chests that hold only one of the consumables and share their flag with no
// quest row (map.txt #MapEventTrigger, checked row by row).
inline const std::vector<int> &shuffledChestFlags() {
  static const std::vector<int> flags = {
      2077, 2079, 2080, 2081, 2082, 2083, 2084, 2238, 2450, 2832, 2834, 2835, 2836,
      2837, 2838, 2839, 2840, 2841, 2842, 2843, 2844, 2845, 2846, 2847, 2848, 2849,
      3601, 3603, 3605, 3607, 3608, 3611, 3613, 3650, 3652, 3654, 3655, 3656, 3697,
      3698, 3699, 3700, 3749, 3750, 3751, 3752, 3753, 3775, 3800, 3899};
  return flags;
}
inline bool shuffledChestFlag(int flag) {
  const auto &flags = shuffledChestFlags();
  return std::binary_search(flags.begin(), flags.end(), flag);
}

// The chests' items shuffled among them: the same items as the game, each
// in another chest. `original` maps flag -> item.
inline std::map<int, int> shuffleChestItems(const std::map<int, int> &original, uint32_t seed) {
  std::vector<int> flags, items;
  for (auto [flag, item] : original) {
    flags.push_back(flag);
    items.push_back(item);
  }
  SeededRandom random = randomStream(seed, ChestStream);
  for (size_t i = items.size(); i > 1; --i)
    std::swap(items[i - 1], items[size_t(random.below(int(i)))]);
  std::map<int, int> shuffled;
  for (size_t i = 0; i < flags.size(); ++i)
    shuffled[flags[i]] = items[i];
  return shuffled;
}

// A chest flag armed with its item (map setup): ((item << 8) | count) << 5 | 1,
// bit 31 once opened.
inline bool chestArmedUnopened(int value) {
  return (value & 0xf) == 1 && !(uint32_t(value) & 0x80000000u) && ((value >> 13) & 0xff) != 0;
}
inline int chestFlagItem(int value) { return (value >> 13) & 0xff; }
inline int chestFlagCount(int value) { return (value >> 5) & 0xff; }
inline int armedChestFlag(int item, int count) { return ((item << 8) | count) << 5 | 1; }

// Enemy kinds: bosses, townspeople and kinds without drops keep theirs.
inline bool bossOrPersonKind(int kind) {
  return kind <= 20 || kind == 25 || (kind >= 28 && kind <= 32) || kind == 35 || kind == 37 ||
         kind == 40;
}
struct EnemyDrops {
  int items[3];
};
inline EnemyDrops randomDrops(SeededRandom &random) {
  static const int pool[] = {Cookie, Chocolate, PowerOil, Shortcake, EnergyOil,
                             81,     82,        83,       84,        85};
  EnemyDrops drops{};
  for (int &item : drops.items)
    item = pool[random.below(int(sizeof(pool) / sizeof(pool[0])))];
  return drops;
}

// 50%-150% of the price, a multiple of 10 (at least 10).
inline int randomPrice(int price, SeededRandom &random) {
  if (price <= 0)
    return price;
  int percent = 50 + 10 * random.below(11);
  int scaled = int((long long)price * percent / 100);
  return std::max(10, (scaled + 5) / 10 * 10);
}
} // namespace gurumin
