#pragma once
// Unattended tests: when the environment variable GURUMIN_AUTOTEST names a
// script (see autotest_script.hpp), the mod plays it through the game's own
// pad poll, so it needs neither the keyboard nor a window in front, and saves
// frames as PNG next to the script. Nothing here runs without the variable.
#include "autotest_script.hpp"

namespace autotest {
constexpr uintptr_t PadPollRva = 0x3ae330, UseGamepad = 0x1df37c8, XInputModule = 0x1e280d4,
                    DInputDevice = 0x1e280e8, GameMode = 0x620814, MapName = 0x527110;
static gurumin::AutotestScript script;
static std::wstring outputFolder;
static bool active, shotPending, inputHooked;
static size_t current;
static double stepStart = -1, runStart;
static int lastMode = -1;
static std::string lastMap = "-";
static std::string pendingShot;

static void begin() {
  wchar_t path[MAX_PATH];
  DWORD length = GetEnvironmentVariableW(L"GURUMIN_AUTOTEST", path, MAX_PATH);
  if (!length || length >= MAX_PATH)
    return;
  auto source = textures::readFile(path);
  script = gurumin::parseAutotestScript(std::string(source.begin(), source.end()));
  if (!script.error.empty() || script.steps.empty()) {
    log("Autotest: script not usable (%s)", script.error.empty() ? "empty" : script.error.c_str());
    TerminateProcess(GetCurrentProcess(), 2);
    return;
  }
  outputFolder = path;
  outputFolder.resize(outputFolder.find_last_of(L"\\/") + 1);
  active = true;
  log("Autotest: %u steps", unsigned(script.steps.size()));
}

// The game's DIJOYSTATE after its own poll: the script's buttons, left stick
// and D-pad on top.
static void applyInput(int *state) {
  if (!active || !state || current >= script.steps.size() || stepStart < 0)
    return;
  auto input = gurumin::autotestInputAt(script.steps[current], nowSeconds() - stepStart);
  auto *buttons = reinterpret_cast<unsigned char *>(state) + 0x30;
  // Without a pad nothing refreshes the array: start from neutral.
  if (!game<int>(XInputModule) && !game<void *>(DInputDevice)) {
    for (int i = 0; i < 6; ++i)
      state[i] = 0x8000;
    state[8] = -1;
    memset(buttons, 0, 12);
  }
  for (int i = 0; i < 12; ++i)
    if (input.buttons & (1u << i))
      buttons[i] = 0x80;
  auto axis = [](float value) { return int(std::lround(0x8000 + value * 32767.f)); };
  if (input.stick) {
    state[0] = axis(input.x);
    state[1] = axis(-input.y);
  }
}

// The finished frame (back buffer) as PNG.
static bool saveFrame(IDirect3DDevice9 *device, const std::wstring &path) {
  IDirect3DSurface9 *back = nullptr, *plain = nullptr, *memory = nullptr;
  D3DSURFACE_DESC desc{};
  bool ok = SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) &&
            SUCCEEDED(back->GetDesc(&desc)) &&
            (desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8);
  // The frame as the window shows it (scaled down when supersampling).
  if (ok && supersampling::chain) {
    desc.Width = supersampling::windowWidth;
    desc.Height = supersampling::windowHeight;
  }
  ok = ok &&
       SUCCEEDED(device->CreateRenderTarget(desc.Width, desc.Height, desc.Format,
                                            D3DMULTISAMPLE_NONE, 0, FALSE, &plain, nullptr)) &&
       supersampling::scaleBackBuffer(device, plain) &&
            SUCCEEDED(device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                                          D3DPOOL_SYSTEMMEM, &memory, nullptr)) &&
            SUCCEEDED(device->GetRenderTargetData(plain, memory));
  if (ok) {
    D3DLOCKED_RECT rect;
    ok = SUCCEEDED(memory->LockRect(&rect, nullptr, D3DLOCK_READONLY));
    if (ok) {
      std::vector<uint8_t> bgr(size_t(desc.Width) * desc.Height * 3);
      for (UINT y = 0; y < desc.Height; ++y) {
        auto row = static_cast<const uint8_t *>(rect.pBits) + size_t(y) * rect.Pitch;
        for (UINT x = 0; x < desc.Width; ++x)
          memcpy(&bgr[(size_t(y) * desc.Width + x) * 3], row + x * 4, 3);
      }
      memory->UnlockRect();
      ok = textures::writePng(path, int(desc.Width), int(desc.Height), bgr.data(), nullptr);
    }
  }
  for (auto *surface : {memory, plain, back})
    if (surface)
      surface->Release();
  return ok;
}

static void finish() {
  log("Autotest: done after %.1f s", nowSeconds() - runStart);
  if (logFile)
    fflush(logFile);
  TerminateProcess(GetCurrentProcess(), 0);
}

// Once per presented frame: save a requested frame, then advance the script.
static void beforePresent(IDirect3DDevice9 *device) {
  if (!active)
    return;
  game<int>(UseGamepad) = 1;
  double now = nowSeconds();
  if (stepStart < 0) {
    stepStart = runStart = now;
    if (current < script.steps.size())
      log("Autotest: line %d", script.steps[current].line);
  }
  int mode = game<int>(GameMode);
  if (mode != lastMode) {
    log("Autotest: game mode %d at %.1f s", mode, now - runStart);
    lastMode = mode;
  }
  std::string map(reinterpret_cast<const char *>(gameAddress(MapName)), 0,
                  strnlen(reinterpret_cast<const char *>(gameAddress(MapName)), 31));
  if (map != lastMap) {
    log("Autotest: map \"%s\" at %.1f s", map.c_str(), now - runStart);
    lastMap = map;
  }
  if (shotPending) {
    shotPending = false;
    std::wstring name(pendingShot.begin(), pendingShot.end());
    bool saved = saveFrame(device, outputFolder + name + L".png");
    log("Autotest: shot %s %s", pendingShot.c_str(), saved ? "saved" : "failed");
    // Saving stalls the game; the step after the shot starts when it is done.
    now = nowSeconds();
    stepStart = now;
  }
  while (current < script.steps.size()) {
    const auto &step = script.steps[current];
    double elapsed = now - stepStart;
    bool done = elapsed >= gurumin::autotestStepLength(step);
    switch (step.command) {
    case gurumin::AutotestCommand::Shot:
      shotPending = true;
      pendingShot = step.text;
      done = true;
      break;
    case gurumin::AutotestCommand::Log:
      log("Autotest: %s", step.text.c_str());
      done = true;
      break;
    case gurumin::AutotestCommand::UnicodeMenu: {
      // Verified, bounded string fixtures on the supported EN Steam build.
      struct Label { uintptr_t offset; const char *original; const char *example; };
      const Label labels[] = {{0x44a70c, "Continue", "Ma\x85\x40" "ana"},
                              {0x4496f8, "Item List", "\x85\x41" "ber \x85\x42"}};
      bool ok = true;
      for (const auto &label : labels) {
        auto *target = reinterpret_cast<char *>(gameAddress(label.offset));
        size_t length = strlen(label.example) + 1;
        DWORD previous = 0;
        if (memcmp(target, label.original, strlen(label.original) + 1) != 0 ||
            length > strlen(label.original) + 1 ||
            !VirtualProtect(target, length, PAGE_READWRITE, &previous)) {
          ok = false;
          continue;
        }
        memcpy(target, label.example, length);
        DWORD unused;
        VirtualProtect(target, length, previous, &unused);
      }
      log("Autotest: Unicode menu labels applied=%d", ok);
      done = true;
      break;
    }
    case gurumin::AutotestCommand::Quit:
      finish();
      return;
    case gurumin::AutotestCommand::UntilMode:
      if (mode == step.mode) {
        log("Autotest: mode %d after %.1f s", mode, elapsed);
        done = true;
      } else if (done)
        log("Autotest: mode %d not reached in %.0f s (mode %d)", step.mode, step.seconds, mode);
      break;
    case gurumin::AutotestCommand::UntilMap:
      if (!step.text.empty() && map.compare(0, step.text.size(), step.text) == 0) {
        log("Autotest: map %s after %.1f s", map.c_str(), elapsed);
        done = true;
      } else if (done)
        log("Autotest: map %s not reached in %.0f s (map \"%s\")", step.text.c_str(),
            step.seconds, map.c_str());
      break;
    default:
      break;
    }
    if (!done)
      return;
    ++current;
    stepStart = now;
    if (current < script.steps.size())
      log("Autotest: line %d", script.steps[current].line);
    // A shot waits for the next frame, so the frame it saves is a new one.
    if (shotPending)
      return;
  }
  if (current >= script.steps.size() && !shotPending)
    finish();
}

// After the camera hooks: the pad poll is shared with the free camera and VR.
static void install() {
  if (active || !supported)
    return;
  begin();
  if (!active)
    return;
  inputHooked = hookPadPoll();
  log("Autotest: input %s", inputHooked ? "hooked" : "unavailable");
  if (!inputHooked) {
    active = false;
    TerminateProcess(GetCurrentProcess(), 2);
  }
}
} // namespace autotest
