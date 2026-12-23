// Speedrun timer (SpeedrunTimer, SpeedrunSplits): times a run like the
// speedrun.com Any% rules, shows it in the top right corner and keeps the best
// run's splits in speedrun\. LiveSplit's autosplitter
// (tools/livesplit/Gurumin.asl) reads the same run from liveSplitBlock.
// - Start: the name entry (game mode 10) confirms the name.
// - Split: the clear point script (map.itm #Script:1129, event 8887) sends
//   KaguTest(20040, 1887), which no other script sends; or every area change.
// - End: Pino's "great" line (voice d03_056_) in the last cutscene: its voice
//   file opens. With the game's Play Voice off the scene skips its voice
//   commands, so the line is then taken from the scene script's row
//   (3ddata\gf_3c.itm: ##3307,CS2,50,11,d03_056_) as it runs. Steam only.
#include "speedrun_rules.hpp"
#include <atomic>

namespace speedrun {
constexpr uintptr_t ValueCommandRva = 0x1ff130;   // script KaguTest(id, arg) (0x5ff130)
constexpr int ClearPointCommand = 20040;
constexpr uintptr_t NameEntryStateRva = 0x636378; // NameEntry_Update's state (0xa36378)
constexpr uintptr_t GameModeRva = 0x620814, MapNameRva = 0x527110;

// What the autosplitter reads; it finds the block by its first 16 bytes.
// state: 0 no run, 1 running, 2 finished. splits counts the splits before the
// end; runNumber grows at every start. elapsed is the timer in seconds.
struct LiveSplitBlock {
  char signature[16];
  int32_t version, state, splits, runNumber;
  double elapsed;
};
static volatile LiveSplitBlock liveSplitBlock = {
    {'G', 'u', 'r', 'u', 'm', 'i', 'n', 'L', 'i', 'v', 'e', 'S', 'p', 'l', 'i', 't'}, 1, 0, 0, 0, 0};

// The scene script's argument getter (0x733400, thiscall: row, index, text out)
// and "voices off" (0x166417c, from the sound settings).
constexpr uintptr_t SceneArgumentRva = 0x333400, VoicesOffRva = 0x126417c;
constexpr int VoiceFileArgument = 3;
constexpr size_t SceneMuted = 0x3864, SceneFrames = 0x3868, SceneRunTo = 0xe6e30;

using ValueCommandFn = int(__cdecl *)(int, int);
using SceneArgumentFn = void *(__thiscall *)(char *, int, int, char *);
static SceneArgumentFn originalSceneArgument;
static ValueCommandFn originalValueCommand;
static bool installed, hooksTried;
static gurumin::SpeedrunRun run;
static std::atomic<bool> clearPending{false}, finalPending{false};
static std::atomic<long long> finalAtTicks{0};
static int lastMode = -1, lastNameEntryState, clears;
static std::string lastMap;
static bool mapBaselineSet;
static std::vector<gurumin::SpeedrunSplit> best;
static int bestSplitsMode = -1;

static IDirect3DTexture9 *panel;
static IDirect3DDevice9 *panelDevice;
static UINT panelWidth, panelHeight;
static std::string panelText;

static double secondsFromTicks(long long ticks) { return double(ticks) / double(frequency.QuadPart); }
static long long ticksNow() {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return t.QuadPart;
}

static int __cdecl valueCommandHook(int id, int argument) {
  if (id == ClearPointCommand)
    clearPending = true;
  static int logged;
  if (diagnostics && logged < 40) {
    ++logged;
    log("Speedrun: script value command %d, %d", id, argument);
  }
  return originalValueCommand(id, argument);
}
static void fileOpened(const char *path) {
  if (gurumin::finalVoiceLine(path) && !finalPending) {
    finalAtTicks = ticksNow();
    finalPending = true;
  }
}

static void *__fastcall sceneArgumentHook(char *scene, void *, int row, int index, char *out) {
  void *result = originalSceneArgument(scene, row, index, out);
  // A skipped scene runs to its last frame at once, without voices: no end.
  if (index == VoiceFileArgument && game<int>(VoicesOffRva) != 0 && gurumin::finalVoiceLine(out) &&
      *reinterpret_cast<int *>(scene + SceneMuted) == 0 &&
      *reinterpret_cast<int *>(scene + SceneRunTo) != *reinterpret_cast<int *>(scene + SceneFrames) - 1)
    fileOpened(out);
  return result;
}
static bool hookSceneArguments() {
  if (game_build::gog())
    return false; // its address there is not known
  auto target = reinterpret_cast<unsigned char *>(gameAddress(SceneArgumentRva));
  static const unsigned char start[] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0x80, 0, 0, 0, 0x8b, 0x45, 0x08,
                                        0x81, 0xc1, 0x30, 0x0d, 0x05, 0x00};
  return !memcmp(target, start, sizeof(start)) &&
         MH_CreateHook(target, reinterpret_cast<void *>(sceneArgumentHook),
                       reinterpret_cast<void **>(&originalSceneArgument)) == MH_OK &&
         MH_EnableHook(target) == MH_OK;
}

static std::string folder() { return mod_files::gameFolderA() + "speedrun\\"; }
static std::string bestPath(int splitsMode) {
  return folder() + (splitsMode == gurumin::SpeedrunSplitsAreas ? "best areas.tsv" : "best stage clears.tsv");
}
static void writeText(const std::string &path, const std::string &text) {
  // Written beside the old file first: a full disk must not cost a best run.
  std::string temporary = path + ".new";
  FILE *file = fopen(temporary.c_str(), "wb");
  bool written = file && fwrite(text.data(), 1, text.size(), file) == text.size();
  written = file && fclose(file) == 0 && written;
  if (written && MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    return;
  log("Speedrun: cannot write %s", path.c_str());
  if (file)
    DeleteFileA(temporary.c_str());
}
// Rewritten when the mod's text changes; the folder is the mod's own.
static void writeGuide() {
  std::string path = folder() + "README.txt";
  const std::string guide =
            "Gurumin Enhanced Rendering - speedrun timer and Ghost Parin\r\n"
            "\r\n"
            "Set Timer under Speedrun in the launcher's More settings (SpeedrunTimer in\r\n"
            "GuruminModern.ini: 0 off, 1 on screen, 2 hidden for LiveSplit only).\r\n"
            "\r\n"
            "- The timer starts when you confirm Parin's name in a new game and stops at\r\n"
            "  Pino's \"great\" line before the credits (speedrun.com Any% timing, real time).\r\n"
            "- Splits: every stage clear point (default), or every area change\r\n"
            "  (SpeedrunSplits=1). Going back to the title screen abandons the run.\r\n"
            "- \"best stage clears.tsv\" / \"best areas.tsv\" hold your best finished run\r\n"
            "  (seconds and split name per line); the timer compares against it.\r\n"
            "  \"last run.tsv\" is the last finished run. Delete a best file to start over.\r\n"
            "- LiveSplit: add a Scriptable Auto Splitter with Gurumin.asl from the mod's\r\n"
            "  release (Optional installers\\tools\\livesplit). It starts, splits, ends and\r\n"
            "  resets with this timer, also when the timer is hidden.\r\n"
            "\r\n"
            "Ghost Parin (Ghost Parin under Speedrun; GhostParin: 0 off, 1 race the whole\r\n"
            "run, 2 race each area):\r\n"
            "- During a timed run Parin's moves are recorded in \"ghost recording.ghost\",\r\n"
            "  which becomes \"ghost last run.ghost\" when the run ends or is abandoned.\r\n"
            "  A finished run faster than \"ghost best run.ghost\" replaces it.\r\n"
            "- The next run shows a see-through Parin replaying the best run, or the last\r\n"
            "  run while no run has finished. Whole run: she is where you were at the same\r\n"
            "  run time, shown when she is in your area. Each area: she starts with you\r\n"
            "  each time you enter an area, from her own entry into it.\r\n"
            "- Race other players: put their .ghost file in speedrun\\ghosts and pick it\r\n"
            "  under Race against (GhostFile). Share yours by sending \"ghost best run.ghost\".\r\n"
            "  Entering an area shows how far ahead (green) or behind (red) you are.\r\n"
            "- She is drawn in what Parin wears now; parts the recorded run did not\r\n"
            "  wear (another costume, helmet or drill) are left out.\r\n"
            "- The ghost records with the timer off or hidden too. Delete the ghost\r\n"
            "  files to start over.\r\n";
  auto current = textures::readFile(std::wstring(path.begin(), path.end()));
  if (std::string(current.begin(), current.end()) != guide)
    writeText(path, guide);
}
static void loadBest(int splitsMode) {
  bestSplitsMode = splitsMode;
  std::string path = bestPath(splitsMode);
  auto bytes = textures::readFile(std::wstring(path.begin(), path.end()));
  best = gurumin::readSpeedrunSplits(std::string(bytes.begin(), bytes.end()));
}
static void publish(double now) {
  liveSplitBlock.state = run.state() == gurumin::SpeedrunRun::State::Idle      ? 0
                         : run.state() == gurumin::SpeedrunRun::State::Running ? 1
                                                                               : 2;
  size_t splits = run.splits().size();
  if (run.state() == gurumin::SpeedrunRun::State::Finished && splits)
    --splits; // the end is not a split
  liveSplitBlock.splits = int32_t(splits);
  liveSplitBlock.elapsed = run.elapsed(now);
}
static void finishRun(double at) {
  run.finish(at);
  log("Speedrun: finished in %s", gurumin::speedrunTime(run.elapsed(at)).c_str());
  CreateDirectoryA(folder().c_str(), nullptr);
  writeText(folder() + "last run.tsv", gurumin::writeSpeedrunSplits(run.splits()));
  if (gurumin::speedrunBeatsBest(run.splits(), best)) {
    best = run.splits();
    writeText(bestPath(modernSettings.speedrunSplits), gurumin::writeSpeedrunSplits(best));
    log("Speedrun: new best run saved");
  }
}

static void install() {
  if (installed || hooksTried || !supported ||
      (modernSettings.speedrunTimer == gurumin::SpeedrunTimerOff &&
       modernSettings.ghostParin == gurumin::GhostOff))
    return;
  hooksTried = true;
  void *target = reinterpret_cast<void *>(gameAddress(ValueCommandRva));
  bool clearHooked = MH_CreateHook(target, reinterpret_cast<void *>(valueCommandHook),
                                   reinterpret_cast<void **>(&originalValueCommand)) == MH_OK &&
                     MH_EnableHook(target) == MH_OK;
  bool opensWatched = mod_files::watchOpens(fileOpened);
  installed = clearHooked && opensWatched;
  CreateDirectoryA(folder().c_str(), nullptr);
  writeGuide();
  bool sceneHooked = hookSceneArguments();
  log("Speedrun timer: %s (clear point hook=%d, file opens=%d, end without voices=%d)",
      installed ? "on" : "unavailable", clearHooked, opensWatched, sceneHooked);
}

// Every frame: the start, area splits, the title reset and the events the
// hooks noted.
static void frame() {
  install();
  if (!installed)
    return;
  if (bestSplitsMode != modernSettings.speedrunSplits)
    loadBest(modernSettings.speedrunSplits);
  double now = nowSeconds();
  int mode = game<int>(GameModeRva);
  int nameEntryState = mode == gurumin::NameEntryMode ? game<int>(NameEntryStateRva) : 0;
  std::string map(reinterpret_cast<const char *>(gameAddress(MapNameRva)), 0, 15);
  map = map.c_str();
  if (gurumin::nameConfirmed(mode, lastNameEntryState, nameEntryState)) {
    run.start(now);
    clears = 0;
    mapBaselineSet = false;
    clearPending = false;
    finalPending = false;
    ++liveSplitBlock.runNumber;
    log("Speedrun: started");
  }
  if (mode == gurumin::TitleMode && lastMode != gurumin::TitleMode && run.running()) {
    run.reset();
    log("Speedrun: back on the title screen, run abandoned");
  }
  lastMode = mode;
  lastNameEntryState = nameEntryState;
  if (run.running()) {
    if (!mapBaselineSet && !map.empty()) {
      mapBaselineSet = true; // the first map after the name entry is the start
      lastMap = map;
    }
    if (map != lastMap && !map.empty()) {
      lastMap = map;
      if (modernSettings.speedrunSplits == gurumin::SpeedrunSplitsAreas)
        run.split(map, now);
    }
    if (clearPending.exchange(false)) {
      ++clears;
      if (modernSettings.speedrunSplits == gurumin::SpeedrunSplitsClears) {
        run.split("Clear " + std::to_string(clears) + " (" + map + ")", now);
        log("Speedrun: clear %d in %s at %s", clears, map.c_str(),
            gurumin::speedrunTime(run.elapsed(now)).c_str());
      }
    }
    if (finalPending.exchange(false))
      finishRun(secondsFromTicks(finalAtTicks.load()));
  }
  publish(now);
}

// The panel: the time, then the last split and its difference to the best run.
static bool renderPanel(IDirect3DDevice9 *device, UINT targetHeight, double now) {
  int bigPixels = std::max(18, int(targetHeight / 22)), smallPixels = std::max(12, int(targetHeight / 50));
  int margin = smallPixels / 2;
  UINT width = UINT(bigPixels * 5 + margin * 2), height = UINT(bigPixels + smallPixels + margin * 3);
  if (!panel || panelDevice != device || panelWidth != width || panelHeight != height) {
    if (panel)
      panel->Release();
    panel = nullptr;
    if (FAILED(device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &panel,
                                     nullptr)))
      return false;
    panelDevice = device;
    panelWidth = width;
    panelHeight = height;
    panelText.clear();
  }
  std::string time = gurumin::speedrunTime(run.elapsed(now)), splitLine, delta;
  COLORREF deltaColor = RGB(235, 235, 235);
  if (!run.splits().empty()) {
    size_t index = run.splits().size() - 1;
    splitLine = run.splits()[index].name;
    double bestTime;
    if (gurumin::speedrunBestAt(best, index, bestTime)) {
      double difference = run.splits()[index].time - bestTime;
      delta = gurumin::speedrunDelta(difference);
      deltaColor = difference <= 0 ? RGB(110, 220, 120) : RGB(240, 110, 100);
    }
  }
  bool finished = run.state() == gurumin::SpeedrunRun::State::Finished;
  std::string text = time + "|" + splitLine + "|" + delta + (finished ? "|f" : "");
  if (text == panelText)
    return true;
  HFONT big = CreateFontA(-bigPixels, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
  HFONT small = CreateFontA(-smallPixels, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
  bool ok = big && small && paintOverlayTexture(panel, width, height, 0xc0, [&](HDC dc) {
    RECT all{0, 0, LONG(width), LONG(height)};
    HBRUSH brush = CreateSolidBrush(RGB(16, 18, 26));
    FillRect(dc, &all, brush);
    DeleteObject(brush);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, big);
    RECT timeRect{margin, margin, LONG(width) - margin, margin + bigPixels};
    SetTextColor(dc, finished ? RGB(255, 214, 120) : RGB(245, 245, 245));
    DrawTextA(dc, time.c_str(), -1, &timeRect, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, small);
    RECT lineRect{margin, margin * 2 + bigPixels, LONG(width) - margin, LONG(height) - margin};
    SetTextColor(dc, RGB(170, 176, 190));
    DrawTextA(dc, splitLine.c_str(), -1, &lineRect,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(dc, deltaColor);
    DrawTextA(dc, delta.c_str(), -1, &lineRect, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, oldFont);
  });
  if (big)
    DeleteObject(big);
  if (small)
    DeleteObject(small);
  if (ok)
    panelText = text;
  return ok;
}
static void beforePresent(IDirect3DDevice9 *device, bool drawPanel) {
  frame();
  if (!installed || !drawPanel || modernSettings.speedrunTimer != gurumin::SpeedrunTimerShown)
    return;
  double now = nowSeconds();
  drawProgressImage(device, [&](UINT targetWidth, UINT targetHeight, OverlayImage &image) {
    if (!renderPanel(device, targetHeight, now))
      return false;
    float margin = float(targetHeight) / 40;
    image = {panel, panelWidth, panelHeight, float(targetWidth) - float(panelWidth) - margin, margin};
    return true;
  });
}
} // namespace speedrun
