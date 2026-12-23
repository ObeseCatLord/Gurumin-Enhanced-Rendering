// Ghost Parin (GhostParin): during a timed run (speedrun.hpp) Parin's drawn
// pose is recorded about 30 times a second; in the next run a see-through
// Parin replays the best finished run, or the last run when none has finished.
// - Recording: every model node of hers drawn in the scene (shader draw
//   0x380150) gives its world matrix, and a skinned node its bone palette
//   (vertex constants from register 11).
// - Playback: after each of her nodes is drawn, the same node is drawn again
//   with the ghost's matrices, blended with a constant tint and no depth
//   writes. A node the ghost does not have is not drawn.
// - Whole run: the ghost at the same run time, shown while it is in the same
//   area. Each area: the ghost restarts with Parin at each area entry, from its
//   own entry into that area (the same visit number). Hidden in event scenes.
// Files in speedrun\: "ghost recording.ghost" while running, then
// "ghost last run.ghost"; a finished run faster than "ghost best run.ghost"
// replaces it. GhostFile picks another player's ghost in speedrun\ghosts.
// Race: entering an area shows the difference to the ghost for a moment.
#include "ghost_rules.hpp"
#include "text_panel.hpp"
#include <deque>

namespace ghost {
using gurumin::GhostMatrix;
using gurumin::GhostNode;
using gurumin::GhostSample;

// Windows' built-in LZNT1 compression (ntdll), also present in Wine.
using CompressionWorkSpaceFn = LONG(WINAPI *)(USHORT, PULONG, PULONG);
using CompressBufferFn = LONG(WINAPI *)(USHORT, PUCHAR, ULONG, PUCHAR, ULONG, ULONG, PULONG, PVOID);
using DecompressBufferFn = LONG(WINAPI *)(USHORT, PUCHAR, ULONG, PUCHAR, ULONG, PULONG);
constexpr USHORT Lznt1 = 2;

static std::vector<uint8_t> compress(const std::vector<uint8_t> &raw) {
  static auto ntdll = GetModuleHandleA("ntdll.dll");
  static auto workSpaceSize =
      reinterpret_cast<CompressionWorkSpaceFn>(GetProcAddress(ntdll, "RtlGetCompressionWorkSpaceSize"));
  static auto compressBuffer =
      reinterpret_cast<CompressBufferFn>(GetProcAddress(ntdll, "RtlCompressBuffer"));
  static std::vector<uint8_t> workSpace;
  if (!workSpaceSize || !compressBuffer || raw.empty())
    return {};
  if (workSpace.empty()) {
    ULONG bufferSize = 0, fragmentSize = 0;
    if (workSpaceSize(Lznt1, &bufferSize, &fragmentSize) != 0)
      return {};
    workSpace.resize(bufferSize);
  }
  std::vector<uint8_t> out(raw.size() + raw.size() / 8 + 4096);
  ULONG size = 0;
  if (compressBuffer(Lznt1, const_cast<PUCHAR>(raw.data()), ULONG(raw.size()), out.data(),
                     ULONG(out.size()), 4096, &size, workSpace.data()) != 0)
    return {};
  out.resize(size);
  return out;
}
static bool decompress(const uint8_t *stored, size_t storedSize, size_t rawSize,
                       std::vector<uint8_t> &raw) {
  static auto decompressBuffer = reinterpret_cast<DecompressBufferFn>(
      GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlDecompressBuffer"));
  if (!decompressBuffer)
    return false;
  raw.resize(rawSize);
  ULONG size = 0;
  if (decompressBuffer(Lznt1, raw.data(), ULONG(rawSize), const_cast<PUCHAR>(stored),
                       ULONG(storedSize), &size) != 0)
    return false;
  raw.resize(size);
  return true;
}

static std::string folder() { return speedrun::folder(); }
static std::string recordingPath() { return folder() + "ghost recording.ghost"; }
static std::string lastRunPath() { return folder() + "ghost last run.ghost"; }
static std::string bestRunPath() { return folder() + "ghost best run.ghost"; }
static std::string othersFolder() { return folder() + "ghosts\\"; }
static bool fileExists(const std::string &path) {
  return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}
static bool outOfMemory; // the last loadRecording failed for lack of memory
static bool loadRecording(const std::string &path, gurumin::GhostRecording &recording) {
  outOfMemory = false;
  try {
    auto bytes = textures::readFile(std::wstring(path.begin(), path.end()));
    return !bytes.empty() && recording.load(std::move(bytes), decompress);
  } catch (const std::bad_alloc &) {
    outOfMemory = true;
    log("Ghost: not enough memory for %s", path.c_str());
    return false;
  }
}

// Testing aid: GURUMIN_GHOST_DELAY=<seconds> replays Parin from that long ago,
// from memory, without a run or files.
static double debugDelay() {
  static double delay = [] {
    char text[32]{};
    return GetEnvironmentVariableA("GURUMIN_GHOST_DELAY", text, sizeof(text)) ? atof(text) : 0.0;
  }();
  return delay;
}

// --- The nodes drawn this frame
static unsigned nodesFrame = ~0u;
static std::vector<GhostNode> frameNodes;
static gurumin::GhostDrawKeys drawKeys;
static const char *paletteOwner;
static std::vector<GhostMatrix> palette;

// --- Recording
static FILE *recordingFile;
static bool recordingFailed; // a write failed (disk full): the file has a gap
static std::vector<GhostSample> block;
static std::string lastWrittenMap;
static double nextSampleTime;
static std::deque<GhostSample> recentSamples; // the testing aid's memory

// --- Playback
static gurumin::GhostRecording playback;
static bool havePlayback;
static unsigned poseFrame = ~0u;
static bool havePose;
static GhostSample pose;
static std::vector<std::pair<std::string, int>> areaVisits;
static std::string currentMap;
static double areaEnteredAt, ghostAreaEnteredAt = -1;
static int lastRunNumber, lastRunState;
static std::string playbackName; // what the race is against, for the panel
static std::string lastAreaMap;
static int lastAreaVisit;
static double raceDifference, raceShownAt = -100;
static bool raceDifferenceKnown;
static TextPanel racePanel;
constexpr double RaceShownFor = 5;
static bool installedLogged;

// --- Drawing
static bool drawing, paletteUploaded;
static unsigned ghostDraws, ghostPrimitives, ghostPalettes;
static const GhostNode *drawingNode;
static std::vector<float> hiddenPalette;

static bool enabled() {
  return supported &&
         (modernSettings.ghostParin != gurumin::GhostOff || debugDelay() > 0);
}
// Parin's nodes: in her model tree, or hanging from it, or skinned to her
// bones. Names alone are not enough: some townspeople are built from her
// model (char02...). A face mesh is matched by name and by sitting on her.
static bool hangsFromParin(const char *node) {
  for (unsigned depth = 0; node && depth < 64; ++depth, node = vrNodeParent(node))
    if (vrPlayerNode(node))
      return true;
  return false;
}
static bool skinnedToParin(const char *node) {
  auto body = skinBodies.find(node);
  return body != skinBodies.end() && body->second.frame == frames &&
         !body->second.boneOwners.empty() && hangsFromParin(body->second.boneOwners.front());
}
static bool parinFaceMesh(const char *node) {
  float horizontal, height;
  return (vrPlayerHeadName(node) || vrPlayerMeshName(node)) &&
         vrNodeFromPlayer(node, horizontal, height) && horizontal < 45 && height > -10 &&
         height < 150;
}
static bool isParinNode(const char *node) {
  return hangsFromParin(node) || skinnedToParin(node) || parinFaceMesh(node);
}
static bool recording() { return recordingFile || debugDelay() > 0; }
static bool playing() {
  return debugDelay() > 0 || (havePlayback && speedrun::liveSplitBlock.state == 1);
}

static void beginFrameNodes() {
  if (nodesFrame == frames)
    return;
  nodesFrame = frames;
  frameNodes.clear();
  drawKeys.reset();
  paletteOwner = nullptr;
}

static double runTime() {
  return debugDelay() > 0 ? nowSeconds() : speedrun::run.elapsed(nowSeconds());
}
static std::string mapName() {
  std::string map(reinterpret_cast<const char *>(gameAddress(speedrun::MapNameRva)), 0, 15);
  return map.c_str();
}

static bool ensurePose() {
  if (poseFrame == frames)
    return havePose;
  poseFrame = frames;
  havePose = false;
  double now = runTime();
  if (debugDelay() > 0) {
    double time = now - debugDelay();
    for (size_t i = 1; i < recentSamples.size() && !havePose; ++i)
      if (recentSamples[i].time >= time && recentSamples[i - 1].time <= time) {
        pose = gurumin::ghostPoseBetween(recentSamples[i - 1], recentSamples[i], time);
        havePose = true;
      }
  } else {
    double time = gurumin::ghostPlaybackTime(modernSettings.ghostParin, now, areaEnteredAt,
                                             ghostAreaEnteredAt);
    havePose = time >= 0 && playback.poseAt(time, pose);
  }
  // Not in event scenes, where both Parins would act out the same script.
  havePose = havePose && pose.map == currentMap && game<int>(vrconst::Script) == 0;
  return havePose;
}

// A scene draw of a model node finished. Records Parin's nodes and says
// whether to draw the node again as the ghost, with `ghostWorld`.
static bool nodeDrawn(const char *node, unsigned mode, const float *world, float *ghostWorld) {
  if (drawing || !enabled() || !node || (vrSession && (!vrPass || vrCurrentRegion() < 0)))
    return false;
  static std::vector<const char *> rejected;
  if (diagnostics && !isParinNode(node) && (vrPlayerMeshName(node) || vrPlayerHeadName(node)) &&
      rejected.size() < 16 && std::find(rejected.begin(), rejected.end(), node) == rejected.end()) {
    rejected.push_back(node);
    float horizontal = 0, height = 0;
    vrNodeFromPlayer(node, horizontal, height);
    log("Ghost: not Parin's: %.40s at %.0f,%.0f", node, horizontal, height);
  }
  if (!isParinNode(node))
    return false;
  beginFrameNodes();
  uint32_t key = drawKeys.next(node, mode, vrSession && vrCurrentRegion() == 1);
  static std::vector<uint32_t> named;
  if (diagnostics && named.size() < 64 &&
      std::find(named.begin(), named.end(), key) == named.end()) {
    named.push_back(key);
    float horizontal = 0, height = 0;
    vrNodeFromPlayer(node, horizontal, height);
    log("Ghost: node %08x name=%.40s mode=%u tree=%d skinned=%d face=%d at %.0f,%.0f", key, node,
        mode, hangsFromParin(node), skinnedToParin(node), parinFaceMesh(node), horizontal, height);
  }
  if ((!vrSession || vrCurrentRegion() == 0) && recording() && frameNodes.size() < gurumin::GhostMaxNodes) {
    GhostNode entry;
    entry.key = key;
    entry.world = gurumin::packWorldMatrix(world);
    if (paletteOwner == node)
      entry.palette = palette;
    frameNodes.push_back(std::move(entry));
  }
  if (!playing() || !ensurePose())
    return false;
  drawingNode = pose.find(key);
  if (!drawingNode)
    return false;
  gurumin::unpackWorldMatrix(drawingNode->world, ghostWorld);
  drawing = true;
  ++ghostDraws;
  return true;
}
static void nodeRedrawn() {
  drawing = paletteUploaded = false;
  drawingNode = nullptr;
}

// The bone palette a skinned node uploads (register count = bones * 3).
static void notePalette(const char *node, const float *data, unsigned registers) {
  if (drawing || !enabled() || registers % 3 ||
      registers / 3 > gurumin::GhostMaxBones)
    return;
  beginFrameNodes();
  paletteOwner = node;
  palette.resize(registers / 3);
  memcpy(palette.data(), data, registers * 4 * sizeof(float));
}
// While the ghost draws: its palette, or a collapsed one (nothing visible)
// when the bone count differs.
static const float *paletteForDraw(unsigned registers) {
  if (!drawing || !drawingNode)
    return nullptr;
  paletteUploaded = true;
  ++ghostPalettes;
  if (drawingNode->palette.size() * 3 == registers)
    return drawingNode->palette.front().m;
  hiddenPalette.assign(size_t(registers) * 4, 0.f);
  return hiddenPalette.data();
}

// See-through, tinted, and no depth writes so the scene behind still draws.
constexpr D3DRENDERSTATETYPE BlendStates[] = {
    D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,    D3DRS_DESTBLEND,
    D3DRS_BLENDOP,          D3DRS_ZWRITEENABLE, D3DRS_BLENDFACTOR,
    D3DRS_SEPARATEALPHABLENDENABLE};
constexpr D3DCOLOR GhostTint = D3DCOLOR_ARGB(0xff, 0x80, 0xa0, 0xe0);
static DWORD savedStates[std::size(BlendStates)];
static void drawStates(IDirect3DDevice9 *device, bool begin) {
  if (begin)
    ++ghostPrimitives;
  if (begin) {
    for (size_t i = 0; i < std::size(BlendStates); ++i)
      device->GetRenderState(BlendStates[i], &savedStates[i]);
    const DWORD ghostStates[] = {TRUE,  D3DBLEND_BLENDFACTOR, D3DBLEND_INVBLENDFACTOR,
                                 D3DBLENDOP_ADD, FALSE, GhostTint, FALSE};
    for (size_t i = 0; i < std::size(BlendStates); ++i)
      device->SetRenderState(BlendStates[i], ghostStates[i]);
  } else {
    for (size_t i = 0; i < std::size(BlendStates); ++i)
      device->SetRenderState(BlendStates[i], savedStates[i]);
  }
}

// --- Run bookkeeping (each frame, after the speedrun timer's frame)
static void writeBlock() {
  if (block.empty())
    return;
  auto bytes = gurumin::encodeGhostBlock(block, lastWrittenMap, compress);
  block.clear();
  if (recordingFile && !recordingFailed &&
      (fwrite(bytes.data(), 1, bytes.size(), recordingFile) != bytes.size() ||
       fflush(recordingFile) != 0)) {
    recordingFailed = true;
    log("Ghost: cannot write the recording (disk full?); this run is not kept");
  }
}
static void finishRecording(bool finished) {
  if (!recordingFile)
    return;
  writeBlock();
  recordingFailed = fclose(recordingFile) != 0 || recordingFailed;
  recordingFile = nullptr;
  if (recordingFailed) { // the last and best runs stay as they are
    DeleteFileA(recordingPath().c_str());
    return;
  }
  MoveFileExA(recordingPath().c_str(), lastRunPath().c_str(), MOVEFILE_REPLACE_EXISTING);
  log("Ghost: run recorded (%s)", finished ? "finished" : "not finished");
  if (!finished)
    return;
  gurumin::GhostRecording latest, best;
  bool haveLatest = loadRecording(lastRunPath(), latest);
  bool haveBest = loadRecording(bestRunPath(), best);
  if (!haveBest && outOfMemory)
    return; // unknown, so the best run stays
  if (haveLatest && (!haveBest || latest.endTime() < best.endTime())) {
    // Copied beside the old best run first, so a failed copy never costs it.
    std::string copy = bestRunPath() + ".new";
    if (CopyFileA(lastRunPath().c_str(), copy.c_str(), FALSE) &&
        MoveFileExA(copy.c_str(), bestRunPath().c_str(), MOVEFILE_REPLACE_EXISTING))
      log("Ghost: new best run kept (%.1f s)", latest.endTime());
    else {
      log("Ghost: cannot save the best run (error %lu)", (unsigned long)GetLastError());
      DeleteFileA(copy.c_str());
    }
  }
}
static void startRecording() {
  CreateDirectoryA(folder().c_str(), nullptr);
  if (fileExists(recordingPath())) // left by a run the game closed during
    MoveFileExA(recordingPath().c_str(), lastRunPath().c_str(), MOVEFILE_REPLACE_EXISTING);
  havePlayback = false;
  const char *other = modernSettings.ghostFile;
  if (gurumin::validGhostFileName(other)) {
    havePlayback = loadRecording(othersFolder() + other, playback);
    playbackName = std::string(other, strlen(other) - 6);
    if (!havePlayback)
      log("Ghost: cannot read ghosts\\%s; racing your own runs", other);
  }
  if (!havePlayback && loadRecording(bestRunPath(), playback)) {
    havePlayback = true;
    playbackName = "best run";
  }
  if (!havePlayback && loadRecording(lastRunPath(), playback)) {
    havePlayback = true;
    playbackName = "last run";
  }
  log("Ghost: run started, racing %s", havePlayback ? playbackName.c_str() : "nothing yet");
  recordingFile = fopen(recordingPath().c_str(), "wb");
  recordingFailed = false;
  if (recordingFile) {
    auto header = gurumin::ghostFileHeader();
    recordingFailed = fwrite(header.data(), 1, header.size(), recordingFile) != header.size();
  }
  block.clear();
  lastWrittenMap.clear();
  nextSampleTime = 0;
  areaVisits.clear();
  currentMap.clear();
  lastAreaMap.clear();
  ghostAreaEnteredAt = -1;
  raceShownAt = -100;
}
static void enterArea(const std::string &map, double now) {
  currentMap = map;
  auto found = std::find_if(areaVisits.begin(), areaVisits.end(),
                            [&](auto &entry) { return entry.first == map; });
  if (found == areaVisits.end())
    found = areaVisits.insert(areaVisits.end(), {map, 0});
  ++found->second;
  double ghostEnteredHere = havePlayback ? playback.areaVisitTime(map, found->second) : -1;
  if (havePlayback && !lastAreaMap.empty()) {
    double timeInLastArea = now - areaEnteredAt;
    double ghostTimeInLastArea = playback.areaVisitDuration(lastAreaMap, lastAreaVisit);
    raceDifferenceKnown =
        gurumin::ghostRaceDifference(modernSettings.ghostParin, now, ghostEnteredHere, timeInLastArea,
                                     ghostTimeInLastArea, raceDifference);
    raceShownAt = now;
  }
  lastAreaMap = map;
  lastAreaVisit = found->second;
  areaEnteredAt = now;
  ghostAreaEnteredAt = ghostEnteredHere;
}

// For a moment after each area entry: the difference to the ghost, top right
// (under the speedrun timer when it is shown).
static void drawRacePanel(IDirect3DDevice9 *device, double now) {
  if (now - raceShownAt > RaceShownFor || now < raceShownAt)
    return;
  std::vector<PanelLine> lines(1);
  lines[0].left = modernSettings.ghostParin == gurumin::GhostEachArea ? "Last area vs " + playbackName
                                                                      : "Vs " + playbackName;
  lines[0].leftColor = PanelGrey;
  if (raceDifferenceKnown) {
    lines[0].right = gurumin::speedrunDelta(raceDifference);
    lines[0].rightColor = raceDifference <= 0 ? PanelAhead : PanelBehind;
  } else {
    lines[0].right = "ghost not here";
  }
  drawProgressImage(device, [&](UINT targetWidth, UINT targetHeight, OverlayImage &image) {
    if (!racePanel.update(device, targetHeight, lines, 30, false))
      return false;
    float margin = float(targetHeight) / 40, top = margin;
    if (modernSettings.speedrunTimer == gurumin::SpeedrunTimerShown && speedrun::panel)
      top += float(speedrun::panelHeight) + margin / 3;
    image = racePanel.at(float(targetWidth) - float(racePanel.width()) - margin, top);
    return true;
  });
}
// Runs at Present, which has already counted the frame its nodes belong to.
static void takeSample(double now) {
  if (nodesFrame + 1 != frames || frameNodes.empty() || now < nextSampleTime)
    return;
  nextSampleTime = now + gurumin::GhostSampleInterval * 0.9;
  GhostSample sample;
  sample.time = now;
  sample.map = currentMap;
  sample.nodes = frameNodes;
  if (debugDelay() > 0) {
    recentSamples.push_back(std::move(sample));
    while (recentSamples.size() > 2 && recentSamples.front().time < now - debugDelay() - 1)
      recentSamples.pop_front();
    return;
  }
  block.push_back(std::move(sample));
  if (block.size() >= gurumin::GhostSamplesPerBlock)
    writeBlock();
}

static void frame(IDirect3DDevice9 *device, bool drawPanels) {
  if (!enabled()) {
    finishRecording(false);
    // Switched on in the middle of a run, the ghost waits for the next one: a
    // recording without the run's start would look like a very fast run.
    havePlayback = false;
    lastRunNumber = speedrun::liveSplitBlock.runNumber;
    lastRunState = speedrun::liveSplitBlock.state;
    return;
  }
  if (!installedLogged) {
    installedLogged = true;
    log("Ghost Parin: %s", debugDelay() > 0 ? "testing delay" : "on");
  }
  std::string map = mapName();
  static unsigned reports;
  if (diagnostics && frames % 120 == 0 && reports < 40) {
    ++reports;
    size_t skinned = 0, bones = 0;
    for (auto &node : frameNodes)
      if (!node.palette.empty())
        ++skinned, bones += node.palette.size();
    auto feet = vrGameVector(vrconst::PlayerPosition);
    log("Ghost: frame nodes=%zu skinned=%zu bones=%zu ghost draws=%u primitives=%u palettes=%u pose=%d map=%s feet=%.1f,%.1f,%.1f",
        frameNodes.size(), skinned, bones, ghostDraws, ghostPrimitives, ghostPalettes, havePose, map.c_str(), feet.x, feet.y, feet.z);
    static bool nodesLogged;
    for (size_t i = 0; i < frameNodes.size() && !nodesLogged; ++i) {
      auto &n = frameNodes[i];
      log("Ghost:  node %08x world t=%.1f,%.1f,%.1f bones=%zu bone0 t=%.1f,%.1f,%.1f", n.key,
          n.world.m[3], n.world.m[7], n.world.m[11], n.palette.size(),
          n.palette.empty() ? 0.f : n.palette[0].m[3], n.palette.empty() ? 0.f : n.palette[0].m[7],
          n.palette.empty() ? 0.f : n.palette[0].m[11]);
    }
    nodesLogged = nodesLogged || !frameNodes.empty();
    ghostDraws = ghostPrimitives = ghostPalettes = 0;
  }
  if (debugDelay() > 0) {
    if (map != currentMap) { // the testing aid shows the race panel too
      currentMap = map;
      playbackName = "testing delay";
      raceDifference = -debugDelay();
      raceDifferenceKnown = true;
      raceShownAt = runTime();
    }
    takeSample(runTime());
    if (drawPanels)
      drawRacePanel(device, runTime());
    return;
  }
  int runNumber = speedrun::liveSplitBlock.runNumber, state = speedrun::liveSplitBlock.state;
  if (runNumber != lastRunNumber && state == 1) {
    finishRecording(false);
    startRecording();
  }
  if (state != 1 && lastRunState == 1)
    finishRecording(state == 2);
  lastRunNumber = runNumber;
  lastRunState = state;
  if (state != 1)
    return;
  double now = runTime();
  if (!map.empty() && map != currentMap)
    enterArea(map, now);
  if (recordingFile)
    takeSample(now);
  if (drawPanels)
    drawRacePanel(device, now);
}
} // namespace ghost
