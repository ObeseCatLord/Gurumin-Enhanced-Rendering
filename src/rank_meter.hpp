// Live rank meter (RankMeter): during a dungeon's time run, a panel on the
// left shows the rank the result card would give now and each part of it
// (rank_meter_rules.hpp).
// - The run's values are script flags: the game clears flags 1000-1199 when a
//   run begins (Script_SystemCommand 40001). Enemies are bits of 1000-1023,
//   set as they fall. Chests and jars reach their flags (1036-1047, 1060-1083)
//   only when the room is left (command 40002), so the current room's bits are
//   worked out here the same way, without writing them.
// - The thresholds are record 90 of the map's record table (the dungeon's REG
//   lines in map.itm).
#include "rank_meter_rules.hpp"

namespace rank_meter {
constexpr uintptr_t MapRecordsRva = 0x527210;   // g_mapRecords[], 0x100 bytes each
constexpr uintptr_t CharKindsRva = 0x635bc8;    // kind byte of each character slot
constexpr uintptr_t CharModelsRva = mutators::PlayerActorRva; // AnimModel per character slot, 0x249c bytes
constexpr uintptr_t GimmicksRva = 0x11b9688;    // 64 gimmicks of 0xfc bytes
constexpr uintptr_t MaxHealthRva = 0xb381e8;    // Parin's maximum health
constexpr int ThresholdRecord = 90, RecordSize = 0x100;
constexpr int EnemyBitsFlag = 1000, EnemyTotalFlag = 1024, ChestBitsFlag = 1036, ChestTotalFlag = 1048,
              JarBitsFlag = 1060, JarTotalFlag = 1084;
constexpr int RunMapFlag = 1094, RoomFlag = 1096, GameOversFlag = 1097, ClockStartFlag = 1098,
              DamageFlag = 1099, ClockOffsetFlag = 1100, AttacksFlag = 1103, OtherAttacksFlag = 1104,
              HitsFlag = 1105, ClockStoppedFlag = 436;
constexpr int RoomSlotFirst = 0x5c, RoomSlotCount = 0x20, ChestKind = 0x0f, JarKind = 0xb0;
constexpr size_t ModelSize = 0x249c, ModelRootOffset = 0x22ec, ModelStateOffset = 0x280, NodeNameOffset = 0x40;
constexpr size_t GimmickSize = 0xfc, GimmickOwnerOffset = 0xf0;
constexpr int GimmickCount = 64;

static TextPanel panel;
// GURUMIN_RANK_METER_DEMO (testing aid): show the meter outside runs, with
// Meter Corridor's thresholds where the map has none.
static const bool demo = getenv("GURUMIN_RANK_METER_DEMO") != nullptr;
static int shownSeconds;

static const int *flags() { return reinterpret_cast<const int *>(gameAddress(collection::ScriptFlagsRva)); }

// The game's flag read: negative numbers test that the flag is clear.
static int scriptFlag(int number) {
  if (number < 0)
    return -number < 4000 ? flags()[-number] == 0 : 1;
  if (number >= 4000)
    return 0;
  return number == 0 ? 1 : flags()[number];
}

static uintptr_t modelAddress(int slot) { return gameAddress(CharModelsRva) + uintptr_t(slot) * ModelSize; }

// Command 40002's chest bits for the room: gimmicks owned by an "o_002"
// chest whose flag is set.
static int liveChestBits() {
  const auto *kinds = reinterpret_cast<const uint8_t *>(gameAddress(CharKindsRva));
  int bits = 0;
  for (int i = 0; i < RoomSlotCount; ++i) {
    int slot = RoomSlotFirst + i;
    if (kinds[slot] != ChestKind)
      continue;
    uintptr_t model = modelAddress(slot);
    for (int g = 0; g < GimmickCount; ++g) {
      uintptr_t gimmick = gameAddress(GimmicksRva) + uintptr_t(g) * GimmickSize;
      if (*reinterpret_cast<const uintptr_t *>(gimmick + GimmickOwnerOffset) != model)
        continue;
      auto root = *reinterpret_cast<const uintptr_t *>(model + ModelRootOffset);
      if (!root || _stricmp(reinterpret_cast<const char *>(root + NodeNameOffset), "o_002") != 0)
        continue;
      int state = scriptFlag(*reinterpret_cast<const int *>(gimmick));
      if (state < 0 || state == 1)
        bits |= 1 << i;
    }
  }
  return bits;
}

// Command 40002's jar bits for the room, 31 per word.
static void liveJarBits(int &low, int &high) {
  const auto *kinds = reinterpret_cast<const uint8_t *>(gameAddress(CharKindsRva));
  for (int i = 0; i < RoomSlotCount; ++i) {
    int slot = RoomSlotFirst + i;
    if (kinds[slot] != JarKind)
      continue;
    int state = *reinterpret_cast<const int *>(modelAddress(slot) + ModelStateOffset);
    if (state != 0 && state != 1)
      continue;
    if (i < 31)
      low |= 1 << i;
    else
      high |= 1 << (i - 31);
  }
}

static int runSeconds() {
  const int *f = flags();
  if (f[ClockStoppedFlag] == 0)
    shownSeconds = std::max(0, int((GetTickCount() + DWORD(f[ClockOffsetFlag]) - DWORD(f[ClockStartFlag])) / 1000));
  return shownSeconds;
}

static gurumin::RankRun readRun() {
  const int *f = flags();
  gurumin::RankRun run;
  run.enemies = std::min(gurumin::countFlagBits(f + EnemyBitsFlag, 24), f[EnemyTotalFlag]);
  int room = f[RoomFlag];
  int chests[12], jars[24];
  std::copy(f + ChestBitsFlag, f + ChestBitsFlag + 12, chests);
  std::copy(f + JarBitsFlag, f + JarBitsFlag + 24, jars);
  if (room >= 0 && room < 12) {
    chests[room] |= liveChestBits();
    liveJarBits(jars[room * 2], jars[room * 2 + 1]);
  }
  run.found = std::min(gurumin::countFlagBits(chests, 12), f[ChestTotalFlag]) +
              std::min(gurumin::countFlagBits(jars, 24), f[JarTotalFlag]);
  run.gameOvers = f[GameOversFlag];
  run.seconds = runSeconds();
  run.damage = f[DamageFlag];
  run.maxHealth = game<int>(MaxHealthRva);
  run.attacks = f[AttacksFlag];
  run.otherAttacks = f[OtherAttacksFlag];
  run.hits = f[HitsFlag];
  return run;
}

static gurumin::RankThresholds thresholds() {
  return *reinterpret_cast<const gurumin::RankThresholds *>(gameAddress(MapRecordsRva) +
                                                            uintptr_t(ThresholdRecord) * RecordSize);
}

// A run of this map is on when the run began here and the map has thresholds.
static bool runActive(const gurumin::RankThresholds &goal) {
  const int *f = flags();
  return goal.time > 0 && f[ClockStartFlag] != 0 && f[RunMapFlag] == game<int>(collection::CurrentMapRva);
}

static std::vector<PanelLine> meterLines(const gurumin::RankRun &run, const gurumin::RankThresholds &goal) {
  gurumin::RankResult r = gurumin::rankFor(run, goal);
  auto mark = [](bool met) { return met ? PanelAhead : RGB(235, 235, 235); };
  std::vector<PanelLine> lines;
  lines.push_back({"Rank now", gurumin::rankLetters(r.points), PanelGrey,
                   r.points >= gurumin::RankS ? PanelGold : RGB(235, 235, 235)});
  lines.push_back({"Enemies", std::to_string(run.enemies) + " / " + std::to_string(r.enemyGoal), PanelGrey,
                   mark(r.enemies)});
  lines.push_back({"Chests and jars", std::to_string(run.found) + " / " + std::to_string(r.foundGoal), PanelGrey,
                   mark(r.found)});
  lines.push_back({"Game overs", std::to_string(run.gameOvers) + " / " + std::to_string(goal.gameOvers),
                   PanelGrey, run.gameOvers ? PanelBehind : PanelAhead});
  if (!r.everything) {
    int left = goal.enemies + goal.chests + goal.jars - run.enemies - run.found;
    lines.push_back({"Find everything", std::to_string(left) + " more", PanelGrey, RGB(235, 235, 235)});
  }
  lines.push_back({"Time", gurumin::rankClock(run.seconds) + " / " + gurumin::rankGoalTime(goal.time), PanelGrey,
                   r.time ? PanelAhead : PanelBehind});
  lines.push_back({"Damage", std::to_string(run.damage) + " / " + std::to_string(r.damageLimit), PanelGrey,
                   r.damage ? PanelAhead : PanelBehind});
  lines.push_back({"Accuracy", std::to_string(r.accuracyScore) + " / " + std::to_string(goal.accuracy), PanelGrey,
                   mark(r.accuracy)});
  return lines;
}

static void drawMeter(IDirect3DDevice9 *device, const std::vector<PanelLine> &lines) {
  drawProgressImage(device, [&](UINT targetWidth, UINT targetHeight, OverlayImage &image) {
    (void)targetWidth;
    if (!panel.update(device, targetHeight, lines, 28, false))
      return false;
    float margin = float(targetHeight) / 40;
    image = panel.at(margin, float(targetHeight) * 0.22f);
    return true;
  });
}

// Every frame, from Present.
static void frame(IDirect3DDevice9 *device, bool drawPanels) {
  if (!supported || modernSettings.rankMeter == gurumin::RankMeterOff || !drawPanels)
    return;
  if (game<int>(speedrun::GameModeRva) != collection::PlayMode || game<int>(vrconst::Script) != 0)
    return;
  gurumin::RankThresholds goal = thresholds();
  if (demo && goal.time <= 0)
    goal = {30, 1, 50, 0, 0, 600, 5, 900};
  if (!runActive(goal) && !demo)
    return;
  gurumin::RankRun run = readRun();
  static int logged;
  if (logged++ == 0)
    log("Rank meter: run in map %d, goal %d enemies, %d+%d found, %d game overs, time %d, accuracy %d",
        flags()[RunMapFlag], goal.enemies, goal.chests, goal.jars, goal.gameOvers, goal.time, goal.accuracy);
  drawMeter(device, meterLines(run, goal));
}
} // namespace rank_meter
