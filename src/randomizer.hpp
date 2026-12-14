// Seeded randomizer (Randomizer, RandomizerSeed; rules in randomizer_rules.hpp).
// Applied once the game has loaded its data, before the first map is set up,
// and put back when turned off:
// - Chests: values[4] (item) of the chests' trigger rows. A chest armed in a
//   loaded save keeps its item in its script flag, so unopened armed chests of
//   the shuffled set are re-armed with their new item.
// - Enemy drops: the three drop items of each enemy kind's record template
//   (g_charRecords[kind] +0xbc/+0xc0/+0xc4), copied into each placed enemy.
// - Prices: the price of each item table entry.
#include "randomizer_rules.hpp"

namespace randomizer {
constexpr uintptr_t CharRecordsRva = 0xb381e0; // g_charRecords[], 0x188 bytes each
constexpr uintptr_t ItemTableRva = 0xb5e3f8;   // item names; g_itemTable's type is at +0x60
constexpr size_t CharRecordSize = 0x188, DropItems = 0xbc, ItemEntrySize = 0xc0, ItemPrice = 0xa8;
constexpr size_t TriggerItem = 0x38; // values[4] of a trigger row
constexpr int EnemyKinds = 58, PricedItems = 96, PlayMode = 1;

static bool applied;
static uint32_t appliedSeed;
static std::map<size_t, int> originalRowItems;        // trigger row -> item
static std::map<int, int> chestItems;                  // flag -> item for this seed
static std::vector<gurumin::EnemyDrops> originalDrops; // by kind
static std::vector<int> originalPrices;                // by item
static double nextRearmAt;

static int &rowItem(size_t row) {
  return game<int>(collection::TriggersRva, row * collection::TriggerRowSize + TriggerItem);
}
static int *drops(int kind) {
  return &game<int>(CharRecordsRva, size_t(kind) * CharRecordSize + DropItems);
}
static int &price(int item) {
  return game<int>(ItemTableRva, size_t(item) * ItemEntrySize + ItemPrice);
}
static const char *itemName(int item) {
  return &game<char>(ItemTableRva, size_t(item) * ItemEntrySize);
}
static int *scriptFlags() { return &game<int>(collection::ScriptFlagsRva); }

// The day's seed is taken once, so midnight does not change a game under way.
static uint32_t chosenSeed() {
  if (modernSettings.randomizerSeed != 0)
    return uint32_t(modernSettings.randomizerSeed);
  static uint32_t today;
  if (!today) {
    time_t now = time(nullptr);
    today = gurumin::dailySeed(*localtime(&now));
  }
  return today;
}

// The game data is in once the enemy templates have their drops and the
// trigger rows have stopped growing for a second.
static bool gameDataLoaded() {
  static int lastCount = -1;
  static double countSince;
  int count = collection::triggerCount();
  double now = nowSeconds();
  if (count != lastCount) {
    lastCount = count;
    countSince = now;
  }
  if (count <= 0 || now - countSince < 1)
    return false;
  for (int kind = 0; kind < EnemyKinds; ++kind)
    if (drops(kind)[2] != 0)
      return true;
  return false;
}

static void rememberOriginals() {
  if (!originalDrops.empty())
    return;
  int rows = collection::triggerCount();
  for (int row = 0; row < rows; ++row) {
    auto &trigger = collection::triggerRows()[size_t(row)];
    if (gurumin::isChestRow(trigger) && gurumin::shuffledChestFlag(trigger.values[6]) &&
        gurumin::chestConsumable(trigger.values[4]))
      originalRowItems[size_t(row)] = trigger.values[4];
  }
  for (int kind = 0; kind < EnemyKinds; ++kind)
    originalDrops.push_back({{drops(kind)[0], drops(kind)[1], drops(kind)[2]}});
  for (int item = 0; item < PricedItems; ++item)
    originalPrices.push_back(price(item));
}

static void apply(uint32_t seed) {
  rememberOriginals();
  std::map<int, int> original;
  for (auto [row, item] : originalRowItems)
    original[collection::triggerRows()[row].values[6]] = item; // rows of one flag share an item
  chestItems = gurumin::shuffleChestItems(original, seed);
  for (auto [row, item] : originalRowItems)
    rowItem(row) = chestItems[collection::triggerRows()[row].values[6]];

  auto dropRandom = gurumin::randomStream(seed, gurumin::DropStream);
  int kindsChanged = 0;
  for (int kind = 0; kind < EnemyKinds; ++kind) {
    gurumin::EnemyDrops chosen = gurumin::randomDrops(dropRandom);
    const auto &before = originalDrops[size_t(kind)];
    bool hadDrops = before.items[0] || before.items[1] || before.items[2];
    if (gurumin::bossOrPersonKind(kind) || !hadDrops)
      continue;
    std::copy(chosen.items, chosen.items + 3, drops(kind));
    ++kindsChanged;
  }

  auto priceRandom = gurumin::randomStream(seed, gurumin::PriceStream);
  for (int item = 1; item < PricedItems; ++item)
    price(item) = gurumin::randomPrice(originalPrices[size_t(item)], priceRandom);

  applied = true;
  appliedSeed = seed;
  nextRearmAt = 0;
  log("Randomizer: seed %u, %d chest rows (%d chests), %d enemy kinds, item 4 '%.20s' price %d -> %d", seed,
      int(originalRowItems.size()), int(chestItems.size()), kindsChanged, itemName(4), originalPrices[4],
      price(4));
}

static void restore() {
  for (auto [row, item] : originalRowItems)
    rowItem(row) = item;
  for (int kind = 0; kind < EnemyKinds; ++kind)
    std::copy(originalDrops[size_t(kind)].items, originalDrops[size_t(kind)].items + 3, drops(kind));
  for (int item = 1; item < PricedItems; ++item)
    price(item) = originalPrices[size_t(item)];
  applied = false;
  log("Randomizer: off, the game's chests, drops and prices are back");
}

// Chests a loaded save armed before (or without) the randomizer.
static void rearmChests() {
  int *flags = scriptFlags();
  int changed = 0;
  for (auto [flag, item] : chestItems) {
    int value = flags[flag];
    if (gurumin::chestArmedUnopened(value) && gurumin::chestFlagItem(value) != item) {
      flags[flag] = gurumin::armedChestFlag(item, gurumin::chestFlagCount(value));
      ++changed;
    }
  }
  if (changed)
    log("Randomizer: %d armed chests given their new items", changed);
  static bool counted;
  if (diagnostics && !counted) {
    counted = true;
    int armed = 0, opened = 0, untouched = 0;
    for (auto [flag, item] : chestItems) {
      int value = flags[flag];
      armed += gurumin::chestArmedUnopened(value);
      opened += gurumin::chestOpened(value);
      untouched += value == 0;
    }
    log("Randomizer: shuffled chests armed %d, opened %d, not yet armed %d", armed, opened, untouched);
  }
}

// Every frame, from Present.
static void frame() {
  bool wanted = modernSettings.randomizer == gurumin::RandomizerOn;
  if (!supported || (!wanted && !applied) || !gameDataLoaded())
    return;
  if (!wanted) {
    restore();
    return;
  }
  uint32_t seed = chosenSeed();
  if (!applied || seed != appliedSeed)
    apply(seed);
  double now = nowSeconds();
  if (game<int>(speedrun::GameModeRva) == PlayMode && now >= nextRearmAt) {
    nextRearmAt = now + 1;
    rearmChests();
  }
}
} // namespace randomizer
