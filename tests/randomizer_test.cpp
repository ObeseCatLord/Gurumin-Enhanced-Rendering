#include "randomizer_rules.hpp"
#include "settings.hpp"
#include <cassert>
#include <cstdio>

using namespace gurumin;

static void testChestShuffle() {
  std::map<int, int> original;
  for (size_t i = 0; i < shuffledChestFlags().size(); ++i)
    original[shuffledChestFlags()[i]] = i % 3 ? Cookie : PowerOil;
  auto first = shuffleChestItems(original, 1234);
  auto again = shuffleChestItems(original, 1234);
  auto other = shuffleChestItems(original, 1235);
  assert(first == again && first != other);
  assert(first.size() == original.size());
  // The same items as the game, only in other chests.
  std::map<int, int> before, after;
  for (auto [flag, item] : original)
    ++before[item];
  for (auto [flag, item] : first) {
    assert(original.count(flag));
    ++after[item];
  }
  assert(before == after);
  assert(std::is_sorted(shuffledChestFlags().begin(), shuffledChestFlags().end()));
  assert(shuffledChestFlags().size() == 50);
  assert(shuffledChestFlag(2838) && !shuffledChestFlag(2604) && !shuffledChestFlag(3754));
}

static void testChestFlags() {
  int armed = armedChestFlag(Shortcake, 1);
  assert(chestArmedUnopened(armed) && chestFlagItem(armed) == Shortcake && chestFlagCount(armed) == 1);
  assert(!chestArmedUnopened(int(0x80000000u | 1)));       // opened
  assert(!chestArmedUnopened(int(armed | 0x80000000u)));   // opened, some left
  assert(!chestArmedUnopened(1) && !chestArmedUnopened(0)); // empty or not armed
}

static void testDropsAndPrices() {
  SeededRandom random = randomStream(7, DropStream);
  for (int i = 0; i < 200; ++i) {
    EnemyDrops drops = randomDrops(random);
    for (int item : drops.items)
      assert(chestConsumable(item) || (item >= Gold1 && item < Gold500));
  }
  assert(bossOrPersonKind(0) && bossOrPersonKind(30) && bossOrPersonKind(40) &&
         !bossOrPersonKind(26) && !bossOrPersonKind(41));
  SeededRandom prices = randomStream(7, PriceStream);
  for (int i = 0; i < 200; ++i) {
    int price = randomPrice(500, prices);
    assert(price >= 250 && price <= 750 && price % 10 == 0);
  }
  assert(randomPrice(0, prices) == 0 && randomPrice(5, prices) == 10);
}

static void testSeedsAndDefaults() {
  tm day{};
  day.tm_year = 126, day.tm_mon = 11, day.tm_mday = 13;
  assert(dailySeed(day) == 20261213u);
  ModernSettings settings;
  assert(settings.randomizer == RandomizerOff && settings.randomizerSeed == 0);
  assert(validRandomizer(RandomizerOn) && !validRandomizer(2));
}

int main() {
  testChestShuffle();
  testChestFlags();
  testDropsAndPrices();
  testSeedsAndDefaults();
  puts("randomizer tests passed");
}
