// OpenXR VR mode, game side. Included by display.cpp after camera.hpp.
// The x64 host (GuruminVR\gurumin_vr_host.exe) owns OpenXR; this side renders
// both eyes in one scene traversal into a side-by-side pass target, captures
// the HUD separately and exchanges images, poses and controller state with
// the host through vr_ipc.hpp. All offsets are RVAs of the verified build.
#include "actor_update.hpp"
#include "vr_ipc.hpp"
#include "vr_math.hpp"
#include <cstdlib>
#include <cwchar>
#include <tlhelp32.h>

namespace vrconst {
constexpr uintptr_t MainVP = 0x9a7900, AltVP = 0x9a9c00, NativeView = 0x9a9b00;
constexpr uintptr_t MainProjection = 0x9ac940, AltProjection = 0x975d18;
constexpr uintptr_t PlayerPosition = 0x108a348; // actor[0] world translation
// actor[0] + 0x22f0: root node of Parin's model. Nodes link to their parent at
// +0x74c; each node is culled (radius +0xb0, world +0x24c) before it draws.
constexpr uintptr_t PlayerModel = 0x108a2e0;
constexpr uintptr_t ModelParent = 0x74c;
// actor[0] + 0x2480: target yaw; +0x247c eases 25% per tick toward it (0x3400ea).
// Native "face a point" helpers (0x339110, 0x3391a0, 0x272616) set it to
// atan2(-d.x, -d.y) for a facing direction d on the ground plane.
constexpr uintptr_t PlayerYaw = 0x108a46c, PlayerTargetYaw = 0x108a470;
constexpr uintptr_t PlayerActor = 0x1087ff0; // actor[0], stride 0x249c
constexpr uintptr_t Script = 0x126441c; // Nonzero while an event script runs.
constexpr uintptr_t CameraEye = 0x1cf17a0, CameraTarget = 0x198f690;
// Per-frame copies made after the view build (0x1a9a1c); map draws read them.
constexpr uintptr_t FrameEye = 0x1dffed8, FrameTarget = 0x1e00ee8;
constexpr uintptr_t SceneShrinkX = 0x1de8d58, SceneShrinkY = 0x1de8d5c;
// config.ini [KEYCONFIG] PAD04, the pad input bound to ATTACK: 9..20 are
// Button 1 (A) .. Button 12 (RT) in the launcher's list (0 none, 1-8 stick
// directions, 21+ other axes).
constexpr uintptr_t PadAttack = 0x1df37dc;
constexpr uintptr_t PadGuard = 0x1df3804; // PAD01, GUARD (dodges while moving).
// Top-level game mode (0x20c92a picks its setup): 1 field, 10 title, 15 the
// world map (the island over the clouds, 0x231890: moya*/kumo* models).
constexpr uintptr_t GameMode = 0x620814;
constexpr int WorldMapMode = 15;
constexpr uintptr_t UseGamepad = 0x1df37c8;
constexpr uintptr_t Tick = 0x1de47f4, Scene = 0xf32c78, MapName = 0x527110;
constexpr uintptr_t MenuOpen = 0x515ec4, Device = 0x1da3540;
} // namespace vrconst

struct VrConfig {
  gurumin::vr::RigConfig rig;
  int maxEye = 3072;
  bool singlePass = true, drawAllZones = true, zeroCopy = true;
  bool desktopMirror = false; // Also present to the desktop window.
  float hudDistance = 1.4f, hudWidth = 1.5f, hudDrop = 7;
  // Eye render near plane in game units (the native camera uses 20), and a
  // 24-bit depth buffer to keep precision with it.
  float nearPlane = 5;
  bool depth24 = true;
  // First-person gameplay: the bottom-left HUD (map, money) rides on a palm,
  // 0 off, 1 left hand, 2 right hand; the Menu button is left out.
  int palmHud = 1;
  float palmWidth = .32f;
  // HUD markers over the current target drawn in the eyes at the target.
  bool worldMarkers = true;
  float screenDistance = 2.2f, screenWidth = 2.4f;
  // First person: scripted scenes keep the third-person framing unless set;
  // Parin's own model is hidden from the eyes unless cleared.
  bool firstPersonCutscenes = false;
  // First person: 0 shows Parin, 1 hides her head (and face, head accessories),
  // 2 hides all of her but the drill.
  int firstPersonHide = 2;
  // First person: the right stick snap-turns; Parin faces where you look while
  // standing (TurnParin) and while walking, so sideways input strafes (Strafe).
  bool firstPersonSnapTurn = true, firstPersonTurnParin = true, firstPersonStrafe = true;
  // First person: pulling the stick back, or holding GUARD while moving, lets
  // Parin face the walk so she walks away or dodges that way.
  bool firstPersonDodge = true;
  // First person: metres the head may stray from Parin's body before the
  // room is pushed back (0: no limit).
  float firstPersonLeash = .2f;
  // The world map is shown on the flat screen: in the world, the view glided
  // over the island with the map cursor.
  bool flatWorldMap = true;
  // LB (left grip, and the left bumper on the Steam Frame) presses the game's
  // ATTACK button instead of LB, which only turns the flat camera.
  bool leftBumperAttack = true;
  float firstPersonTurnSpeed = 120; // Smooth turning, degrees per second.
};
static VrConfig vrConfig;
static gurumin::vr::Channel vrChannel;
static gurumin::vr::PixelStore vrPixels;
static HANDLE vrHostProcess;
static std::wstring vrHostDirectory, vrHostExecutable, vrHostCommand;
static ULONGLONG vrHostLaunchTick;
static unsigned vrHostLaunches;
static unsigned vrEyeWidth, vrEyeHeight, vrHudWidth, vrHudHeight;
static ULONGLONG vrStartTick, vrHostSeenTick;

struct VrImages {
  IDirect3DTexture9 *texture[2][gurumin::vr::ImageCount]{};
  IDirect3DSurface9 *surface[2][gurumin::vr::ImageCount]{};
  IDirect3DQuery9 *fence[2]{};
  IDirect3DQuery9 *flush = nullptr; // Submits work when Present is skipped.
  IDirect3DSurface9 *readbackEye = nullptr, *readbackHud = nullptr;
  IDirect3DTexture9 *overlay = nullptr; // Full-size HUD capture target.
  IDirect3DSurface9 *overlaySurface = nullptr;
  // Same size as the overlay: one world popup at a time (vrPopupBegin).
  IDirect3DTexture9 *popup = nullptr;
  IDirect3DSurface9 *popupSurface = nullptr;
  uint32_t generation = 0;
  bool shared = false, ready = false;
  bool pending[2]{};
  uint64_t pendingSequence[2]{};
};
static VrImages vrImages;
static uint32_t vrGenerations;

// Per-frame state.
static int vrFrameSlot = -1, vrOrphanSlot = -1;
static gurumin::vr::Request vrFrameRequest, vrLastRequest;
static bool vrHaveRequest, vrPassRan;
static unsigned vrPassFrame = ~0u, vrRigFrame = ~0u;
static IDirect3DSurface9 *vrSceneSurface, *vrSavedTarget;
static float vrLastEye[2][16], vrLastEyeAlt[2][16];
// Game frame timing in VR: time waiting for the headset vs whole frame.
static double vrWaitSeconds, vrFrameSeconds, vrLastPresentTime;
static unsigned vrTimedFrames;
static unsigned vrStatPasses, vrStatBlits, vrStatRedirects, vrStatWorld, vrStatScreen,
    vrStatRootCalls;
static bool vrLastEyesValid;

// Rig and input.
static gurumin::vr::Rig vrRig;
static gurumin::vr::AnchorFilter vrAnchor;
static gurumin::vr::Pose vrLastHead;
static bool vrHeadValid, vrRecenterRequested, vrChord, vrThumbsWereDown;
static float vrPadRight[2];
static double vrLastRigTime;
static int vrRigScene = -1;
static char vrRigMap[64];
static gurumin::vr::Vec3 vrPlayerPrevious, vrPlayerCurrent;
static unsigned vrPlayerTick = ~0u;
static double vrPlayerStamp;
static ULONGLONG vrLastInputTick;
static gurumin::FramePacer vrFallbackPacer;
// First person is active this frame (gameplay, or scripted scenes if chosen).
static bool vrFirstPersonActive, vrEyeHeightDirty;
static double vrEyeHeightChanged;
static double vrMoveTime; // Last tick the game read a left-stick move.
static bool vrMoveBack;   // That move pointed backward.
static bool vrGuardHeld;  // The pad button bound to GUARD is down.
static gurumin::vr::HeadLeash vrLeash;
static bool vrLeashPlace = true; // Next update: a new arrival, start at her.
static float vrLeashYaw;         // Rig yaw of the leash's last update.
static bool vrLeashYawValid;
static bool vrFlatScene() {
  return supported && vrConfig.flatWorldMap &&
         game<int>(vrconst::GameMode) == vrconst::WorldMapMode;
}

static float vrIniFloat(const char *key, float fallback, float low, float high) {
  char text[64];
  GetPrivateProfileStringA("GuruminModern", key, "", text, sizeof(text), modernIni);
  if (!text[0])
    return fallback;
  char *end = nullptr;
  float value = std::strtof(text, &end);
  // Installers up to 1.23.0 could write the resolution into VRPalmWidth (0.32
  // became 1920.32) and VRDioramaHeight: such a value was never chosen.
  if (std::abs(value) >= 480 && high < 100)
    return fallback;
  return end != text && std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
static void loadVrConfig() {
  vrConfig = {};
  if (!modernIniPath())
    return;
  auto readInt = [](const char *key, int fallback) {
    return int(GetPrivateProfileIntA("GuruminModern", key, fallback, modernIni));
  };
  auto &r = vrConfig.rig;
  r.unitsPerMeter = vrIniFloat("VRUnitsPerMeter", 100, 1, 10000);
  r.dioramaScale = vrIniFloat("VRDioramaScale", 12, 1, 200);
  r.lifeDistance = vrIniFloat("VRLifeDistance", 2.2f, 0, 20);
  r.lifeHeight = vrIniFloat("VRLifeHeight", 1.5f, -5, 20);
  r.dioramaDistance = vrIniFloat("VRDioramaDistance", .45f, 0, 5);
  r.dioramaHeight = vrIniFloat("VRDioramaHeight", .25f, -2, 5);
  r.snapTurn = readInt("VRSnapTurn", 0) != 0;
  r.diorama = modernSettings.vrScale == gurumin::VrScaleDiorama;
  r.firstPerson = modernSettings.vrScale == gurumin::VrScaleFirstPerson;
  r.eyeHeight = vrIniFloat("VRFirstPersonHeight", 80, 10, 400);
  vrConfig.firstPersonCutscenes = readInt("VRFirstPersonCutscenes", 0) != 0;
  vrConfig.firstPersonHide = std::clamp(readInt("VRFirstPersonHideParin", 2), 0, 2);
  vrConfig.firstPersonSnapTurn = modernSettings.vrSnapTurn; // VRFirstPersonSnapTurn
  vrConfig.firstPersonTurnParin = readInt("VRFirstPersonTurnParin", 1) != 0;
  vrConfig.firstPersonStrafe = readInt("VRFirstPersonStrafe", 1) != 0;
  vrConfig.firstPersonDodge = readInt("VRFirstPersonDodge", 1) != 0;
  vrConfig.firstPersonLeash = vrIniFloat("VRFirstPersonLeash", .2f, 0, 2);
  vrConfig.flatWorldMap = readInt("VRFlatWorldMap", 1) != 0;
  vrConfig.leftBumperAttack = readInt("VRLeftBumperAttack", 1) != 0;
  vrConfig.firstPersonTurnSpeed = float(modernSettings.vrTurnSpeed); // VRSmoothTurnSpeed
  r.invertX = modernSettings.invertX;
  r.invertY = modernSettings.invertY;
  constexpr float radians = gurumin::vr::Pi / 180;
  r.yawSpeed = modernSettings.cameraYawSpeed * radians;
  r.elevationSpeed = modernSettings.cameraPitchSpeed * radians * .66f;
  vrConfig.maxEye = std::clamp(readInt("VRMaxEyeSize", 3072), 512, 3840);
  vrConfig.singlePass = readInt("VRSinglePass", 1) != 0;
  vrConfig.drawAllZones = readInt("VRDrawAllZones", 1) != 0;
  vrConfig.zeroCopy = readInt("VRZeroCopy", 1) != 0;
  vrConfig.nearPlane = vrIniFloat("VRNearPlane", 5, 1, 20);
  vrConfig.depth24 = readInt("VRDepth24", 1) != 0;
  vrConfig.palmHud = modernSettings.vrPalmHud; // VRPalmHud
  vrConfig.palmWidth = vrIniFloat("VRPalmWidth", .32f, .05f, .6f);
  vrConfig.worldMarkers = readInt("VRWorldMarkers", 1) != 0;
  vrConfig.desktopMirror = readInt("VRDesktopMirror", 0) != 0;
  vrConfig.hudDistance = vrIniFloat("VRHudDistance", 1.4f, .3f, 10);
  vrConfig.hudDrop = vrIniFloat("VRHudDrop", 7, -45, 45);
  vrConfig.hudWidth = vrIniFloat("VRHudWidth", 1.5f, .1f, 10);
  vrConfig.screenDistance = vrIniFloat("VRScreenDistance", 2.2f, .3f, 20);
  vrConfig.screenWidth = vrIniFloat("VRScreenWidth", 2.4f, .1f, 20);
}

static bool vrDepth24() { return vrConfig.depth24; }

static bool vrHostConnected() {
  return vrChannel.shared && vrChannel.shared->hostPid && !vrChannel.shared->shutdown;
}

static bool vrLaunchHost() {
  std::vector<wchar_t> arguments(vrHostCommand.begin(), vrHostCommand.end());
  arguments.push_back(0);
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  // A null environment keeps Steam/Proton's prefix and runtime variables.
  if (!CreateProcessW(vrHostExecutable.c_str(), arguments.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, vrHostDirectory.c_str(), &startup,
                      &process))
    return false;
  CloseHandle(process.hThread);
  if (vrHostProcess)
    CloseHandle(vrHostProcess);
  vrHostProcess = process.hProcess;
  vrHostLaunchTick = GetTickCount64();
  ++vrHostLaunches;
  return true;
}
// Native Windows: whether SteamVR's server runs. Proton cannot see it.
static bool vrSteamVrRunning() {
  HANDLE processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (processes == INVALID_HANDLE_VALUE)
    return false;
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  bool found = false;
  for (BOOL more = Process32FirstW(processes, &entry); more && !found;
       more = Process32NextW(processes, &entry))
    found = !_wcsicmp(entry.szExeFile, L"vrserver.exe");
  CloseHandle(processes);
  return found;
}
// After the runtime ended the VR session: starting a host at once would start
// SteamVR again. Wait until the player closed SteamVR and started it anew.
static bool vrEndedByRuntime() {
  static HANDLE checked;
  static bool ended, sawItClosed;
  static ULONGLONG nextLook;
  if (checked != vrHostProcess) {
    checked = vrHostProcess;
    DWORD code = 0;
    ended = GetExitCodeProcess(vrHostProcess, &code) && code == gurumin::vr::HostEndedByRuntime;
    sawItClosed = false;
    if (ended)
      log("VR ended by the runtime; the game goes on flat. Restart the game (on Windows, or "
          "SteamVR) to return to VR");
  }
  if (!ended)
    return false;
  if (runningUnderWine() || GetTickCount64() < nextLook)
    return true;
  nextLook = GetTickCount64() + 3000;
  bool running = vrSteamVrRunning();
  sawItClosed = sawItClosed || !running;
  return !(sawItClosed && running);
}
// A runtime started after the game (or a host that stopped) gets a new host.
static void vrSuperviseHost() {
  if (!vrHostProcess || WaitForSingleObject(vrHostProcess, 0) != WAIT_OBJECT_0)
    return;
  // A host that died without signing off still counts as connected.
  if (vrChannel.shared && vrChannel.shared->hostPid) {
    gurumin::vr::Lock lock(vrChannel, 5);
    if (lock)
      vrChannel.shared->hostPid = vrChannel.shared->hostReady = 0;
  }
  if (vrEndedByRuntime() || GetTickCount64() - vrHostLaunchTick < 10000 || vrHostLaunches > 360)
    return;
  {
    gurumin::vr::Lock lock(vrChannel, 20);
    if (!lock)
      return;
    auto &s = *vrChannel.shared;
    s.hostPid = s.hostReady = s.error = s.shutdown = 0;
    s.images.opened = 0;
    for (auto &slot : s.slot)
      if (slot.state != gurumin::vr::SlotState::Rendering)
        slot = {};
  }
  vrImages.pending[0] = vrImages.pending[1] = false;
  vrHostSeenTick = 0;
  if (vrLaunchHost() && vrHostLaunches <= 3)
    log("VR host restarted (attempt %u)", vrHostLaunches);
}

// The runtime's eye size for this and the next start; false until it is known.
static bool vrSaveRecommendedSize() {
  static bool saved;
  if (saved)
    return true;
  auto &s = *vrChannel.shared;
  if (!s.hostReady || !s.recommendedWidth || !s.recommendedHeight)
    return false;
  saved = true;
  char text[24];
  snprintf(text, sizeof(text), "%u", s.recommendedWidth);
  WritePrivateProfileStringA("GuruminModern", "VREyeWidth", text, modernIni);
  snprintf(text, sizeof(text), "%u", s.recommendedHeight);
  WritePrivateProfileStringA("GuruminModern", "VREyeHeight", text, modernIni);
  if (vrEyeWidth) { // the pass was sized before the runtime answered
    auto size = gurumin::vr::fitEye({s.recommendedWidth, s.recommendedHeight},
                                    unsigned(vrConfig.maxEye), {s.maxEyeWidth, s.maxEyeHeight});
    if (size.width != vrEyeWidth || size.height != vrEyeHeight)
      log("VR runtime recommends eye=%ux%u; this start renders %ux%u, the next one uses it",
          size.width, size.height, vrEyeWidth, vrEyeHeight);
  }
  return true;
}
// Starts the channel and the host before the D3D device exists so the eye
// size can follow the runtime's recommendation.
static void vrStart() {
  static bool started;
  if (started || launcherWindow)
    return;
  started = true;
  vrSession = supported && gurumin::vrRequested(modernSettings.vrEnabled, GetCommandLineA());
  if (!vrSession)
    return;
  loadVrConfig();
  wchar_t token[64];
  swprintf(token, 64, L"%lu-%llu", (unsigned long)GetCurrentProcessId(),
           (unsigned long long)GetTickCount64());
  if (!vrChannel.open(token, true)) {
    log("VR channel creation failed; VR disabled");
    vrSession = false;
    return;
  }
  wchar_t path[MAX_PATH];
  DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
  wchar_t *slash = length && length < MAX_PATH ? wcsrchr(path, L'\\') : nullptr;
  if (!slash || size_t(slash - path) + 40 >= MAX_PATH) {
    vrSession = false;
    return;
  }
  slash[1] = 0;
  std::wstring directory = std::wstring(path) + L"GuruminVR\\";
  std::wstring executable = directory + L"gurumin_vr_host.exe";
  if (GetFileAttributesW(executable.c_str()) == INVALID_FILE_ATTRIBUTES) {
    log("VR host GuruminVR\\gurumin_vr_host.exe missing; VR disabled");
    vrSession = false;
    vrChannel.close();
    return;
  }
  vrHostDirectory = directory;
  vrHostExecutable = executable;
  vrHostCommand = L"\"" + executable + L"\" --channel " + token;
  if (!vrLaunchHost()) {
    log("VR host launch failed error=%lu; VR disabled", (unsigned long)GetLastError());
    vrSession = false;
    vrChannel.close();
    return;
  }
  vrStartTick = GetTickCount64();
  // Wait briefly for the runtime's recommended size; SteamVR may need longer,
  // in which case the cached size is used and the host connects later.
  unsigned recommendedWidth = 0, recommendedHeight = 0;
  gurumin::vr::EyeSize runtime{unsigned(vrConfig.maxEye), unsigned(vrConfig.maxEye)};
  for (int i = 0; i < 300; ++i) {
    auto &s = *vrChannel.shared;
    if (s.hostReady && s.recommendedWidth && s.recommendedHeight) {
      recommendedWidth = s.recommendedWidth;
      recommendedHeight = s.recommendedHeight;
      runtime = {s.maxEyeWidth, s.maxEyeHeight};
      break;
    }
    if (s.error || WaitForSingleObject(vrHostProcess, 0) == WAIT_OBJECT_0)
      break;
    Sleep(20);
  }
  unsigned width = 0, height = 0;
  if (recommendedWidth && recommendedHeight) {
    width = recommendedWidth;
    height = recommendedHeight;
    vrSaveRecommendedSize();
  } else {
    unsigned cachedWidth = GetPrivateProfileIntA("GuruminModern", "VREyeWidth", 0, modernIni);
    unsigned cachedHeight = GetPrivateProfileIntA("GuruminModern", "VREyeHeight", 0, modernIni);
    width = cachedWidth ? cachedWidth : 2048;
    height = cachedHeight ? cachedHeight : 2048;
    log("VR runtime size not yet available; using %ux%u", width, height);
  }
  auto size = gurumin::vr::fitEye({width, height}, vrConfig.maxEye, runtime);
  vrEyeWidth = size.width;
  vrEyeHeight = size.height;
  // The side-by-side pass is the game's output; the HUD keeps its 4:3 canvas.
  modernSettings.resolution = {int(vrEyeWidth * 2), int(vrEyeHeight)};
  unsigned canvas = std::min(vrEyeWidth * 2, vrEyeHeight * 4 / 3);
  vrHudWidth = std::min(canvas, 1600u) & ~1u;
  vrHudHeight = (vrHudWidth * 3 / 4) & ~1u;
  log("VR session eye=%ux%u pass=%ux%u hud=%ux%u scale=%s singlePass=%d recommended=%ux%u",
      vrEyeWidth, vrEyeHeight, vrEyeWidth * 2, vrEyeHeight, vrHudWidth, vrHudHeight,
      vrConfig.rig.firstPerson ? "first-person" : vrConfig.rig.diorama ? "diorama" : "life",
      vrConfig.singlePass,
      recommendedWidth, recommendedHeight);
}

static void vrReleaseImages() {
  auto release = [](auto *&p) {
    if (p)
      p->Release();
    p = nullptr;
  };
  for (auto &row : vrImages.surface)
    for (auto &s : row)
      release(s);
  for (auto &row : vrImages.texture)
    for (auto &t : row)
      release(t);
  for (auto &f : vrImages.fence)
    release(f);
  release(vrImages.flush);
  release(vrImages.readbackEye);
  release(vrImages.readbackHud);
  release(vrImages.overlaySurface);
  release(vrImages.overlay);
  release(vrImages.popupSurface);
  release(vrImages.popup);
  release(vrSceneSurface);
  release(vrSavedTarget);
  vrImages.ready = vrImages.shared = false;
  vrImages.pending[0] = vrImages.pending[1] = false;
}
// The shared image handles the host should have open. When the lock is busy
// vrPublishGameState writes them on a later frame.
static gurumin::vr::SharedImages vrWantedImages;
static bool vrImagesUnwritten;
static void vrWriteImagesLocked() {
  vrChannel.shared->images = vrWantedImages;
  vrImagesUnwritten = false;
}
static void vrDeviceLost() {
  if (!vrSession)
    return;
  vrWantedImages = {};
  vrImagesUnwritten = true;
  if (vrChannel.shared) {
    gurumin::vr::Lock lock(vrChannel, 50);
    if (lock) {
      vrWriteImagesLocked();
      vrChannel.shared->game.rendering = 0;
      if (vrFrameSlot >= 0 &&
          vrChannel.shared->slot[vrFrameSlot].state == gurumin::vr::SlotState::Rendering)
        vrChannel.shared->slot[vrFrameSlot].state = gurumin::vr::SlotState::Empty;
    } else if (vrFrameSlot >= 0)
      vrOrphanSlot = vrFrameSlot; // given back by vrPublishGameState
  }
  vrFrameSlot = -1;
  vrPassRan = vrHudRedirected = false;
  vrReleaseImages();
}

static void vrInstallHooks();
static void vrDeviceCreated(IDirect3DDevice9 *d) {
  if (!vrSession || !d)
    return;
  vrInstallHooks();
  vrReleaseImages();
  using namespace gurumin::vr;
  if (outputWidth != vrEyeWidth * 2 || outputHeight != vrEyeHeight) {
    log("VR disabled: device output %ux%u differs from pass %ux%u", outputWidth,
        outputHeight, vrEyeWidth * 2, vrEyeHeight);
    return;
  }
  uint32_t handles[2][ImageCount]{};
  auto create = [&](bool share) {
    for (unsigned slot = 0; slot < 2; ++slot)
      for (unsigned i = 0; i < ImageCount; ++i) {
        UINT w = i == HudImage ? vrHudWidth : vrEyeWidth;
        UINT h = i == HudImage ? vrHudHeight : vrEyeHeight;
        HANDLE handle = nullptr;
        if (FAILED(d->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                    D3DPOOL_DEFAULT, &vrImages.texture[slot][i],
                                    share ? &handle : nullptr)) ||
            (share && (!handle || handle == INVALID_HANDLE_VALUE)) ||
            FAILED(vrImages.texture[slot][i]->GetSurfaceLevel(0, &vrImages.surface[slot][i])))
          return false;
        handles[slot][i] = uint32_t(uintptr_t(handle));
      }
    return true;
  };
  vrImages.shared = vrConfig.zeroCopy && create(true);
  if (!vrImages.shared) {
    vrReleaseImages();
    if (!create(false)) {
      log("VR eye image allocation failed; VR disabled");
      vrReleaseImages();
      return;
    }
  }
  bool ok = true;
  for (auto &fence : vrImages.fence)
    ok = ok && SUCCEEDED(d->CreateQuery(D3DQUERYTYPE_EVENT, &fence));
  ok = ok && SUCCEEDED(d->CreateTexture(outputWidth, outputHeight, 1, D3DUSAGE_RENDERTARGET,
                                        D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                        &vrImages.overlay, nullptr)) &&
       SUCCEEDED(vrImages.overlay->GetSurfaceLevel(0, &vrImages.overlaySurface));
  if (!ok) {
    log("VR overlay allocation failed; VR disabled");
    vrReleaseImages();
    return;
  }
  // Optional: without it world popups stay on the HUD panel.
  if (FAILED(d->CreateTexture(outputWidth, outputHeight, 1, D3DUSAGE_RENDERTARGET,
                              D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &vrImages.popup, nullptr)) ||
      FAILED(vrImages.popup->GetSurfaceLevel(0, &vrImages.popupSurface))) {
    log("VR popup layer allocation failed; popups stay on the HUD panel");
    if (vrImages.popup)
      vrImages.popup->Release();
    vrImages.popup = nullptr;
  }
  vrImages.generation = ++vrGenerations;
  vrImages.ready = true;
  vrWantedImages = {};
  if (vrImages.shared) {
    vrWantedImages.generation = vrImages.generation;
    vrWantedImages.width = vrEyeWidth;
    vrWantedImages.height = vrEyeHeight;
    vrWantedImages.hudWidth = vrHudWidth;
    vrWantedImages.hudHeight = vrHudHeight;
    std::memcpy(vrWantedImages.handle, handles, sizeof(handles));
  }
  vrImagesUnwritten = true;
  if (vrChannel.shared) {
    gurumin::vr::Lock lock(vrChannel, 100);
    if (lock)
      vrWriteImagesLocked();
  }
  log("VR images generation=%u shared=%d eye=%ux%u hud=%ux%u", vrImages.generation,
      vrImages.shared, vrEyeWidth, vrEyeHeight, vrHudWidth, vrHudHeight);
}

static void vrPollFences() {
  for (unsigned slot = 0; slot < 2; ++slot) {
    if (!vrImages.pending[slot] || !vrImages.fence[slot])
      continue;
    BOOL done = FALSE;
    HRESULT result = vrImages.fence[slot]->GetData(&done, sizeof(done), 0);
    if (result == S_FALSE)
      continue;
    gurumin::vr::Lock lock(vrChannel, 5);
    if (!lock)
      continue;
    vrImages.pending[slot] = false;
    auto &target = vrChannel.shared->slot[slot];
    if (result == S_OK && target.state == gurumin::vr::SlotState::Ready &&
        target.request.sequence == vrImages.pendingSequence[slot])
      target.gpuReady = 1;
  }
}

static bool vrClaim() {
  using namespace gurumin::vr;
  if (!vrImages.ready || !vrHostConnected())
    return false;
  Lock lock(vrChannel, 2);
  if (!lock)
    return false;
  ULONGLONG now = GetTickCount64();
  for (int i = 0; i < 2; ++i) {
    auto &slot = vrChannel.shared->slot[i];
    const auto &r = slot.request;
    if (slot.state == SlotState::Requested && !slot.cancelled &&
        // Visible but unfocused (dashboard open) still renders; input waits.
        r.width == vrEyeWidth && r.height == vrEyeHeight &&
        r.input.headValid && now >= r.input.tickMs && now - r.input.tickMs < 200) {
      slot.state = SlotState::Rendering;
      vrFrameRequest = r;
      vrLastRequest = r;
      vrHaveRequest = true;
      vrFrameSlot = i;
      return true;
    }
  }
  return false;
}

static bool vrSceneMatrix(const float *m) {
  return m && (m == reinterpret_cast<const float *>(gameAddress(vrconst::MainVP)) ||
               m == reinterpret_cast<const float *>(gameAddress(vrconst::AltVP)) ||
               !memcmp(m, reinterpret_cast<void *>(gameAddress(vrconst::MainVP)), 64) ||
               !memcmp(m, reinterpret_cast<void *>(gameAddress(vrconst::AltVP)), 64));
}
static bool vrAlternateMatrix(const float *m) {
  auto main = reinterpret_cast<const void *>(gameAddress(vrconst::MainVP));
  auto alt = reinterpret_cast<const void *>(gameAddress(vrconst::AltVP));
  return m && !memcmp(m, alt, 64) && memcmp(m, main, 64);
}
static const float *vrRegionMatrix(int region, const float *nativeMatrix) {
  if (region < 0 || region >= vrRegionCount)
    return nativeMatrix;
  return vrAlternateMatrix(nativeMatrix) ? vrRegions[region].vpAlt : vrRegions[region].vp;
}

template <class F> static unsigned vrEachRegion(F draw) {
  auto d = game<IDirect3DDevice9 *>(vrconst::Device);
  if (!d || !setViewport || !vrRegionCount)
    return draw();
  D3DVIEWPORT9 native = actualViewport;
  DWORD scissorEnabled = FALSE;
  RECT scissor{};
  d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled);
  d->GetScissorRect(&scissor);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
  unsigned result = 0;
  for (int region = 0; region < vrRegionCount; ++region) {
    const auto &v = vrRegions[region].viewport;
    vrRegion = region;
    setViewport(d, &v);
    RECT rect{LONG(v.X), LONG(v.Y), LONG(v.X + v.Width), LONG(v.Y + v.Height)};
    d->SetScissorRect(&rect);
    result = draw();
  }
  vrRegion = -1;
  setViewport(d, &native);
  d->SetScissorRect(&scissor);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled);
  return result;
}

static gurumin::vr::Vec3 vrGameVector(uintptr_t rva) {
  auto p = reinterpret_cast<const float *>(gameAddress(rva));
  return {p[0], p[1], p[2]};
}
static void vrOrientFromNativeCamera() {
  auto eye = vrGameVector(vrconst::CameraEye), target = vrGameVector(vrconst::CameraTarget);
  vrRig.setYawFromForward(target.x - eye.x, target.y - eye.y);
}
static gurumin::vr::Vec3 vrPlayerPosition() {
  using gurumin::vr::Vec3;
  Vec3 position = vrGameVector(vrconst::PlayerPosition);
  unsigned tick = game<unsigned>(vrconst::Tick);
  double now = nowSeconds();
  if (tick != vrPlayerTick) {
    bool consecutive = tick - vrPlayerTick <= 2;
    vrPlayerPrevious = consecutive ? vrPlayerCurrent : position;
    vrPlayerCurrent = position;
    vrPlayerTick = tick;
    vrPlayerStamp = now;
  }
  float alpha = std::clamp(float((now - vrPlayerStamp) * 30.), 0.f, 1.f);
  return vrPlayerPrevious + (vrPlayerCurrent - vrPlayerPrevious) * alpha;
}

// First person: a deliberate right-stick push up/down (not while turning)
// raises or lowers Parin's eye height; saved shortly after the last change.
static bool vrEyeHeightPush(float x, float y) { return std::abs(y) > .6f && std::abs(x) < .35f; }
static void vrAdjustEyeHeight(float x, float y, float dt) {
  if (vrEyeHeightPush(x, y) && dt > 0 && dt <= .1f) {
    float lift = vrConfig.rig.invertY ? -y : y;
    vrConfig.rig.eyeHeight = std::clamp(vrConfig.rig.eyeHeight + lift * 40 * dt, 10.f, 400.f);
    vrEyeHeightDirty = true;
    vrEyeHeightChanged = nowSeconds();
  }
  if (vrEyeHeightDirty && nowSeconds() - vrEyeHeightChanged > 1.5) {
    vrEyeHeightDirty = false;
    char text[24];
    snprintf(text, sizeof(text), "%.0f", vrConfig.rig.eyeHeight);
    if (modernIniPath())
      WritePrivateProfileStringA("GuruminModern", "VRFirstPersonHeight", text, modernIni);
    log("VR first-person eye height saved=%s", text);
  }
}

// Gameplay for first person: the gameplay HUD is drawn and no event script
// runs (the HUD callbacks also draw cutscene bars). Changes must persist a
// moment so a single transition frame does not swap the view.
static bool vrGameplayView(double now) {
  static bool state = true;
  static double since;
  bool hud = hudSeen && frames - lastHudFrame <= 10;
  bool raw = hud && game<int>(vrconst::Script) == 0;
  if (raw == state)
    since = now;
  else if (now - since > (raw ? .25 : .5)) {
    state = raw;
    since = now;
  }
  return state;
}

// First person: Parin faces where you look, through the game's own target
// yaw (her update eases her toward it). Walking moves her along the stick
// direction, so while walking this turns sideways input into a strafe.
// Applied at the start of her update (vrBeforeActorUpdate), after the movement
// code has aimed the target yaw along the walk.
static bool vrFaceGameplay; // First person gameplay this frame.
// Gameplay HUD split onto the head panel and a palm (first person, no menu).
// The palm part of the HUD canvas (u0, v0, u1, v1): map and money counters.
constexpr float vrPalmRect[4] = {0, 380.f / 480, 335.f / 640, 1};
static gurumin::vr::Request vrRegionRequest; // The request the eye regions came from.
// Last time a HUD quad other than the palm's own crossed into its corners
// (a shop or dialog box): the split waits until they are gone.
static double vrForeignHudTime = -10;
static void vrNoteHudQuad(float x0, float y0, float x1, float y1) {
  // Full-screen fades and backdrops cover everything without being cut.
  if (x1 - x0 > 600 && y1 - y0 > 440)
    return;
  constexpr float slack = 4;
  const float corners[2][4] = {{vrPalmRect[0] * 640, vrPalmRect[1] * 480, vrPalmRect[2] * 640, 480},
                               {590, vrPalmRect[1] * 480, 640, 480}};
  for (auto &r : corners) {
    bool overlaps = x1 > r[0] && x0 < r[2] && y1 > r[1] && y0 < r[3];
    bool inside = x0 >= r[0] - slack && x1 <= r[2] + slack && y0 >= r[1] - slack &&
                  y1 <= r[3] + slack;
    if (overlaps && !inside) {
      vrForeignHudTime = nowSeconds();
      return;
    }
  }
}
// Without a tracked controller in that hand (a gamepad, a sleeping controller)
// there is no palm to look at: the map and money stay on the panel.
static bool vrHudSplit() {
  static double tracked = -10;
  if (vrLastRequest.input.palmTracked)
    tracked = nowSeconds();
  return vrFaceGameplay && vrConfig.palmHud > 0 && !game<int>(vrconst::MenuOpen) &&
         nowSeconds() - tracked < 1 && nowSeconds() - vrForeignHudTime > .4;
}
static void vrFacePlayerToGaze(double now) {
  bool moving = now - vrMoveTime < .2;
  // Walking back, or GUARD held while walking (a dodge), keeps the native aim
  // along the walk. A dodge starts at once along it: her yaw, otherwise
  // eased 25% per tick, jumps to that aim when the dodge begins.
  static bool dodging;
  bool wasDodging = dodging;
  dodging = moving && vrGuardHeld && vrConfig.firstPersonDodge;
  if (dodging && !wasDodging)
    game<float>(vrconst::PlayerYaw) = game<float>(vrconst::PlayerTargetYaw);
  if (dodging || (moving && vrMoveBack && vrConfig.firstPersonDodge))
    return;
  if (!(moving ? vrConfig.firstPersonStrafe : vrConfig.firstPersonTurnParin) || !vrHeadValid ||
      game<int>(vrconst::MenuOpen))
    return;
  float gx, gy;
  if (vrRig.gaze(vrLastHead, gx, gy))
    game<float>(vrconst::PlayerTargetYaw) = std::atan2(-gx, -gy);
}
// Before the actor update (actor_update.hpp), which eases the displayed yaw
// +0x247c toward the target +0x2480 and builds the actor's matrix.
static void vrBeforeActorUpdate(char *actor) {
  if (vrSession && vrFaceGameplay &&
      actor == reinterpret_cast<char *>(gameAddress(vrconst::PlayerActor)))
    vrFacePlayerToGaze(nowSeconds());
}

// Once per frame: recenter, stick steering and anchor following.
// The rig is not updated while the game shows flat (the world map, the
// manual): drop what it last asked of Parin. `newPlace`: whatever follows is
// a new arrival (even the area just left), so the view faces the way the
// game's camera looks then and starts at her.
static void vrRigSuspend(bool newPlace) {
  vrFaceGameplay = false;
  if (newPlace) {
    vrRigScene = -1;
    vrLeashPlace = true;
  }
}
static void vrUpdateRig(const gurumin::vr::Input &input) {
  using namespace gurumin::vr;
  if (vrRigFrame == frames)
    return;
  vrRigFrame = frames;
  double now = nowSeconds();
  float dt = vrLastRigTime ? float(now - vrLastRigTime) : 0.f;
  vrLastRigTime = now;
  vrRig.config = vrConfig.rig;
  bool scripted = !fixedGameplayOrbit();
  // First person during gameplay. Scripted scenes may move the camera far from
  // Parin, so they keep the third-person framing unless VRFirstPersonCutscenes.
  bool gameplay = vrGameplayView(now) && !vrFlatScene();
  bool firstPerson = vrConfig.rig.firstPerson && (gameplay || vrConfig.firstPersonCutscenes);
  vrRig.config.firstPerson = firstPerson;
  // First person has no camera to steer: the right stick only turns you.
  if (firstPerson) {
    vrRig.config.snapTurn = vrConfig.firstPersonSnapTurn;
    vrRig.config.yawSpeed = vrConfig.firstPersonTurnSpeed * gurumin::vr::Pi / 180;
  }
  if (firstPerson != vrFirstPersonActive) {
    vrFirstPersonActive = firstPerson;
    vrRig.resetFraming();
    vrAnchor.reset();
    vrLeashPlace = true;
    // The leash lets you walk far from the recentred point: the scene's
    // framing (or her eyes, back from it) starts where you stand now.
    if (vrConfig.firstPersonLeash > 0 && vrHeadValid) {
      vrRig.recenterPosition.x = vrLastHead.p.x;
      vrRig.recenterPosition.z = vrLastHead.p.z;
    }
    log("VR first person %s", firstPerson ? "active" : "paused for a scripted scene");
  }
  if (input.headValid) {
    vrLastHead = input.head;
    vrHeadValid = true;
  }
  int scene = game<int>(vrconst::Scene);
  char map[64]{};
  const char *nativeMap = reinterpret_cast<const char *>(gameAddress(vrconst::MapName));
  for (unsigned i = 0; i < sizeof(map) - 1 && nativeMap[i]; ++i)
    map[i] = nativeMap[i];
  if (scene != vrRigScene || memcmp(map, vrRigMap, sizeof(map))) {
    // New area: face the way the authored camera looks, snap the anchor.
    vrRigScene = scene;
    memcpy(vrRigMap, map, sizeof(map));
    vrOrientFromNativeCamera();
    vrAnchor.reset();
    vrLeashPlace = true;
  }
  if (!vrRig.oriented)
    vrOrientFromNativeCamera();
  bool thumbs = (input.buttons[0] & Thumb) && (input.buttons[1] & Thumb);
  if (thumbs && !vrThumbsWereDown && !settingsOverlayUsesVrChord())
    vrRecenterRequested = true;
  vrThumbsWereDown = thumbs;
  if ((vrRecenterRequested || !vrRig.recentered) && vrHeadValid) {
    vrRig.recenter(vrLastHead);
    vrRig.resetFraming();
    vrOrientFromNativeCamera();
    vrAnchor.reset();
    vrLeashPlace = true;
    log("VR recentered yaw=%.3f", vrRig.yaw);
    vrRecenterRequested = false;
  }
  // Right stick: VR controller or physical pad, whichever is pushed further.
  float sx = 0, sy = 0;
  if (input.focused) {
    float x = input.stick[1][0], y = input.stick[1][1];
    if (std::hypot(x, y) > .15f) {
      sx = x;
      sy = y;
    }
  }
  if (std::hypot(vrPadRight[0], vrPadRight[1]) > std::hypot(sx, sy)) {
    sx = vrPadRight[0];
    sy = vrPadRight[1];
  }
  if (!settingsOverlayBlocksGame() && !game<int>(vrconst::MenuOpen)) {
    // First person: a height push does not also turn the view.
    vrRig.steer(firstPerson && vrEyeHeightPush(sx, sy) ? 0.f : sx, sy, dt);
    if (firstPerson)
      vrAdjustEyeHeight(sx, sy, dt);
  }
  vrFaceGameplay = firstPerson && gameplay;
  // First person: Parin's eyes. Otherwise scripted scenes follow the authored
  // camera target and gameplay the player.
  Vec3 target = firstPerson ? vrPlayerPosition() + Vec3{0, 0, vrConfig.rig.eyeHeight}
                : scripted  ? vrGameVector(vrconst::CameraTarget)
                            : vrPlayerPosition();
  Vec3 roomOffset{};
  if (firstPerson && vrConfig.firstPersonLeash > 0) {
    // The head's horizontal place in the game, from the recentred point.
    Vec3 head = vrRig.direction(vrRig.recenterVector(vrLastHead.p)) * vrRig.unitsPerMeter();
    if (vrLeashYawValid && vrRig.yaw != vrLeashYaw) {
      // A turn rotates the room's game axes: pivot on the head.
      float d = vrRig.yaw - vrLeashYaw, c = std::cos(-d), s = std::sin(-d);
      vrLeash.turned({head.x * c - head.y * s, head.x * s + head.y * c, 0}, head);
    }
    vrLeashYaw = vrRig.yaw;
    vrLeashYawValid = true;
    if (vrLeashPlace) {
      vrLeash.place(head);
      vrLeashPlace = false;
    }
    vrLeash.limitMeters = vrConfig.firstPersonLeash;
    if (vrLeash.update(head, target, vrRig.unitsPerMeter())) {
      vrAnchor.reset();
      if (diagnostics)
        log("VR first person: she moved away at once (respawn or warp), view placed on her");
    }
    roomOffset = vrLeash.offset;
  }
  vrRig.anchor = vrAnchor.update(target, dt, vrRig.config) - roomOffset;
}

static bool vrComputeRegions(const gurumin::vr::Request &request) {
  auto main = reinterpret_cast<const float *>(gameAddress(vrconst::MainProjection));
  auto alt = reinterpret_cast<const float *>(gameAddress(vrconst::AltProjection));
  if (main[11] != 1.f || main[15] != 0.f)
    return false;
  bool altValid = alt[11] == 1.f && alt[15] == 0.f && std::isfinite(alt[10]) &&
                  std::isfinite(alt[14]);
  for (int h = 0; h < 2; ++h) {
    auto &region = vrRegions[h];
    region.viewport = {DWORD(h * vrEyeWidth), 0, vrEyeWidth, vrEyeHeight, 0.f, 1.f};
    float projection[16], projectionAlt[16];
    vrRig.eyeView(request.eye[h], region.view);
    float main10 = main[10], main14 = main[14];
    float alt10 = altValid ? alt[10] : main10, alt14 = altValid ? alt[14] : main14;
    if (!gurumin::vr::projection(request.fov[h], main10, main14, projection) ||
        !gurumin::vr::projection(request.fov[h], alt10, alt14, projectionAlt))
      return false;
    gurumin::vr::multiply(region.view, projection, region.cull);
    gurumin::vr::multiply(region.view, projectionAlt, region.cullAlt);
    // Rendering: the near plane moves closer so walls right in front of the
    // eyes are not clipped open. Culling keeps the native terms.
    gurumin::vr::nearDepthTerms(main10, main14, vrConfig.nearPlane, main10, main14);
    gurumin::vr::nearDepthTerms(alt10, alt14, vrConfig.nearPlane, alt10, alt14);
    if (!gurumin::vr::projection(request.fov[h], main10, main14, projection) ||
        !gurumin::vr::projection(request.fov[h], alt10, alt14, projectionAlt))
      return false;
    gurumin::vr::multiply(region.view, projection, region.vp);
    gurumin::vr::multiply(region.view, projectionAlt, region.vpAlt);
    for (float value : region.vp)
      if (!std::isfinite(value))
        return false;
    memcpy(vrLastEye[h], region.cull, 64);
    memcpy(vrLastEyeAlt[h], region.cullAlt, 64);
  }
  vrRegionCount = 2;
  vrLastEyesValid = true;
  vrRegionRequest = request;
  // Billboard axes follow the eye only if the native view uses our layout.
  float factored[16];
  vrAxesCompatible = factorPerspectiveView(
      reinterpret_cast<const float *>(gameAddress(vrconst::MainVP)), main, factored);
  if (vrAxesCompatible) {
    auto nativeView = reinterpret_cast<const float *>(gameAddress(vrconst::NativeView));
    for (int i = 0; i < 16 && vrAxesCompatible; ++i)
      vrAxesCompatible = std::abs(factored[i] - nativeView[i]) <=
                         .01f * std::max(1.f, std::abs(nativeView[i]));
  }
  return true;
}

// Native culling camera. The game derives its frustum, distance and zone
// tests from one camera (view built at 0x1a992a, VP right after). In VR that
// camera becomes the head: centre view, with a projection widened to cover
// both eyes plus a margin. The authored camera state itself is untouched.
static float vrWideMain[16], vrWideAlt[16], vrNativeMain[16], vrNativeAlt[16];
static bool vrWidenedMain, vrWidenedAlt;
static float vrCullEye[4], vrCullTarget[4];
static bool vrCullPoseValid;
static void vrRestoreProjection() {
  auto restore = [](uintptr_t rva, bool &widened, const float *wide, const float *native) {
    auto m = reinterpret_cast<float *>(gameAddress(rva));
    if (widened && !memcmp(m, wide, 64))
      memcpy(m, native, 64);
    widened = false;
  };
  restore(vrconst::MainProjection, vrWidenedMain, vrWideMain, vrNativeMain);
  restore(vrconst::AltProjection, vrWidenedAlt, vrWideAlt, vrNativeAlt);
}
static void vrWidenProjection(const gurumin::vr::Fov (&fov)[2]) {
  constexpr float margin = 15 * gurumin::vr::Pi / 180, limit = 80 * gurumin::vr::Pi / 180;
  gurumin::vr::Fov wide{std::max(std::min(fov[0].left, fov[1].left) - margin, -limit),
                        std::min(std::max(fov[0].right, fov[1].right) + margin, limit),
                        std::min(std::max(fov[0].up, fov[1].up) + margin, limit),
                        std::max(std::min(fov[0].down, fov[1].down) - margin, -limit)};
  auto widen = [&](uintptr_t rva, bool &widened, float *out, float *native) {
    auto m = reinterpret_cast<float *>(gameAddress(rva));
    // Capture the native projection unless it is still our own widening.
    if (!widened || memcmp(m, out, 64))
      memcpy(native, m, 64);
    if (native[11] != 1.f || native[15] != 0.f ||
        !gurumin::vr::projection(wide, native[10], native[14], out)) {
      if (widened && !memcmp(m, out, 64))
        memcpy(m, native, 64);
      widened = false;
      return;
    }
    memcpy(m, out, 64);
    widened = true;
  };
  widen(vrconst::MainProjection, vrWidenedMain, vrWideMain, vrNativeMain);
  widen(vrconst::AltProjection, vrWidenedAlt, vrWideAlt, vrNativeAlt);
}
static bool vrCullingPose(float *eye, float *target) {
  using namespace gurumin::vr;
  vrCullPoseValid = false;
  if (!vrSession || !supported || !vrImages.ready || !vrHaveRequest || !vrRig.recentered ||
      !vrHeadValid || !vrLastEyesValid || !vrHostConnected() || manualBookActive() ||
      vrFlatScene()) {
    vrRestoreProjection();
    return false;
  }
  Vec3 position = vrRig.worldPosition(vrLastHead.p);
  Vec3 forward = vrRig.direction(rotate(vrRig.recenterRotation(vrLastHead.q), {0, 0, -1}));
  float horizontal = std::hypot(forward.x, forward.y);
  // Keep the look-at well-defined; the widened frustum covers the rest.
  float pitch = std::clamp(std::atan2(forward.z, horizontal), -75 * Pi / 180, 75 * Pi / 180);
  float yaw = horizontal > 1e-4f ? std::atan2(forward.y, forward.x) : vrRig.yaw;
  forward = {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
  float distance = std::hypot(target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]);
  if (!std::isfinite(distance) || distance < 1)
    distance = 100;
  if (!finite(position))
    return false;
  Vec3 aim = position + forward * distance;
  eye[0] = position.x, eye[1] = position.y, eye[2] = position.z;
  target[0] = aim.x, target[1] = aim.y, target[2] = aim.z;
  memcpy(vrCullEye, eye, 16);
  memcpy(vrCullTarget, target, 16);
  vrWidenProjection(vrLastRequest.fov);
  vrCullPoseValid = true;
  return true;
}

// Scene root (RVA 0x1d3360): one traversal for both eyes, or two traversals
// with VRSinglePass=0. Returns false to let the native scene render flat.
static bool vrSceneRoot(void(__cdecl *native)()) {
  ++vrStatRootCalls;
  if (!vrSession || !supported)
    return false;
  bool flatScene = vrFlatScene();
  if (flatScene || manualBookActive()) {
    vrRigSuspend(flatScene);
    return false;
  }
  if (!vrImages.ready)
    return false;
  // The headset is gone (SteamVR closed): draw the scene for the window again.
  if (!vrHostConnected()) {
    vrHaveRequest = false;
    vrFaceGameplay = false;
    return false;
  }
  vrPollFences();
  if (vrPassFrame != frames && vrFrameSlot < 0)
    vrClaim();
  if (!vrHaveRequest)
    return false;
  const auto &request = vrFrameSlot >= 0 ? vrFrameRequest : vrLastRequest;
  vrUpdateRig(request.input);
  if (!vrRig.recentered || !vrComputeRegions(request))
    return false;
  // The menu shrinks the flat scene viewport; VR eyes always stay full.
  int shrinkX = game<int>(vrconst::SceneShrinkX), shrinkY = game<int>(vrconst::SceneShrinkY);
  game<int>(vrconst::SceneShrinkX) = 0;
  game<int>(vrconst::SceneShrinkY) = 0;
  unsigned unscoped = vrUnscopedDraws;
  // Draw-time distance and zone tests read the camera position globals.
  auto cameraEye = reinterpret_cast<float *>(gameAddress(vrconst::CameraEye));
  auto cameraTarget = reinterpret_cast<float *>(gameAddress(vrconst::CameraTarget));
  auto frameEye = reinterpret_cast<float *>(gameAddress(vrconst::FrameEye));
  auto frameTarget = reinterpret_cast<float *>(gameAddress(vrconst::FrameTarget));
  float savedEye[4], savedTarget[4], savedFrameEye[4], savedFrameTarget[4];
  bool swapped = vrCullPoseValid;
  if (swapped) {
    memcpy(savedEye, cameraEye, 16);
    memcpy(savedTarget, cameraTarget, 16);
    memcpy(savedFrameEye, frameEye, 16);
    memcpy(savedFrameTarget, frameTarget, 16);
    memcpy(cameraEye, vrCullEye, 12);
    memcpy(cameraTarget, vrCullTarget, 12);
    memcpy(frameEye, vrCullEye, 12);
    memcpy(frameTarget, vrCullTarget, 12);
  }
  if (vrConfig.singlePass) {
    vrPass = true;
    native();
    vrPass = false;
  } else
    for (int region = 0; region < vrRegionCount; ++region) {
      vrFixedRegion = region;
      vrPass = true;
      native();
      vrPass = false;
      vrFixedRegion = -1;
    }
  game<int>(vrconst::SceneShrinkX) = shrinkX;
  game<int>(vrconst::SceneShrinkY) = shrinkY;
  if (swapped && !memcmp(cameraEye, vrCullEye, 12) && !memcmp(cameraTarget, vrCullTarget, 12)) {
    memcpy(cameraEye, savedEye, 16);
    memcpy(cameraTarget, savedTarget, 16);
  }
  if (swapped && !memcmp(frameEye, vrCullEye, 12) && !memcmp(frameTarget, vrCullTarget, 12)) {
    memcpy(frameEye, savedFrameEye, 16);
    memcpy(frameTarget, savedFrameTarget, 16);
  }
  vrPassRan = true;
  vrPassFrame = frames;
  ++vrStatPasses;
  static unsigned reported;
  if (vrUnscopedDraws != unscoped && reported++ < 10)
    log("VR pass frame=%u drew %u scene draws outside eye regions", frames,
        vrUnscopedDraws - unscoped);
  static bool first;
  if (!first) {
    first = true;
    log("VR first stereo pass: singlePass=%d axesCompatible=%d slot=%d", vrConfig.singlePass,
        vrAxesCompatible, vrFrameSlot);
  }
  return true;
}

// The native composite blit (ret 0x3a7e21): copy the eye halves and send all
// following HUD draws into the overlay target with coverage alpha.
static bool vrBlit(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, UINT count, const void *data,
                   UINT stride) {
  static unsigned rejected;
  ++vrStatBlits;
  if (!vrPassRan || vrPassFrame != frames || vrHudRedirected || !vrImages.overlaySurface) {
    if (diagnostics && vrPassRan && rejected++ < 8)
      log("VR blit skipped pass=%d passFrame=%u frame=%u redirected=%d", vrPassRan,
          vrPassFrame, frames, vrHudRedirected);
    return false;
  }
  IDirect3DBaseTexture9 *base = nullptr;
  if (FAILED(d->GetTexture(0, &base)) || !base)
    return false;
  // Only the verified scene texture of the current parity (as for FXAA).
  unsigned parity = game<unsigned>(0x1de8d4c);
  bool texture = base->GetType() == D3DRTYPE_TEXTURE && parity <= 1 &&
                 base == game<IDirect3DBaseTexture9 *>(0x1da35d8, parity * 4);
  if (!texture && rejected++ < 8)
    log("VR blit texture %p parity=%u expected %p/%p", static_cast<void *>(base), parity,
        static_cast<void *>(game<IDirect3DBaseTexture9 *>(0x1da35d8)),
        static_cast<void *>(game<IDirect3DBaseTexture9 *>(0x1da35dc)));
  if (texture && vrSceneSurface) {
    vrSceneSurface->Release();
    vrSceneSurface = nullptr;
  }
  if (texture)
    static_cast<IDirect3DTexture9 *>(base)->GetSurfaceLevel(0, &vrSceneSurface);
  base->Release();
  if (!vrSceneSurface)
    return false;
  if (vrSavedTarget) {
    vrSavedTarget->Release();
    vrSavedTarget = nullptr;
  }
  if (FAILED(d->GetRenderTarget(0, &vrSavedTarget)) ||
      FAILED(d->SetRenderTarget(0, vrImages.overlaySurface)))
    return false;
  d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0);
  // The HUD depth-tests against what the native blit leaves behind. Replay
  // the blit with colour writes off so HUD visibility matches the flat game.
  DWORD colorWrites = 0xf;
  d->GetRenderState(D3DRS_COLORWRITEENABLE, &colorWrites);
  d->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
  drawUP(d, type, count, data, stride);
  d->SetRenderState(D3DRS_COLORWRITEENABLE, colorWrites);
  // Premultiplied colour plus coverage alpha regardless of native blending.
  d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
  d->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
  d->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
  vrHudRedirected = true;
  ++vrStatRedirects;
  return true;
}

// A native fullscreen fade or iris drawn during the HUD: apply it to both
// eyes on the stereo scene target (centred per eye, clipped to its half),
// then let it darken the HUD drawn so far without adding panel coverage, so
// the world behind the panel is not darkened twice.
static HRESULT vrFadeEyes(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, UINT count,
                          const void *vertices, UINT stride) {
  IDirect3DSurface9 *current = nullptr;
  if (vrSceneSurface && SUCCEEDED(d->GetRenderTarget(0, &current)) && current) {
    D3DVIEWPORT9 viewport{};
    RECT scissor{};
    DWORD scissorEnabled = FALSE, separateAlpha = FALSE;
    d->GetViewport(&viewport);
    d->GetScissorRect(&scissor);
    d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled);
    d->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &separateAlpha);
    if (SUCCEEDED(setTarget(d, 0, vrSceneSurface))) {
      D3DVIEWPORT9 pass{0, 0, outputWidth, outputHeight, 0.f, 1.f};
      setViewport(d, &pass);
      d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
      d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
      std::vector<unsigned char> copy(size_t(count + 2) * stride);
      for (int region = 0; region < vrRegionCount; ++region) {
        const auto &v = vrRegions[region].viewport;
        memcpy(copy.data(), vertices, copy.size());
        float shift = float(v.X) + v.Width * .5f - outputWidth * .5f;
        for (UINT i = 0; i < count + 2; ++i)
          reinterpret_cast<float *>(copy.data() + size_t(i) * stride)[0] += shift;
        RECT rect{LONG(v.X), LONG(v.Y), LONG(v.X + v.Width), LONG(v.Y + v.Height)};
        d->SetScissorRect(&rect);
        drawUP(d, type, count, copy.data(), stride);
      }
      setTarget(d, 0, current);
      setViewport(d, &viewport);
      d->SetScissorRect(&scissor);
      d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled);
      d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, separateAlpha);
    }
  }
  if (current)
    current->Release();
  DWORD sourceAlpha = D3DBLEND_ONE, destinationAlpha = D3DBLEND_INVSRCALPHA;
  d->GetRenderState(D3DRS_SRCBLENDALPHA, &sourceAlpha);
  d->GetRenderState(D3DRS_DESTBLENDALPHA, &destinationAlpha);
  d->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ZERO);
  d->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_ONE);
  HRESULT result = submitUP(d, type, count, vertices, stride);
  d->SetRenderState(D3DRS_SRCBLENDALPHA, sourceAlpha);
  d->SetRenderState(D3DRS_DESTBLENDALPHA, destinationAlpha);
  return result;
}

// HUD markers tied to the world, each a projection of a point with the scene
// matrix (0x37a4a0) followed by sprites (0x38ae20) laid out around that
// canvas point:
// - the icon bubble over each flagged enemy (marker loop 0x1cdcd0: projection
//   returns to 0x1cddb6, its sprite to 0x1cdf43);
// - over the current target (RVA 0x508110 > 0) in the HUD (0x1cf280): the ring
//   of bubbles with icons (0x1d0682) or the single bubble (0x1d0be8), sprites
//   returning to 0x1d08a4, 0x1d09d7, 0x1d0aa3, 0x1d0d3b.
// On the floating HUD panel they hang at the panel's depth, placed for the
// left eye, off the target for the right one.
// In VR the projection reports the canvas centre, so the layout is relative to
// (320, 240) and unclamped, and the sprites are drawn into each eye around the
// point projected with that eye's matrix, at the HUD panel's angular size.
static bool vrAnchorValid;
static unsigned vrAnchorFrame = ~0u;
// The enemy icon loop (0x1cdcd0) also runs inside the scene pass (from
// 0x1d5176), outside any eye region: there it draws into the pass target.
static bool vrMarkerPass() { return vrSession && vrConfig.worldMarkers && vrPass &&
                                    vrCurrentRegion() < 0 && vrRegionCount > 0; }
static float vrAnchorPoint[3];
static bool vrWorldMarkers() {
  return vrSession && vrConfig.worldMarkers && vrHudRedirected && vrSceneSurface &&
         vrPassFrame == frames && vrRegionCount > 0;
}
// Speech popups over characters (0x1cd4f0, e.g. an enemy's heart bubble): a
// loop that projects each speaker's point (returns to 0x1cd5b4), then draws a
// panel (0x1e27f0), text (0x38fd50) and icons through several paths. In VR
// the whole popup is drawn, laid out around the canvas centre, into a clear
// layer the size of the overlay; at the next speaker and at the end the layer
// is drawn into each eye at the speaker (vrPopupFlush).
static bool vrPopupActive, vrPopupAnchored, vrPopupFront;
static float vrPopupPoint[3];
static IDirect3DSurface9 *vrPopupSavedTarget;
static D3DVIEWPORT9 vrPopupViewport;
static void vrPopupFlush(IDirect3DDevice9 *d);
// The marker loop and the popups project with a copy of the view-projection
// at 0x11e99d0 (the target HUD reads MainVP itself). In VR it holds the flat
// camera's matrix, never the eyes', so only its address identifies it; the
// point projected with it is a world point either way.
static bool vrOverlayMatrix(const float *m) {
  return m && (m == reinterpret_cast<const float *>(gameAddress(0x11e99d0)) || vrSceneMatrix(m));
}
// From the projector hook (0x37a4a0, display.cpp): true when it answered.
static bool vrMarkerProjection(float *out, const float *point, const float *matrix,
                               uintptr_t caller) {
  if (caller == 0x1cd5b4 && vrPopupActive && point && vrOverlayMatrix(matrix)) {
    if (auto d = game<IDirect3DDevice9 *>(vrconst::Device))
      vrPopupFlush(d);
    memcpy(vrPopupPoint, point, sizeof(vrPopupPoint));
    vrPopupAnchored = true;
    // Parin's own lines (spoken from your head in first person) and lines
    // with no speaker in the world (a far placeholder point) go on the HUD
    // panel in front of you, below the middle.
    float dx = point[0] - vrCullEye[0], dy = point[1] - vrCullEye[1], dz = point[2] - vrCullEye[2];
    float horizontal = std::sqrt(dx * dx + dy * dy);
    vrPopupFront = !std::isfinite(horizontal) || horizontal + std::fabs(dz) > 20000 ||
                   (vrFirstPersonActive && horizontal < 100);
    out[0] = 0;
    out[1] = vrPopupFront ? -.3f : 0;
    out[2] = .5f;
    out[3] = 1;
    return true;
  }
  if (caller == 0x1cddb6 || caller == 0x1d0682 || caller == 0x1d0be8) {
    vrAnchorValid = false;
    // A flag (RVA 0x5e33f2 == 1) pins the ring to a fixed screen place instead.
    if ((vrWorldMarkers() || vrMarkerPass()) && point && vrOverlayMatrix(matrix) &&
        !(caller == 0x1d0682 && game<uint8_t>(0x5e33f2) == 1)) {
      memcpy(vrAnchorPoint, point, sizeof(vrAnchorPoint));
      vrAnchorValid = true;
      vrAnchorFrame = frames;
      out[0] = out[1] = 0;
      out[2] = .5f;
      out[3] = 1;
      // The icon loop draws only for a projected depth in 0.9..1 and w >= 0
      // and uses that depth for the sprite: keep the real depth and w.
      if (caller == 0x1cddb6) {
        float c[4];
        for (int j = 0; j < 4; ++j)
          c[j] = point[0] * matrix[j] + point[1] * matrix[4 + j] + point[2] * matrix[8 + j] +
                 matrix[12 + j];
        if (std::isfinite(c[2]) && std::isfinite(c[3]) && std::fabs(c[3]) > 1e-6f) {
          out[2] = c[2] / c[3];
          out[3] = c[3];
        }
      }
      return true;
    }
  }
  return false;
}
static bool vrAnchoredSprite(void *texture, int x0, int y0, int x1, int y1, float u0, float v0,
                             float u1, float v1, float z, float alpha, float angle, float other,
                             int mode, uintptr_t caller) {
  if (caller != 0x1cdf43 && caller != 0x1d08a4 && caller != 0x1d09d7 && caller != 0x1d0aa3 &&
      caller != 0x1d0d3b)
    return false;
  if (!vrAnchorValid || vrAnchorFrame != frames)
    return false;
  // Laid out around the canvas centre: never draw it there.
  auto d = game<IDirect3DDevice9 *>(vrconst::Device);
  IDirect3DSurface9 *current = nullptr;
  bool inPass = vrMarkerPass();
  if ((!inPass && !vrWorldMarkers()) || !d || !sprite ||
      FAILED(d->GetRenderTarget(0, &current)) || !current)
    return true;
  D3DVIEWPORT9 viewport{};
  RECT scissor{};
  DWORD scissorEnabled = FALSE, separateAlpha = FALSE, zEnable = FALSE, zWrite = FALSE;
  d->GetViewport(&viewport);
  d->GetScissorRect(&scissor);
  d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled);
  d->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, &separateAlpha);
  d->GetRenderState(D3DRS_ZENABLE, &zEnable);
  d->GetRenderState(D3DRS_ZWRITEENABLE, &zWrite);
  if (inPass || SUCCEEDED(setTarget(d, 0, vrSceneSurface))) {
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    int savedWidth = game<int>(0x508b14), savedHeight = game<int>(0x508b18);
    bool savedPass = vrPass;
    int savedRegion = vrRegion;
    float radians = vrConfig.hudWidth / 640 / vrConfig.hudDistance;
    for (int region = 0; region < vrRegionCount; ++region) {
      gurumin::vr::CanvasAnchor a;
      const auto &r = vrRegions[region];
      if (!gurumin::vr::canvasAnchor(r.view, r.vp, vrAnchorPoint, radians, a))
        continue;
      auto at = [](int c, float anchor, float k, float centre) {
        return int(std::lround(anchor + (float(c) - centre) * k));
      };
      const auto &v = r.viewport;
      setViewport(d, &v);
      RECT rect{LONG(v.X), LONG(v.Y), LONG(v.X + v.Width), LONG(v.Y + v.Height)};
      d->SetScissorRect(&rect);
      // The sprite reads these as its canvas size; the scene pass's region
      // path moves its pixels into this eye's half.
      d->SetRenderState(D3DRS_ZENABLE, FALSE);
      d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
      game<int>(0x508b14) = int(v.Width);
      game<int>(0x508b18) = int(v.Height);
      vrPass = true;
      vrRegion = region;
      sprite(texture, at(x0, a.x, a.kx, 320), at(y0, a.y, a.ky, 240), at(x1, a.x, a.kx, 320),
             at(y1, a.y, a.ky, 240), u0, v0, u1, v1, z, alpha, angle, other, mode);
      vrRegion = savedRegion;
      vrPass = savedPass;
    }
    game<int>(0x508b14) = savedWidth;
    game<int>(0x508b18) = savedHeight;
    if (!inPass)
      setTarget(d, 0, current);
  }
  current->Release();
  setViewport(d, &viewport);
  d->SetScissorRect(&scissor);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled);
  d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, separateAlpha);
  d->SetRenderState(D3DRS_ZENABLE, zEnable);
  d->SetRenderState(D3DRS_ZWRITEENABLE, zWrite);
  return true;
}

// Fixed-function state for drawing a premultiplied XYZRHW|TEX1 quad from
// `texture` over the eyes (no depth, scissored by the caller).
static void vrQuadStates(IDirect3DDevice9 *d, IDirect3DBaseTexture9 *texture) {
  d->SetVertexShader(nullptr);
  d->SetPixelShader(nullptr);
  d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
  d->SetTexture(0, texture);
  d->SetTexture(1, nullptr);
  d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
  d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
  d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
  d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
  d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
  d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
  d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
  d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
  d->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
  d->SetRenderState(D3DRS_ZENABLE, FALSE);
  d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
  d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
  d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
  d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
  d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
  d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  d->SetRenderState(D3DRS_FOGENABLE, FALSE);
  d->SetRenderState(D3DRS_LIGHTING, FALSE);
  d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
  d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
}
// The HUD canvas (640 x 480 units) is the centred 4:3 part of the overlay
// (and of the popup layer), as cropped for the HUD image in vrPublish.
static float vrCanvasU(float canvasX) {
  float canvas = float(std::min(outputWidth, outputHeight * 4 / 3));
  return ((float(outputWidth) - canvas) * .5f + canvasX / 640 * canvas) / float(outputWidth);
}
struct VrQuadVertex {
  float x, y, z, rhw, u, v;
};

static bool vrPopupBegin(const void *matrix) {
  auto d = game<IDirect3DDevice9 *>(vrconst::Device);
  if (vrPopupActive || !d || !vrWorldMarkers() || !vrImages.popupSurface ||
      !vrOverlayMatrix(static_cast<const float *>(matrix)))
    return false;
  IDirect3DSurface9 *current = nullptr;
  if (FAILED(d->GetRenderTarget(0, &current)) || !current)
    return false;
  // Only while the HUD draws into the overlay.
  if (current != vrImages.overlaySurface || FAILED(setTarget(d, 0, vrImages.popupSurface))) {
    current->Release();
    return false;
  }
  vrPopupSavedTarget = current;
  DWORD scissorEnabled = FALSE;
  d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorEnabled);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
  d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorEnabled);
  d->GetViewport(&vrPopupViewport); // the full layer, as for the overlay
  vrPopupActive = true;
  vrPopupAnchored = false;
  return true;
}
static void vrPopupFlush(IDirect3DDevice9 *d) {
  if (!vrPopupActive || !vrPopupAnchored)
    return;
  vrPopupAnchored = false;
  IDirect3DStateBlock9 *saved = nullptr;
  if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &saved)) || !saved)
    return;
  if (vrPopupFront && SUCCEEDED(setTarget(d, 0, vrPopupSavedTarget))) {
    // Onto the HUD overlay as laid out (same size as the layer).
    vrQuadStates(d, vrImages.popup);
    RECT full{0, 0, LONG(outputWidth), LONG(outputHeight)};
    d->SetScissorRect(&full);
    float w = float(outputWidth) - .5f, h = float(outputHeight) - .5f;
    VrQuadVertex quad[4] = {{-.5f, -.5f, .5f, 1, 0, 0},
                            {w, -.5f, .5f, 1, 1, 0},
                            {-.5f, h, .5f, 1, 0, 1},
                            {w, h, .5f, 1, 1, 1}};
    drawUP(d, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(VrQuadVertex));
    setTarget(d, 0, vrImages.popupSurface);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0);
  } else if (!vrPopupFront && SUCCEEDED(setTarget(d, 0, vrSceneSurface))) {
    vrQuadStates(d, vrImages.popup);
    float radians = vrConfig.hudWidth / 640 / vrConfig.hudDistance;
    float u0 = vrCanvasU(0), u1 = vrCanvasU(640);
    for (int region = 0; region < vrRegionCount; ++region) {
      gurumin::vr::CanvasAnchor a;
      const auto &r = vrRegions[region];
      if (!gurumin::vr::canvasAnchor(r.view, r.vp, vrPopupPoint, radians, a))
        continue;
      const auto &v = r.viewport;
      // Canvas units of this eye (640 x 480 across it) around the anchor.
      auto px = [&](float c) { return float(v.X) + (a.x + (c - 320) * a.kx) * v.Width / 640 - .5f; };
      auto py = [&](float c) { return float(v.Y) + (a.y + (c - 240) * a.ky) * v.Height / 480 - .5f; };
      VrQuadVertex quad[4] = {{px(0), py(0), .5f, 1, u0, 0},
                              {px(640), py(0), .5f, 1, u1, 0},
                              {px(0), py(480), .5f, 1, u0, 1},
                              {px(640), py(480), .5f, 1, u1, 1}};
      setViewport(d, &v);
      RECT rect{LONG(v.X), LONG(v.Y), LONG(v.X + v.Width), LONG(v.Y + v.Height)};
      d->SetScissorRect(&rect);
      drawUP(d, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(VrQuadVertex));
    }
    // Back to a clear layer for the next speaker.
    setTarget(d, 0, vrImages.popupSurface);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.f, 0);
  }
  saved->Apply();
  saved->Release();
  setViewport(d, &vrPopupViewport);
}
static void vrPopupEnd() {
  if (!vrPopupActive)
    return;
  auto d = game<IDirect3DDevice9 *>(vrconst::Device);
  vrPopupFlush(d);
  vrPopupActive = false;
  setTarget(d, 0, vrPopupSavedTarget);
  setViewport(d, &vrPopupViewport);
  vrPopupSavedTarget->Release();
  vrPopupSavedTarget = nullptr;
}

// First-person palm HUD. The host reports the palm panel's pose with each
// request (LOCAL space, the eyes' predicted time) while the palm faces the
// eyes; the HUD's palm part, blanked on the head panel, is drawn into each eye
// there from the finished overlay, over the scene. (A second quad layer is
// rejected by SteamVR through wineopenxr.)
static void vrDrawPalm(IDirect3DDevice9 *d) {
  const auto &request = vrRegionRequest;
  if (!request.input.palmShown || !vrImages.overlay || !vrSceneSurface ||
      vrRegionCount < 2 || !drawUP)
    return;
  D3DSURFACE_DESC desc{};
  if (FAILED(vrImages.overlay->GetLevelDesc(0, &desc)) || !desc.Width || !desc.Height)
    return;
  // vrPalmRect is in HUD canvas fractions; the canvas is the overlay's
  // centred 4:3 part.
  const float *r = vrPalmRect;
  float canvas = float(std::min(desc.Width, desc.Height * 4 / 3));
  float width = vrConfig.palmWidth,
        height = width * (r[3] - r[1]) * desc.Height / ((r[2] - r[0]) * canvas);
  gurumin::vr::Vec3 corners[4];
  gurumin::vr::panelCorners(request.input.palm, width, height, corners);
  float u0 = vrCanvasU(r[0] * 640), u1 = vrCanvasU(r[2] * 640);
  const float uv[4][2] = {{u0, r[1]}, {u1, r[1]}, {u0, r[3]}, {u1, r[3]}};
  IDirect3DStateBlock9 *saved = nullptr;
  if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &saved)) || !saved)
    return;
  IDirect3DSurface9 *current = nullptr;
  d->GetRenderTarget(0, &current);
  if (SUCCEEDED(setTarget(d, 0, vrSceneSurface))) {
    vrQuadStates(d, vrImages.overlay);
    for (int h = 0; h < 2; ++h) {
      const auto &v = vrRegions[h].viewport;
      VrQuadVertex quad[4];
      bool inView = true;
      for (int i = 0; i < 4 && inView; ++i) {
        float x, y, rhw;
        inView = gurumin::vr::eyeImagePoint(request.eye[h], request.fov[h], corners[i], x, y, rhw);
        if (!inView)
          break;
        quad[i] = {float(v.X) + x * v.Width - .5f, float(v.Y) + y * v.Height - .5f, .5f, rhw,
                   uv[i][0], uv[i][1]};
      }
      if (!inView)
        continue;
      setViewport(d, &v);
      RECT rect{LONG(v.X), LONG(v.Y), LONG(v.X + v.Width), LONG(v.Y + v.Height)};
      d->SetScissorRect(&rect);
      drawUP(d, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(VrQuadVertex));
    }
    if (current)
      setTarget(d, 0, current);
  }
  if (current)
    current->Release();
  saved->Apply();
  saved->Release();
}

static IDirect3DSurface9 *vrRedirectTarget(DWORD index, IDirect3DSurface9 *target) {
  if (vrHudRedirected && index == 0 && target && target == vrSavedTarget &&
      vrImages.overlaySurface)
    return vrImages.overlaySurface;
  return target;
}

// Desktop mirror: side-by-side eyes with the HUD composited on top.
static void vrMirror(IDirect3DDevice9 *d) {
  IDirect3DSurface9 *backbuffer = nullptr;
  if (!vrSceneSurface || FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backbuffer)))
    return;
  RECT pass{0, 0, LONG(outputWidth), LONG(outputHeight)};
  d->StretchRect(vrSceneSurface, &pass, backbuffer, nullptr, D3DTEXF_POINT);
  backbuffer->Release();
  IDirect3DStateBlock9 *saved = nullptr;
  if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &saved)))
    return;
  saved->Capture();
  d->SetVertexShader(nullptr);
  d->SetPixelShader(nullptr);
  d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
  d->SetTexture(0, vrImages.overlay);
  d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
  d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
  d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
  d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
  d->SetRenderState(D3DRS_ZENABLE, FALSE);
  d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
  d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
  d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  d->SetRenderState(D3DRS_FOGENABLE, FALSE);
  d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
  struct Vertex {
    float x, y, z, w, u, v;
  };
  float w = float(outputWidth) - .5f, h = float(outputHeight) - .5f;
  Vertex quad[] = {{-.5f, -.5f, 0, 1, 0, 0}, {w, -.5f, 0, 1, 1, 0},
                   {-.5f, h, 0, 1, 0, 1}, {w, h, 0, 1, 1, 1}};
  drawUP(d, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
  saved->Apply();
  saved->Release();
}

static bool vrCopyPixels(IDirect3DDevice9 *d, IDirect3DSurface9 *source,
                         IDirect3DSurface9 *readback, uint8_t *destination,
                         unsigned width, unsigned height) {
  D3DLOCKED_RECT locked{};
  if (!destination || FAILED(d->GetRenderTargetData(source, readback)) ||
      FAILED(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
    return false;
  bool ok = locked.pBits && locked.Pitch >= int(width * 4);
  for (unsigned row = 0; ok && row < height; ++row)
    memcpy(destination + size_t(row) * width * 4,
           static_cast<const uint8_t *>(locked.pBits) + size_t(row) * locked.Pitch, width * 4);
  readback->UnlockRect();
  return ok;
}

// CPU fallback (native Windows D3D9 cannot export shared handles).
static bool vrPixelPath(IDirect3DDevice9 *d, unsigned slot, bool world) {
  using namespace gurumin::vr;
  static bool announced; // the host knows the open sections
  if (!vrPixels.view[0]) {
    PixelSections sections{vrImages.generation, vrEyeWidth, vrEyeHeight, vrHudWidth,
                           vrHudHeight, 0};
    if (!vrPixels.open(vrChannel.token, sections, true)) {
      static bool reported;
      if (!reported) {
        reported = true;
        log("VR pixel sections unavailable");
      }
      return false;
    }
    announced = false;
  }
  if (!announced) {
    Lock lock(vrChannel, 50);
    if (!lock)
      return false; // tried again next frame
    vrChannel.shared->pixels = {vrPixels.generation, vrPixels.width, vrPixels.height,
                                vrPixels.hudWidth, vrPixels.hudHeight, 0};
    announced = true;
    log("VR CPU image transfer enabled generation=%u", vrPixels.generation);
  }
  if (!vrImages.readbackEye &&
      FAILED(d->CreateOffscreenPlainSurface(vrEyeWidth, vrEyeHeight, D3DFMT_A8R8G8B8,
                                            D3DPOOL_SYSTEMMEM, &vrImages.readbackEye, nullptr)))
    return false;
  if (!vrImages.readbackHud &&
      FAILED(d->CreateOffscreenPlainSurface(vrHudWidth, vrHudHeight, D3DFMT_A8R8G8B8,
                                            D3DPOOL_SYSTEMMEM, &vrImages.readbackHud, nullptr)))
    return false;
  bool ok = true;
  if (world)
    for (unsigned h = 0; h < 2 && ok; ++h)
      ok = vrCopyPixels(d, vrImages.surface[slot][h], vrImages.readbackEye,
                        vrPixels.view[pixelBuffer(slot, h)], vrEyeWidth, vrEyeHeight);
  return ok && vrCopyPixels(d, vrImages.surface[slot][HudImage], vrImages.readbackHud,
                            vrPixels.view[pixelBuffer(slot, HudImage)], vrHudWidth,
                            vrHudHeight);
}

static void vrPublish(IDirect3DDevice9 *d, bool world, bool hudSplit) {
  using namespace gurumin::vr;
  int slot = vrFrameSlot;
  vrFrameSlot = -1;
  // HUD / flat screen: the proportional 4:3 canvas in the middle of the pass.
  unsigned canvas = std::min(outputWidth, outputHeight * 4 / 3);
  RECT crop{LONG((outputWidth - canvas) / 2), 0, LONG((outputWidth + canvas) / 2),
            LONG(outputHeight)};
  // Eyes are copied after the HUD so native fades drawn onto them count.
  bool filtered = world && gurumin::filterEyes(d, vrSceneSurface, vrImages.surface[slot],
                                                vrEyeWidth, vrEyeHeight, modernSettings.antiAliasing,
                                                sceneAA, drawUP, setTarget, setViewport);
  if (world && modernSettings.antiAliasing)
    textures::refreshBinding(d);
  bool eyesReady = !world || filtered;
  if (world && vrSceneSurface && !filtered) {
    eyesReady = true;
    for (unsigned h = 0; h < 2; ++h) {
      RECT eye{LONG(h * vrEyeWidth), 0, LONG((h + 1) * vrEyeWidth), LONG(vrEyeHeight)};
      if (FAILED(d->StretchRect(vrSceneSurface, &eye, vrImages.surface[slot][h], nullptr, D3DTEXF_POINT)))
        eyesReady = false;
    }
  }
  IDirect3DSurface9 *source = nullptr;
  if (world)
    (source = vrImages.overlaySurface)->AddRef();
  else
    d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &source);
  bool ok = eyesReady && source && SUCCEEDED(d->StretchRect(source, &crop,
                                              vrImages.surface[slot][HudImage], nullptr,
                                              D3DTEXF_LINEAR));
  // Debug probe ("GuruminVR\\probe" exists): save the published source and
  // its HUD/screen copy every 300 frames.
  static int probing = -1;
  if (probing < 0)
    probing = GetFileAttributesA("GuruminVR\\probe") != INVALID_FILE_ATTRIBUTES;
  if (probing && frames % 300 == 0 && source) {
    using SaveFn = HRESULT(WINAPI *)(const char *, int, IDirect3DSurface9 *, const void *,
                                     const RECT *);
    if (HMODULE d3dx = GetModuleHandleA("d3dx9_43.dll"))
      if (auto save = reinterpret_cast<SaveFn>(reinterpret_cast<void *>(GetProcAddress(d3dx, "D3DXSaveSurfaceToFileA")))) {
        HRESULT a = save("GuruminVR\\probe-game-source.bmp", 0, source, nullptr, nullptr);
        HRESULT b = save("GuruminVR\\probe-game-copy.bmp", 0,
                         vrImages.surface[slot][HudImage], nullptr, nullptr);
        log("VR probe frame=%u world=%d copy=%d save=%08lx/%08lx", frames, int(world), int(ok),
            (unsigned long)a, (unsigned long)b);
      }
  }
  if (source)
    source->Release();
  bool zero = false;
  {
    Lock lock(vrChannel, 5);
    zero = lock && vrImages.shared &&
           vrChannel.shared->images.opened == vrImages.generation;
  }
  // Until the host has opened the shared images, fall back to CPU transfer
  // only when sharing is impossible or the host has had time to try.
  bool pixel = !zero && ok &&
               (!vrImages.shared ||
                (vrHostSeenTick && GetTickCount64() - vrHostSeenTick > 3000));
  if (pixel)
    ok = vrPixelPath(d, unsigned(slot), world);
  if (ok && zero) {
    vrImages.fence[slot]->Issue(D3DISSUE_END);
    BOOL done = FALSE;
    vrImages.fence[slot]->GetData(&done, sizeof(done), D3DGETDATA_FLUSH);
  }
  ok = ok && (zero || pixel);
  Lock lock(vrChannel, 50);
  if (!lock) {
    vrOrphanSlot = slot;
    return;
  }
  auto &target = vrChannel.shared->slot[slot];
  if (target.state != SlotState::Rendering ||
      target.request.sequence != vrFrameRequest.sequence)
    return;
  if (!ok || target.cancelled) {
    target.state = SlotState::Empty;
    target.cancelled = 0;
    return;
  }
  target.content = world ? (World | Hud) : Screen;
  if (hudSplit)
    target.content |= gurumin::vr::HudSplit;
  ++(world ? vrStatWorld : vrStatScreen);
  target.sharedImage = zero ? vrImages.generation : 0;
  target.gpuReady = zero ? 0 : 1;
  target.pixelGeneration = zero ? 0 : vrPixels.generation;
  target.state = SlotState::Ready;
  vrImages.pending[slot] = zero;
  vrImages.pendingSequence[slot] = vrFrameRequest.sequence;
}

static void vrPublishGameState() {
  if (!vrChannel.shared)
    return;
  gurumin::vr::Lock lock(vrChannel, 1);
  if (!lock)
    return;
  if (vrImagesUnwritten)
    vrWriteImagesLocked();
  auto &g = vrChannel.shared->game;
  g.tickMs = GetTickCount64();
  g.rendering = vrImages.ready;
  g.eyeWidth = vrEyeWidth;
  g.eyeHeight = vrEyeHeight;
  g.hudWidth = vrHudWidth;
  g.hudHeight = vrHudHeight;
  g.scaleMode = vrConfig.rig.diorama;
  g.hudDistance = vrConfig.hudDistance;
  g.hudDropDegrees = vrConfig.hudDrop;
  g.hudWidthMeters = vrConfig.hudWidth;
  g.screenDistance = vrConfig.screenDistance;
  g.screenWidthMeters = vrConfig.screenWidth;
  // HUD canvas 640x480 (Steam store layout): map x 7-120 y 387-471, money
  // counters x 140-323 y 453-476, Menu button x 592-640 y 432-480. Both
  // leave the panel; the map and money go on the palm.
  constexpr float menuLeft = 590.f / 640;
  const float hidden[2][4] = {{vrPalmRect[0], vrPalmRect[1], vrPalmRect[2], vrPalmRect[3]},
                              {menuLeft, vrPalmRect[1], 1, 1}};
  memcpy(g.hiddenRect, hidden, sizeof(hidden));
  g.hiddenRectCount = 2;
  g.palmHand = uint32_t(vrConfig.palmHud);
  g.palmLiftMeters = .05f;
  if (vrOrphanSlot >= 0) {
    auto &slot = vrChannel.shared->slot[vrOrphanSlot];
    if (slot.state == gurumin::vr::SlotState::Rendering)
      slot.state = gurumin::vr::SlotState::Empty;
    vrOrphanSlot = -1;
  }
}

// Steam's on-screen keyboard. The game asks for text (new game name
// "Confirm Name" at 0x22e480, the "Speak the password" prompt at 0x1eafa0)
// with ISteamUtils::ShowGamepadTextInput (0x246a90) only when it finds
// Steam's gamepad UI window (FindWindow "CUIEngineWin32"/"Steam" sets
// VrSteamUi); otherwise it waits for a real keyboard's Enter / Esc and
// ignores the pad. Under Proton that window is never found, so there, in VR,
// the game is told Steam's UI is there (vrBeforePresent): the pad confirms
// and goes back, and the headset's Steam keyboard types the text. On Windows
// the game's own check stays: with the flag, a confirmed name is taken from
// Steam's keyboard, not from one typed on a real keyboard.
// VrTextState: 1 keyboard open, 2 dismissed (the name screen then confirms
// on its own).
constexpr uintptr_t VrSteamUi = 0x1de8d70, VrTextState = 0x524d50;
using VrTextInputFn = unsigned(__cdecl *)(const char *, int);
static VrTextInputFn vrNativeTextInput;
static ULONGLONG vrTextShownTick;
static unsigned __cdecl vrTextInputHook(const char *description, int maximum) {
  auto result = vrNativeTextInput(description, maximum);
  bool shown = game<int>(VrTextState) == 1;
  vrTextShownTick = shown ? GetTickCount64() : 0;
  static unsigned reported;
  if (reported++ < 8)
    log("VR Steam keyboard \"%s\" max=%d shown=%d", description ? description : "", maximum,
        int(shown));
  return result;
}
// If the keyboard never reaches the headset the game still has input focus:
// B (after a moment) dismisses it, keeping the default text. On release: the
// name screen reads a held B as "back" once the keyboard is closed.
static void vrTextInputEscape(bool secondaryDown) {
  static bool wasDown;
  bool released = !secondaryDown && wasDown;
  wasDown = secondaryDown;
  if (!released || game<int>(VrTextState) != 1 || !vrTextShownTick ||
      GetTickCount64() - vrTextShownTick < 1500)
    return;
  game<int>(VrTextState) = 2;
  vrTextShownTick = 0;
  log("VR Steam keyboard dismissed with B (the game kept input focus)");
}

static bool vrPanelOverlapsPalm;
static void vrBeforePresent(IDirect3DDevice9 *d) {
  if (!vrSession || !supported)
    return;
  static const bool proton = runningUnderWine();
  if (proton)
    game<int>(VrSteamUi) = 1;
  vrPollFences();
  if (vrHostConnected()) {
    if (!vrHostSeenTick)
      vrHostSeenTick = GetTickCount64();
    vrSaveRecommendedSize(); // a runtime that answered after start-up
    // A pad absent at startup disables native pad polling; VR controllers
    // still need the poll to reach the game.
    game<int>(vrconst::UseGamepad) = 1;
  }
  if (vrHudRedirected) {
    if (vrSavedTarget)
      d->SetRenderTarget(0, vrSavedTarget);
    d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
  }
  // presentHook has already advanced `frames`; these flags are per frame.
  bool world = vrPassRan && vrHudRedirected;
  vrPanelOverlapsPalm = false;
  speedrunBeforePresent(d, true);
  ghostFrame(d, true);
  collectionFrame(d, true);
  const bool overlayVisible = settingsOverlayBeforePresent(d, world ? vrImages.overlaySurface : nullptr);
  const bool hudSplit = world && !overlayVisible && !vrPanelOverlapsPalm && vrHudSplit();
  if (!world && vrFrameSlot < 0 && vrImages.ready)
    vrClaim();
  if (hudSplit)
    vrDrawPalm(d);
  if (vrFrameSlot >= 0 && vrImages.ready)
    vrPublish(d, world, hudSplit);
  if (world && vrConfig.desktopMirror)
    vrMirror(d);
  if (vrSceneSurface) {
    vrSceneSurface->Release();
    vrSceneSurface = nullptr;
  }
  if (vrSavedTarget) {
    vrSavedTarget->Release();
    vrSavedTarget = nullptr;
  }
  vrHudRedirected = vrPassRan = false;
  vrPublishGameState();
  static unsigned statLines;
  if ((diagnostics || statLines < 20) && frames % 600 == 0 && ++statLines) {
    log("VR stats frame=%u rootCalls=%u passes=%u blits=%u redirects=%u world=%u screen=%u "
        "unscoped=%u frameMs=%.2f waitMs=%.2f", frames, vrStatRootCalls, vrStatPasses,
        vrStatBlits, vrStatRedirects, vrStatWorld, vrStatScreen, vrUnscopedDraws,
        vrTimedFrames ? 1000 * vrFrameSeconds / vrTimedFrames : 0.,
        vrTimedFrames ? 1000 * vrWaitSeconds / vrTimedFrames : 0.);
    vrWaitSeconds = vrFrameSeconds = 0;
    vrTimedFrames = 0;
  }
}

// While the headset shows the game, the desktop window is optional: a
// compositor throttles hidden or covered windows, and a blocking Present
// would then slow the whole game. Skip it and only submit the frame's work.
static bool vrSkipPresent(IDirect3DDevice9 *d) {
  if (!vrSession || !supported || vrConfig.desktopMirror || !vrImages.ready ||
      !vrHostConnected())
    return false;
  if (!vrImages.flush && FAILED(d->CreateQuery(D3DQUERYTYPE_EVENT, &vrImages.flush)))
    return false;
  vrImages.flush->Issue(D3DISSUE_END);
  BOOL done = FALSE;
  vrImages.flush->GetData(&done, sizeof(done), D3DGETDATA_FLUSH);
  return true;
}

// Pace the game to the headset: wait for the host's next request.
static void vrAfterPresent() {
  if (!vrSession || !supported)
    return;
  vrSuperviseHost();
  if (!vrHostConnected() || !vrImages.ready) {
    double deadline = vrFallbackPacer.next(nowSeconds(), 90);
    while (nowSeconds() < deadline - .002)
      Sleep(1);
    return;
  }
  double waitStart = nowSeconds(), limit = waitStart + .025;
  for (unsigned spins = 0;; ++spins) {
    vrPollFences();
    auto *slots = vrChannel.shared->slot;
    if (slots[0].state == gurumin::vr::SlotState::Requested ||
        slots[1].state == gurumin::vr::SlotState::Requested || !vrHostConnected() ||
        nowSeconds() >= limit)
      break;
    // Steam Frame: sleep instead of spinning; each spin costs a syscall under
    // x86 emulation and a whole core on a battery headset. Elsewhere keep the
    // low-latency spin that PC runtimes were verified with.
    if (steamFrame() && spins >= 50)
      Sleep(1);
    else {
      Sleep(0);
      YieldProcessor();
    }
  }
  double now = nowSeconds();
  if (vrLastPresentTime > 0 && now - vrLastPresentTime < .5) {
    vrWaitSeconds += now - waitStart;
    vrFrameSeconds += now - vrLastPresentTime;
    ++vrTimedFrames;
  }
  vrLastPresentTime = now;
}

// Before the native input poll: neutral values. A pad that went to sleep makes
// the poll return without writing, and its XInput path never writes the POV
// hat, so last poll's VR buttons would stay down.
static void vrInputNeutral(int *state) {
  if (!vrSession || !state)
    return;
  for (int i = 0; i < 6; ++i)
    state[i] = 0x8000;
  state[8] = -1; // POV hat centred
  memset(reinterpret_cast<unsigned char *>(state) + 0x30, 0, 12);
}
// Native input poll (RVA 0x3ae330) DIJOYSTATE: overlay VR controllers as an
// Xbox pad, detect the both-sticks recenter chord, claim the right stick.
static void vrInputOverlay(int *state) {
  using namespace gurumin::vr;
  if (!vrSession || !state || !vrChannel.shared)
    return;
  // While the host holds the lock the last sample stands: held buttons must
  // not read as released for a poll.
  static Input input;
  {
    Lock lock(vrChannel, 0);
    if (lock)
      input = vrChannel.shared->latest;
  }
  ULONGLONG now = GetTickCount64();
  bool fresh = vrHostConnected() && input.focused && now >= input.tickMs &&
               now - input.tickMs < 200;
  auto *bytes = reinterpret_cast<unsigned char *>(state) + 0x30;
  float px = (state[3] - 0x8000) / 32767.f, py = -(state[4] - 0x8000) / 32767.f;
  float length = std::hypot(px, py);
  if (length > .25f && std::isfinite(length)) {
    vrPadRight[0] = std::clamp(px, -1.f, 1.f);
    vrPadRight[1] = std::clamp(py, -1.f, 1.f);
  } else
    vrPadRight[0] = vrPadRight[1] = 0;
  auto axis = [](float value) {
    return int(std::clamp(0x8000 + std::lround(value * 32767.f), 0L, 0xffffL));
  };
  if (fresh) {
    float lx = input.stick[0][0], ly = input.stick[0][1];
    float native = std::hypot((state[0] - 0x8000) / 32767.f, (state[1] - 0x8000) / 32767.f);
    if (std::hypot(lx, ly) > std::max(.15f, native)) {
      state[0] = axis(lx);
      state[1] = axis(-ly);
    }
    // The flat world map is the game's own view: the right stick is its own.
    if (vrFlatScene() && std::hypot(input.stick[1][0], input.stick[1][1]) > .15f) {
      state[3] = axis(input.stick[1][0]);
      state[4] = axis(-input.stick[1][1]);
    }
    float lt = input.trigger[0], rt = input.trigger[1];
    if (lt > .05f || rt > .05f)
      state[2] = int(std::clamp(0x8000L + std::lround((lt - rt) * 255.f) * 0x80L, 0L, 0xffffL));
    auto press = [&](int index, bool down) {
      if (down)
        bytes[index] = 0x80;
    };
    press(0, input.buttons[1] & Primary);
    press(1, input.buttons[1] & Secondary);
    if (!settingsOverlayBlocksGame())
      vrTextInputEscape(input.buttons[1] & Secondary);
    press(2, input.buttons[0] & Primary);
    press(3, input.buttons[0] & Secondary);
    // LB presses the attack's pad button (A unless rebound in the launcher);
    // an attack bound to an axis leaves LB as it is.
    int attack = game<int>(vrconst::PadAttack);
    bool lbAttacks = vrConfig.leftBumperAttack && attack >= 9 && attack <= 20;
    press(lbAttacks ? attack - 9 : 4, input.squeeze[0] > .6f);
    press(5, input.squeeze[1] > .6f);
    press(6, input.buttons[1] & Menu);
    press(7, input.buttons[0] & Menu);
    press(8, input.buttons[0] & Thumb);
    press(9, input.buttons[1] & Thumb);
    press(10, lt > .5f);
    press(11, rt > .5f);
    // Full-layout profiles (Steam Frame) name X / Y / Start / Back and a D-pad.
    uint32_t any = input.buttons[0] | input.buttons[1];
    press(2, any & ButtonX);
    press(3, any & ButtonY);
    press(6, any & Back);
    press(7, any & Start);
    int dx = (any & DpadRight ? 1 : 0) - (any & DpadLeft ? 1 : 0);
    int dy = (any & DpadUp ? 1 : 0) - (any & DpadDown ? 1 : 0);
    if (dx || dy) {
      // DIJOYSTATE POV hat (offset 0x20), hundredths of a degree clockwise from up.
      static const int pov[3][3] = {{22500, 18000, 13500}, {27000, -1, 9000},
                                    {31500, 0, 4500}};
      state[8] = pov[dy + 1][dx + 1];
    }
    vrLastInputTick = GetTickCount64();
  }
  int guard = game<int>(vrconst::PadGuard);
  vrGuardHeld = guard >= 9 && guard <= 20 && (bytes[guard - 9] & 0x80);
  bool left = bytes[8] & 0x80, right = bytes[9] & 0x80;
  if (!settingsOverlayUsesVrChord()) {
    if (left && right && !vrChord) {
      vrChord = true;
      vrRecenterRequested = true;
    }
    if (vrChord) {
      bytes[8] = bytes[9] = 0;
      if (!left && !right)
        vrChord = false;
    }
  }
  if (vrHostConnected() && vrImages.ready && !vrFlatScene()) {
    state[3] = 0x8000;
    state[4] = 0x8000;
  }
}

// Native movement converter (RVA 0x32cb60 from 0x21d499): left stick moves
// Parin relative to where the head looks.
static bool vrMovement(uintptr_t caller, float stickX, float stickY, float *outX,
                       float *outY) {
  if (vrSession && caller == 0x21d499 && (stickX != 0 || stickY != 0)) {
    vrMoveTime = nowSeconds();
    // +y forward: mostly backward input.
    vrMoveBack = stickY < -.5f && std::fabs(stickX) < -stickY;
  }
  if (!vrSession || caller != 0x21d499 || !vrHeadValid || !vrRig.recentered ||
      !vrHostConnected() || (stickX == 0 && stickY == 0) ||
      game<int>(vrconst::MenuOpen) || vrFlatScene() ||
      !cameraMovementOutputsIndependent(outX, outY))
    return false;
  float gx, gy;
  if (!vrRig.gaze(vrLastHead, gx, gy))
    return false;
  float eye[3] = {0, 0, 0}, target[3] = {gx, gy, 0}, x, y;
  if (!gurumin::cameraRelativeMovement(eye, target, stickX, stickY, x, y))
    return false;
  *outX = x;
  *outY = y;
  return true;
}

// First person: Parin's head would block the eyes, so it is left out of the
// eye views; her shadow is drawn from the light and stays. Her model files
// (3ddata/char02*.it3) name the body mesh char02b.lwo (the actor's model
// root), the head char02bh.lwo or char02ch.lwo and the face meshes
// face_char02b*.lwo; the head hangs off the skeleton (Bip01 ... Bip01 Head), a
// sibling of the body, together with some costumes' head accessories. The
// drill (char02-d.it3: char02-d, charbase0-2, drill_gear*, scop-pt;
// char02-z.it3: drill1z.lwo) hangs off her right hand. A culled node still
// draws its children (0x352d01 -> 0x353056), so hiding a node never hides
// what hangs below it.
static bool vrHidesPlayer() {
  return vrPass && vrFirstPersonActive && vrConfig.firstPersonHide > 0;
}
static bool vrNodeName(const char *node) { return node && memchr(node, 0, 64); }
static bool vrPlayerHeadName(const char *node) {
  if (!vrNodeName(node))
    return false;
  if (!strncmp(node, "face_char02", 11))
    return true;
  if (!strncmp(node, "char02", 6) && node[6] && !strcmp(node + 7, "h.lwo"))
    return true;
  for (const char *accessory : {"chinaribon.lwo", "nursecap.lwo", "yajinmimi.lwo", "suieibou.lwo"})
    if (!strcmp(node, accessory))
      return true;
  return false;
}
static bool vrDrillName(const char *node) {
  if (!vrNodeName(node))
    return false;
  return !strncmp(node, "char02-", 7) || !strncmp(node, "charbase", 8) ||
         !strncmp(node, "drill", 5) || !strcmp(node, "scop-pt");
}
// Parin's own meshes outside the body subtree: costume parts named after her
// model (char02...) and a costume tail (...sippo.lwo).
static bool vrPlayerMeshName(const char *node) {
  if (!vrNodeName(node))
    return false;
  size_t length = strlen(node);
  return (!strncmp(node, "char02", 6) && node[6] != '-') ||
         (length > 9 && !strcmp(node + length - 9, "sippo.lwo"));
}
// Worn equipment (3ddata/EEQ_*.it3: hats, goggles, masks), told apart from the
// same model elsewhere (a shop shelf) by being on Parin: its node's world
// position (row-vector world matrix at +0x24c) is within her body.
// A node's world position relative to Parin's feet: horizontal distance and
// height above them.
static bool vrNodeFromPlayer(const char *node, float &horizontal, float &height) {
  // A node being drawn is a whole game node (0x1800+ bytes); no syscall.
  if (!node)
    return false;
  auto world = reinterpret_cast<const float *>(node + 0x24c);
  gurumin::vr::Vec3 feet = vrGameVector(vrconst::PlayerPosition);
  horizontal = std::hypot(world[12] - feet.x, world[13] - feet.y);
  height = world[14] - feet.z;
  return std::isfinite(horizontal) && std::isfinite(height);
}
static bool vrPlayerEquipment(const char *node) {
  if (!vrNodeName(node) || (strncmp(node, "EEQ", 3) && strncmp(node, "EQQ", 3) &&
                            _strnicmp(node, "EQ_", 3)))
    return false;
  // A skinned part's node can sit at her feet (eq_000.lwo, the goggles).
  float horizontal, height;
  return vrNodeFromPlayer(node, horizontal, height) && horizontal < 80 && height > -40 &&
         height < 250;
}
static const char *vrNodeParent(const char *node);
// Anything hanging below a head bone (Bip01 Head, head-root, bone-head-root,
// Bone_head, helmet) on Parin: worn hats and goggles follow her head bone.
// Skinned parts keep their node at her feet, so only the distance counts; the
// tight radius keeps a nearby character's head out.
static bool vrPlayerHeadAttachment(const char *node) {
  // Character meshes (char13:Layer3 ...) belong to whoever stands that close;
  // Parin's own are matched by name.
  if (vrNodeName(node) && (!strncmp(node, "char", 4) || !strncmp(node, "face_", 5)))
    return false;
  float horizontal, height;
  if (!vrNodeFromPlayer(node, horizontal, height) || horizontal > 45 || height < -40 ||
      height > 250)
    return false;
  const char *walk = vrNodeParent(node);
  for (unsigned depth = 0; walk && depth < 16; ++depth, walk = vrNodeParent(walk))
    if (vrNodeName(walk) && (!strcmp(walk, "Bip01 Head") || !strcmp(walk, "head-root") ||
                             !strcmp(walk, "bone-head-root") || !strcmp(walk, "Bone_head") ||
                             !strcmp(walk, "helmet")))
      return true;
  return false;
}
// Memoised per frame: the parent walks check readability with a syscall.
struct VrNodeMemo {
  std::unordered_map<const char *, bool> known;
  unsigned frame = ~0u;
  const char *root = nullptr;
  void begin(const char *currentRoot) {
    if (frame != frames || root != currentRoot) {
      known.clear();
      frame = frames;
      root = currentRoot;
    }
  }
};
static const char *vrNodeParent(const char *node) {
  if (!readableRange(node + vrconst::ModelParent, sizeof(char *)))
    return nullptr;
  return *reinterpret_cast<const char *const *>(node + vrconst::ModelParent);
}
static bool vrPlayerNode(const char *node) {
  auto root = game<const char *>(vrconst::PlayerModel);
  if (!node || !root)
    return false;
  static VrNodeMemo memo;
  memo.begin(root);
  auto found = memo.known.find(node);
  if (found != memo.known.end())
    return found->second;
  bool member = false;
  const char *walk = node;
  for (unsigned depth = 0; walk && depth < 64; ++depth) {
    if (walk == root) {
      member = true;
      break;
    }
    auto cached = memo.known.find(walk);
    if (cached != memo.known.end()) {
      member = cached->second;
      break;
    }
    walk = vrNodeParent(walk);
  }
  memo.known[node] = member;
  return member;
}
// The drill and everything hanging below one of its nodes.
static bool vrDrillNode(const char *node) {
  static VrNodeMemo memo;
  memo.begin(nullptr);
  auto found = memo.known.find(node);
  if (found != memo.known.end())
    return found->second;
  bool drill = false;
  const char *walk = node;
  for (unsigned depth = 0; walk && depth < 64 && !drill; ++depth) {
    drill = vrDrillName(walk);
    if (!drill)
      walk = vrNodeParent(walk);
  }
  memo.known[node] = drill;
  return drill;
}
// Whether a model node is hidden in first person: the head (mode 1), or all
// of Parin but her drill (mode 2).
static bool vrHiddenPlayerNode(const char *node) {
  if (!vrNodeName(node))
    return false;
  bool hidden = vrPlayerHeadName(node) || vrPlayerEquipment(node) ||
                vrPlayerHeadAttachment(node);
  if (!hidden && vrConfig.firstPersonHide >= 2)
    hidden = (vrPlayerMeshName(node) || vrPlayerNode(node)) && !vrDrillNode(node);
  return hidden;
}
// Scene draw of the current model node (shader draw 0x380150), as a backstop
// for nodes that skip the per-node cull.
static bool vrHidePlayerDraw(const float *view) {
  return vrHidesPlayer() && !shadowCasterDepth && modelOwner && visibleSceneView(view) &&
         vrHiddenPlayerNode(modelOwner);
}

// View culling (RVA 0x375320): test scene objects against the eyes.
using VrCullFn = int(__cdecl *)(const float *, const float *, float);
static VrCullFn vrNativeCull;
// The native test ignores the radius of an object whose centre is behind the
// eye: a large piece of scenery centred beside or behind the head vanished
// while part of it was in view. Close to the scenery in VR that is common, so
// an exact sphere test against the eye frustum can also keep it.
static int vrEyeVisible(const float *center, const float *vp, float radius) {
  return vrNativeCull(center, vp, radius) || gurumin::vr::sphereInFrustum(vp, center, radius);
}
static int __cdecl vrCullHook(const float *center, const float *vp, float radius) {
  if (!vrSession || !vrLastEyesValid || !vrSceneMatrix(vp))
    return vrNativeCull(center, vp, radius);
  // The per-node cull of the three model draws (0x350a50, 0x351530,
  // 0x3528b0) tests the node being drawn: report Parin's nodes as outside the
  // view, the same native path as when she is off screen.
  uintptr_t caller = steamRva(uintptr_t(__builtin_return_address(0)));
  if (vrPass && (caller == 0x350e78 || caller == 0x351a7f || caller == 0x352cfc)) {
    // The ghost can be visible when the player is behind either eye.
    // Keep the same nodes for both eyes and hide the live body at draw time.
    if (ghostEnabled() && modelOwner && ghostPlayerNode(modelOwner))
      return 1;
    if (vrHidesPlayer() && vrHiddenPlayerNode(modelOwner))
      return 0;
  }
  bool alt = vrAlternateMatrix(vp);
  int region = vrPass ? vrCurrentRegion() : -1;
  if (region >= 0)
    return vrEyeVisible(center, alt ? vrRegions[region].cullAlt : vrRegions[region].cull,
                        radius);
  for (int eye = 0; eye < 2; ++eye)
    if (vrEyeVisible(center, alt ? vrLastEyeAlt[eye] : vrLastEye[eye], radius))
      return 1;
  // Outside the eye pass (per-tick actor updates) keep native visibility too.
  return vrPass ? 0 : vrNativeCull(center, vp, radius);
}

// Zone visibility follows the native look-at point. Draw-only gates are
// opened in VR so every map zone renders; the zone table itself (also read by
// collision) is untouched.
struct VrPatch {
  uintptr_t rva;
  unsigned char original[6], replacement[6];
  unsigned length;
};
// Byte-verified code patches: all or nothing per group.
template <size_t N> static bool vrApplyPatches(const VrPatch (&patches)[N], const char *name) {
  for (const auto &p : patches)
    if (memcmp(reinterpret_cast<void *>(gameAddress(p.rva)), p.original, p.length)) {
      log("VR %s patch RVA=%lx unexpected; left native", name, (unsigned long)p.rva);
      return false;
    }
  for (const auto &p : patches) {
    auto target = reinterpret_cast<void *>(gameAddress(p.rva));
    DWORD old;
    if (!VirtualProtect(target, p.length, PAGE_EXECUTE_READWRITE, &old))
      continue;
    memcpy(target, p.replacement, p.length);
    DWORD unused;
    VirtualProtect(target, p.length, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), target, p.length);
  }
  return true;
}

static void vrPatchZones() {
  static const VrPatch patches[] = {
      {0x350ae6, {0x74, 0x9e}, {0x90, 0x90}, 2},
      {0x35170e, {0x74, 0x9b}, {0x90, 0x90}, 2},
      {0x351f4b, {0x74, 0xc8}, {0x90, 0x90}, 2},
      {0x352946, {0x75, 0x14}, {0xeb, 0x14}, 2},
      {0x1dcf3f, {0x0f, 0x84, 0xf0, 0x01, 0x00, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90}, 6},
  };
  if (vrApplyPatches(patches, "zone gate"))
    log("VR zone draw gates opened");
}

// Chunked map meshes (node flag 0x10, drawn by 0x399880 from 0x352076) keep
// a chunk only if one of three points of its box lies within acos(0.85) = 32
// degrees of the camera direction, seen from 300 units behind the camera
// (per-frame copies 0x1dffed8/0x1e00ee8). That cone covers the flat view
// but not a headset's, so scenery at the sides of the eyes dropped out. The
// three loads of the shared 0.85 constant (RVA 0x44dbdc) read this instead:
// every chunk is kept, the frustum clips the rest. The main shaded mesh draw
// 0x380150 makes the same test for its chunks from 800 units behind the
// camera (loads at 0x389508, 0x3895f7, 0x3896e2): scenery at the edge of the
// eyes turned to sky there too.
static float vrCellConeCosine = -2;
static bool vrPatchCone(const uintptr_t (&sites)[3], const char *name) {
  const unsigned char opcode[4] = {0xf3, 0x0f, 0x10, 0x05}; // movss xmm0, [imm32]
  for (uintptr_t rva : sites) {
    auto at = reinterpret_cast<unsigned char *>(gameAddress(rva));
    uint32_t address;
    memcpy(&address, at + 4, 4);
    if (memcmp(at, opcode, 4) || address != uint32_t(gameAddress(0x44dbdc))) {
      log("VR %s cone RVA=%lx unexpected; left native", name, (unsigned long)rva);
      return false;
    }
  }
  uint32_t ours = uint32_t(reinterpret_cast<uintptr_t>(&vrCellConeCosine));
  for (uintptr_t rva : sites) {
    auto at = reinterpret_cast<unsigned char *>(gameAddress(rva)) + 4;
    DWORD old;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old))
      continue;
    memcpy(at, &ours, 4);
    DWORD unused;
    VirtualProtect(at, 4, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
  }
  log("VR %s cone opened", name);
  return true;
}
static void vrPatchCellCone() {
  static const uintptr_t chunks[] = {0x39a15b, 0x39a237, 0x39a30f},
                         shaded[] = {0x389508, 0x3895f7, 0x3896e2};
  vrPatchCone(chunks, "map chunk");
  vrPatchCone(shaded, "shaded mesh");
}

// The chunked map mesh draw 0x399880 (thiscall: world, view-projection and
// eleven more arguments, ret 0x34) builds its shader constants from the VP it
// is given and draws directly, so in single-pass stereo it ran once over both
// eye regions. It runs once per eye region with that eye's matrix instead.
using VrChunkDrawFn = void(__fastcall *)(void *, void *, const float *, const float *, uint32_t,
                                         uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                         uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
static VrChunkDrawFn vrNativeChunkDraw;
static void __fastcall vrChunkDrawHook(void *obj, void *edx, const float *world, const float *vp,
                                       uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6,
                                       uint32_t a7, uint32_t a8, uint32_t a9, uint32_t a10,
                                       uint32_t a11, uint32_t a12, uint32_t a13) {
  auto once = [&](const float *matrix) {
    vrNativeChunkDraw(obj, edx, world, matrix, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13);
  };
  if (vrPass && vrSceneMatrix(vp)) {
    if (vrCurrentRegion() >= 0) {
      once(vrRegionMatrix(vrCurrentRegion(), vp));
      return;
    }
    vrEachRegion([&] {
      once(vrRegionMatrix(vrCurrentRegion(), vp));
      return 0u;
    });
    return;
  }
  once(vp);
}

// Without window focus the main loop (0x7a2080) sleeps and the frame
// function (0x60c750) skips its update while the active flag 0x909350 is
// clear. In VR the headset is the display, so always run full frames.
static void vrPatchBackground() {
  static const VrPatch patches[] = {
      {0x3a20c0, {0x75, 0x0f}, {0xeb, 0x0f}, 2},
      {0x20c76a, {0x75, 0x13}, {0xeb, 0x13}, 2},
  };
  if (vrApplyPatches(patches, "background"))
    log("VR keeps running without window focus");
}

// Water reflection (0x1dcea0, inside the scene pass): the scene's reflected
// geometry is drawn in place with the main view mirrored about the water
// plane (0x1c9750). Run it once per eye so each mirrors its own view
// (display.cpp reflectionMatrixHook); drawn once, both eyes showed the flat
// camera's reflection at different places.
using VrReflectionFn = unsigned(__cdecl *)(void *, int);
static VrReflectionFn vrNativeReflection;
static unsigned __cdecl vrReflectionHook(void *list, int count) {
  if (vrPass && vrCurrentRegion() < 0 && vrRegionCount > 0)
    return vrEachRegion([&] { return vrNativeReflection(list, count); });
  return vrNativeReflection(list, count);
}

static void vrInstallHooks() {
  static bool installed;
  if (installed || !supported || !nativeHooksInstalled)
    return;
  installed = true;
  auto target = reinterpret_cast<void *>(gameAddress(0x375320));
  auto status = MH_CreateHook(target, reinterpret_cast<void *>(vrCullHook),
                              reinterpret_cast<void **>(&vrNativeCull));
  if (status == MH_OK)
    status = MH_EnableHook(target);
  log("VR cull hook status=%d", status);
  if (vrConfig.rig.firstPerson) {
    actor_update::beforeUpdate = vrBeforeActorUpdate;
    log("VR first-person facing hook: %s", actor_update::install() ? "on" : "failed");
  }
  if (vrConfig.drawAllZones) {
    vrPatchZones();
    vrPatchCellCone();
  }
  auto chunks = reinterpret_cast<void *>(gameAddress(0x399880));
  status = MH_CreateHook(chunks, reinterpret_cast<void *>(vrChunkDrawHook),
                         reinterpret_cast<void **>(&vrNativeChunkDraw));
  if (status == MH_OK)
    status = MH_EnableHook(chunks);
  log("VR map chunk draw hook status=%d", status);
  // The Steam on-screen keyboard and the waits before it exist only in the
  // Steam build.
  if (game_build::steam()) {
    auto text = reinterpret_cast<void *>(gameAddress(0x246a90));
    status = MH_CreateHook(text, reinterpret_cast<void *>(vrTextInputHook),
                           reinterpret_cast<void **>(&vrNativeTextInput));
    if (status == MH_OK)
      status = MH_EnableHook(text);
    log("VR Steam keyboard hook status=%d", status);
    // Before opening the keyboard the name screen and the password prompt spin
    // without drawing until the pad reports nothing held (0x22e5a6..0x22e5be,
    // 0x1eafc0..0x1eafd8), which the VR pad may never do. Ask once instead.
    static const VrPatch nameWait[] = {{0x22e5be, {0x75, 0xe6}, {0x90, 0x90}, 2},
                                       {0x1eafd8, {0x75, 0xe6}, {0x90, 0x90}, 2}};
    log("VR name screen wait %s",
        vrApplyPatches(nameWait, "name screen wait") ? "removed" : "left native");
  }
  auto reflection = reinterpret_cast<void *>(gameAddress(0x1dcea0));
  status = MH_CreateHook(reflection, reinterpret_cast<void *>(vrReflectionHook),
                         reinterpret_cast<void **>(&vrNativeReflection));
  if (status == MH_OK)
    status = MH_EnableHook(reflection);
  log("VR water reflection hook status=%d", status);

  vrPatchBackground();
}
