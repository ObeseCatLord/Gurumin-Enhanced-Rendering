// Collection tracker (CollectionTracker) and play statistics (PlayStatistics).
// - Tracker: chests opened in this area and in the whole game, dungeons
//   cleared, S ranks and this dungeon's best record, read from the script
//   flags and the trigger table (collection_rules.hpp). Shown for a moment at
//   each area entry, or always, on the right of the screen; not in event scenes.
// - Statistics, for all play together in stats\play statistics.ini: enemies
//   defeated (Enemy_Defeat), damage, game overs and extra lives (the mutators'
//   Player_TakeDamage hook), chests opened, money earned and spent, areas
//   entered, time playing and distance walked outside event scenes (polled in
//   play mode).
// F8 shows both in a larger panel until pressed again.
#include "collection_rules.hpp"

namespace collection {
constexpr uintptr_t ScriptFlagsRva = 0xf32c84;  // g_game script flags ch[4000]
constexpr uintptr_t TriggersRva = 0xc97d1c;     // g_game.triggers[3400], 0xc8 bytes each
constexpr uintptr_t TriggerCountRva = 0xd3dd5c; // g_game.triggerCount
constexpr uintptr_t CurrentMapRva = 0xf32c78;   // g_game.currentMap
constexpr uintptr_t MoneyRva = 0xb38298;        // Parin's money (capped at 99999)
constexpr uintptr_t SaveSecondsRva = 0x5e33a8;  // the save's play time in seconds
constexpr uintptr_t CharPhaseRva = 0x515cb8;    // g_charPhase[], per character
constexpr uintptr_t EnemyDefeatRva = 0x2cce80;  // Enemy_Defeat(int index), cdecl
constexpr int PlayMode = 1, TriggerLimit = 3400;
constexpr size_t TriggerRowSize = 0xc8;
constexpr double AreaEntryShownFor = 6, SaveEvery = 15, LargestWalkStep = 120;
constexpr int ProgressKey = VK_F8;

using EnemyDefeatFn = int(__cdecl *)(int);
static EnemyDefeatFn nativeEnemyDefeat;
static bool statsHooksTried, defeatHooked, damageHooked;
static gurumin::PlayStats stats, savedStats;
static bool statsLoaded;
static double lastSaveAt, lastFrameAt;
static int lastMoney = -1, lastMode = -1;
static std::string lastMap;
static std::vector<int> lastChestFlags;
static std::vector<gurumin::Chest> chests;
static int chestsFromRows = -1;
static double areaEnteredAt = -100;
static bool areaEntryPending;
static bool statsRunning; // counted in the last frame too
// GURUMIN_SHOW_PROGRESS (testing aid): start with the F8 panel shown.
static bool progressShown = getenv("GURUMIN_SHOW_PROGRESS") != nullptr, progressKeyDown;
static bool havePosition;
static float lastX, lastY;
static TextPanel areaPanel, progressPanel;

static std::string statsFolder() { return mod_files::gameFolderA() + "stats\\"; }
static std::string statsPath() { return statsFolder() + "play statistics.ini"; }
static const int *scriptFlags() { return reinterpret_cast<const int *>(gameAddress(ScriptFlagsRva)); }
static int triggerCount() {
  int count = game<int>(TriggerCountRva);
  return count < 0 ? 0 : std::min(count, TriggerLimit);
}
// The trigger rows as the tracker reads them.
// The game loads every map's rows once at start, so they are copied again
// only when their number changes.
static const std::vector<gurumin::TriggerRow> &triggerRows() {
  static std::vector<gurumin::TriggerRow> rows;
  int count = triggerCount();
  if (int(rows.size()) == count)
    return rows;
  rows.resize(size_t(count));
  auto first = reinterpret_cast<const char *>(gameAddress(TriggersRva));
  for (int i = 0; i < count; ++i) {
    memcpy(&rows[size_t(i)], first + size_t(i) * TriggerRowSize, sizeof(gurumin::TriggerRow));
    rows[size_t(i)].name[15] = 0;
  }
  return rows;
}
static std::string mapName() {
  std::string map(reinterpret_cast<const char *>(gameAddress(speedrun::MapNameRva)), 0, 15);
  return map.c_str();
}

static int __cdecl enemyDefeatHook(int index) {
  if (modernSettings.playStatistics && index > 0 && gurumin::freshDefeat(game<int>(CharPhaseRva, size_t(index) * 4)))
    ++stats.enemiesDefeated;
  return nativeEnemyDefeat(index);
}
static void heardDamage(int healthBefore, int healthAfter) {
  if (!modernSettings.playStatistics)
    return;
  auto outcome = gurumin::damageOutcome(healthBefore, healthAfter);
  stats.damageTaken += outcome.damage;
  stats.gameOvers += outcome.gameOver;
  stats.extraLivesUsed += outcome.extraLifeUsed;
}

static void loadStats() {
  statsLoaded = true;
  std::string path = statsPath();
  auto bytes = textures::readFile(std::wstring(path.begin(), path.end()));
  stats = gurumin::parsePlayStats(std::string(bytes.begin(), bytes.end()));
  savedStats = stats;
}
static bool statsChanged() {
  for (const auto &field : gurumin::playStatCounts())
    if (stats.*field.count != savedStats.*field.count)
      return true;
  return int(stats.secondsPlayed) != int(savedStats.secondsPlayed) ||
         int(stats.distanceWalked) != int(savedStats.distanceWalked);
}
static void saveStats() {
  if (!statsChanged())
    return;
  CreateDirectoryA(statsFolder().c_str(), nullptr);
  std::string path = statsPath(), temporary = path + ".new";
  FILE *file = fopen(temporary.c_str(), "wb");
  if (!file) {
    log("Play statistics: cannot write %s", temporary.c_str());
    return;
  }
  std::string text = gurumin::formatPlayStats(stats);
  bool written = fwrite(text.data(), 1, text.size(), file) == text.size();
  written = fclose(file) == 0 && written;
  if (written && MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    savedStats = stats;
}

static void installStatsHooks() {
  statsHooksTried = true;
  auto target = reinterpret_cast<void *>(gameAddress(EnemyDefeatRva));
  defeatHooked = MH_CreateHook(target, reinterpret_cast<void *>(enemyDefeatHook),
                               reinterpret_cast<void **>(&nativeEnemyDefeat)) == MH_OK &&
                 MH_EnableHook(target) == MH_OK;
  mutators::damageListener = heardDamage;
  damageHooked = mutators::installDamageHook();
  log("Play statistics: enemy defeat hook=%d damage hook=%d", defeatHooked, damageHooked);
}

// Newly opened permanent and temporary chests: the opened bit of each chest
// flag, compared with the last frame. Many at once is a save being loaded.
static void countOpenedChests(const std::vector<gurumin::TriggerRow> &rows, const int *flags) {
  std::vector<int> now;
  for (const auto &row : rows)
    if (gurumin::isChestRow(row) && row.values[6] > 0 && row.values[6] < gurumin::ScriptFlagCount)
      now.push_back(row.values[6]);
  std::sort(now.begin(), now.end());
  now.erase(std::unique(now.begin(), now.end()), now.end());
  std::vector<int> opened;
  for (int flag : now)
    opened.push_back(gurumin::chestOpened(flags[flag]) ? flag : -flag);
  if (opened.size() == lastChestFlags.size()) {
    int newly = 0;
    for (size_t i = 0; i < opened.size(); ++i)
      newly += opened[i] > 0 && lastChestFlags[i] < 0;
    if (newly <= 2)
      stats.chestsOpened += newly;
  }
  lastChestFlags = std::move(opened);
}

static void walk() {
  auto actor = reinterpret_cast<const char *>(gameAddress(mutators::PlayerActorRva));
  auto position = reinterpret_cast<const float *>(actor + mutators::WorldMatrix + 0x30);
  if (havePosition)
    stats.distanceWalked += gurumin::walkedStep(position[0] - lastX, position[1] - lastY, LargestWalkStep);
  lastX = position[0];
  lastY = position[1];
  havePosition = true;
}

// Money: rises are earnings, drops are spending, while playing the same map
// (a loaded save changes the map or the mode first).
static void countMoney(bool sameArea) {
  int money = game<int>(MoneyRva);
  if (sameArea && lastMoney >= 0 && money >= 0 && money <= 99999) {
    if (money > lastMoney)
      stats.moneyEarned += money - lastMoney;
    else
      stats.moneySpent += lastMoney - money;
  }
  lastMoney = money;
}

static void updateStats(double now, int mode, const std::string &map,
                        const std::vector<gurumin::TriggerRow> &rows, const int *flags) {
  if (!statsLoaded)
    loadStats();
  if (!statsHooksTried)
    installStatsHooks();
  // Switched on just now: what changed while it was off does not count.
  bool resumed = !statsRunning;
  statsRunning = true;
  if (resumed)
    lastFrameAt = 0;
  bool playing = mode == PlayMode && !map.empty();
  bool sameArea = !resumed && playing && lastMode == PlayMode && map == lastMap;
  if (!resumed && playing && lastMode == PlayMode && map != lastMap && !lastMap.empty())
    ++stats.areasEntered;
  if (playing && lastFrameAt > 0 && now > lastFrameAt)
    stats.secondsPlayed += std::min(now - lastFrameAt, 0.25);
  lastFrameAt = now;
  if (sameArea) {
    if (game<int>(vrconst::Script) == 0)
      walk();
    else
      havePosition = false; // event scenes move her, not the player
    countOpenedChests(rows, flags);
  } else {
    havePosition = false;
    lastChestFlags.clear();
  }
  countMoney(sameArea);
  if (now - lastSaveAt >= SaveEvery || mode != lastMode || (playing && map != lastMap)) {
    lastSaveAt = now;
    saveStats();
  }
}

static std::vector<PanelLine> trackerLines(const std::vector<gurumin::TriggerRow> &rows,
                                           const int *flags, const std::string &map) {
  if (chestsFromRows != int(rows.size())) {
    chestsFromRows = int(rows.size());
    chests = gurumin::permanentChests(rows.data(), int(rows.size()));
    log("Collection tracker: %d trigger rows, %d permanent chests", chestsFromRows, int(chests.size()));
    for (const auto &dungeon : gurumin::dungeons())
      if (diagnostics)
        log("  %s: clear %d record %d %d", dungeon.name, flags[dungeon.clearFlag],
            flags[dungeon.recordFlag - 1], flags[dungeon.recordFlag]);
  }
  auto count = [](const gurumin::Tally &tally) {
    return std::to_string(tally.done) + " / " + std::to_string(tally.total);
  };
  auto finished = [](const gurumin::Tally &tally) {
    return tally.total > 0 && tally.done == tally.total ? PanelGold : RGB(235, 235, 235);
  };
  std::vector<PanelLine> lines;
  gurumin::Tally area = gurumin::countAreaChests(rows.data(), int(rows.size()), game<int>(CurrentMapRva), flags);
  gurumin::Tally all = gurumin::countOpenedChests(chests, flags);
  gurumin::DungeonSummary dungeons = gurumin::summarizeDungeons(flags);
  PanelLine heading;
  heading.left = "Collection";
  heading.leftColor = PanelGrey;
  lines.push_back(heading);
  if (area.total > 0)
    lines.push_back({"Chests here", count(area), PanelGrey, finished(area)});
  lines.push_back({"Chests opened", count(all), PanelGrey, finished(all)});
  gurumin::Tally cleared{dungeons.cleared, dungeons.total};
  lines.push_back({"Dungeons cleared", count(cleared), PanelGrey, finished(cleared)});
  lines.push_back({"S ranks or better", std::to_string(dungeons.sRanks), PanelGrey, RGB(235, 235, 235)});
  if (const gurumin::Dungeon *dungeon = gurumin::dungeonForMap(map)) {
    auto record = gurumin::decodeDungeonRecord(flags[dungeon->recordFlag]);
    lines.push_back({dungeon->name, record.known() ? gurumin::dungeonRecordText(record) : "no record",
                     PanelGrey, record.rank >= gurumin::RankS ? PanelGold : RGB(235, 235, 235)});
  }
  return lines;
}

static std::vector<PanelLine> statsLines() {
  auto number = [](long long value) { return std::to_string(value); };
  std::vector<PanelLine> lines;
  PanelLine heading;
  heading.left = "Play statistics";
  heading.leftColor = PanelGrey;
  lines.push_back(heading);
  lines.push_back({"Time playing", gurumin::playDuration(stats.secondsPlayed), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"This save's clock", gurumin::playDuration(std::max(0, game<int>(SaveSecondsRva))),
                   PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Enemies defeated", number(stats.enemiesDefeated), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Chests opened", number(stats.chestsOpened), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Damage taken", number(stats.damageTaken), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Game overs", number(stats.gameOvers), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Extra lives used", number(stats.extraLivesUsed), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Money earned", number(stats.moneyEarned), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Money spent", number(stats.moneySpent), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Areas entered", number(stats.areasEntered), PanelGrey, RGB(235, 235, 235)});
  lines.push_back({"Distance walked", gurumin::distanceText(stats.distanceWalked), PanelGrey,
                   RGB(235, 235, 235)});
  return lines;
}

static void drawPanel(IDirect3DDevice9 *device, TextPanel &panel, const std::vector<PanelLine> &lines,
                      int columns, bool centred) {
  drawProgressImage(device, [&](UINT targetWidth, UINT targetHeight, OverlayImage &image) {
    if (!panel.update(device, targetHeight, lines, columns, false))
      return false;
    float margin = float(targetHeight) / 40;
    float left = centred ? (float(targetWidth) - float(panel.width())) / 2
                         : float(targetWidth) - float(panel.width()) - margin;
    float top = centred ? (float(targetHeight) - float(panel.height())) / 2
                        : float(targetHeight) * 0.3f;
    image = panel.at(left, top);
    return true;
  });
}

static bool progressKeyPressed() {
  bool down = GetForegroundWindow() == gameWindow &&
              (settings_overlay::originalGetAsyncKeyState(ProgressKey) & 0x8000) != 0;
  bool pressed = down && !progressKeyDown;
  progressKeyDown = down;
  return pressed;
}

// When the game closes.
static void processExit() {
  if (statsLoaded)
    saveStats();
}

// Every frame, from Present.
static void frame(IDirect3DDevice9 *device, bool drawPanels) {
  bool trackerOn = modernSettings.collectionTracker != gurumin::CollectionOff;
  bool statsOn = modernSettings.playStatistics != 0;
  if (statsRunning && !statsOn) {
    statsRunning = false;
    saveStats();
  }
  if (!supported || (!trackerOn && !statsOn)) {
    progressShown = false;
    return;
  }
  double now = nowSeconds();
  int mode = game<int>(speedrun::GameModeRva);
  std::string map = mapName();
  const int *flags = scriptFlags();
  const std::vector<gurumin::TriggerRow> &rows = triggerRows();
  if (statsOn)
    updateStats(now, mode, map, rows, flags);
  bool eventScene = game<int>(vrconst::Script) != 0;
  if (mode == PlayMode && !map.empty() && map != lastMap)
    areaEntryPending = true;
  // The area panel waits for the entry's event scene to end.
  if (areaEntryPending && !eventScene) {
    areaEntryPending = false;
    areaEnteredAt = now;
  }
  lastMode = mode;
  lastMap = map;
  if (progressKeyPressed() || settings_overlay::toggleProgress)
    progressShown = !progressShown;
  settings_overlay::toggleProgress = false;
  if (!drawPanels || mode != PlayMode || rows.empty())
    return;
  if (progressShown) {
    std::vector<PanelLine> lines;
    if (trackerOn)
      lines = trackerLines(rows, flags, map);
    if (statsOn) {
      if (!lines.empty())
        lines.push_back({});
      auto more = statsLines();
      lines.insert(lines.end(), more.begin(), more.end());
    }
    drawPanel(device, progressPanel, lines, 40, true);
    return;
  }
  bool areaPanelShown = !eventScene &&
                        (modernSettings.collectionTracker == gurumin::CollectionAlways ||
                         (modernSettings.collectionTracker == gurumin::CollectionAtAreaEntry &&
                          now - areaEnteredAt < AreaEntryShownFor));
  if (areaPanelShown)
    drawPanel(device, areaPanel, trackerLines(rows, flags, map), 32, false);
}
} // namespace collection
