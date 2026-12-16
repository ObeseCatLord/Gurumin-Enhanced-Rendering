// In-game settings overlay: F9 (or both stick clicks) opens a panel over the
// game with the settings that apply at once. While it is open the game sees
// neither the keyboard nor the pad; Save writes the shown settings to
// GuruminModern.ini. Settings that need a restart stay in the launcher.
#include "settings_overlay_menu.hpp"
#include "overlay_image.hpp"
#include <functional>
#include <memory>

namespace settings_overlay {
struct Item {
  const char *label;
  std::vector<gurumin::OverlayChoice> choices; // empty for an action row
  std::function<int()> get;
  std::function<void(int)> set; // the new value, or for an action row: run it
  const char *iniKey;           // nullptr for an action row
  std::function<const char *()> iniText; // saved instead of the number when set
};
static std::vector<Item> items;
static bool open, draining, installed, padHooked, dirty = true;
static double vrChordSince = -1;
static bool vrChordHeld;
static int selected;
static const char *status = "";
static double statusUntil;
static gurumin::HeldKey keyUp, keyDown, keyLeft, keyRight, keyAccept, keyClose, keyToggle;
static int padSnapshot[0x50 / 4];
static double padSnapshotAt = -1;
static IDirect3DTexture9 *panel;
static IDirect3DDevice9 *panelDevice;
static UINT panelWidth, panelHeight;

using GetAsyncKeyStateFn = SHORT(WINAPI *)(int);
using GetKeyStateFn = SHORT(WINAPI *)(int);
using GetKeyboardStateFn = BOOL(WINAPI *)(PBYTE);
static GetAsyncKeyStateFn originalGetAsyncKeyState = GetAsyncKeyState;
static GetKeyStateFn originalGetKeyState;
static GetKeyboardStateFn originalGetKeyboardState;

static bool blockingGame() { return open || draining; }
static SHORT WINAPI getAsyncKeyStateHook(int key) {
  return blockingGame() ? 0 : originalGetAsyncKeyState(key);
}
static SHORT WINAPI getKeyStateHook(int key) {
  return blockingGame() ? 0 : originalGetKeyState(key);
}
static BOOL WINAPI getKeyboardStateHook(PBYTE keys) {
  BOOL result = originalGetKeyboardState(keys);
  if (result && keys && blockingGame())
    memset(keys, 0, 256);
  return result;
}

template <class Field> static Item choiceItem(const char *label, const char *iniKey, Field &field,
                                              std::vector<gurumin::OverlayChoice> choices) {
  return {label, std::move(choices), [&field] { return int(field); },
          [&field](int value) { field = static_cast<Field>(value); }, iniKey, {}};
}
static void save() {
  bool ok = updateModernIni([](const char *temp) {
    for (const auto &item : items)
      if (item.iniKey) {
        char text[16];
        snprintf(text, sizeof(text), "%d", item.get());
        const char *value = item.iniText ? item.iniText() : text;
        if (!WritePrivateProfileStringA("GuruminModern", item.iniKey, value, temp))
          return false;
      }
    return true;
  });
  status = ok ? "Saved to GuruminModern.ini" : "Could not save";
  log("Settings overlay: save ok=%d", ok);
}
// A language row: the value is the place in the installed packs, 0 = English.
// Voices are files opened per line, so they change at once; the text language
// is saved here and used from the next start (applyReplacementFiles).
static void addLanguageItem(const char *label, const char *iniKey, char (&language)[32],
                            const char *part, bool appliesNow) {
  auto names = std::make_shared<std::vector<std::string>>(installedLanguages(part));
  if (names->empty())
    return;
  std::vector<gurumin::OverlayChoice> choices{{0, "English"}};
  for (size_t i = 0; i < names->size(); ++i)
    choices.push_back({int(i) + 1, (*names)[i].c_str()});
  auto get = [names, &language] {
    for (size_t i = 0; i < names->size(); ++i)
      if (gurumin::sameNoCase((*names)[i].c_str(), language))
        return int(i) + 1;
    return 0;
  };
  auto set = [names, &language, appliesNow](int value) {
    snprintf(language, sizeof(language), "%s",
             value > 0 && value <= int(names->size()) ? (*names)[size_t(value - 1)].c_str()
                                                      : gurumin::GameLanguage);
    if (appliesNow)
      applyReplacementFiles(modernSettings, false);
  };
  items.push_back({label, std::move(choices), get, set, iniKey, [&language] { return language; }});
}
static bool toggleProgress;
static void buildItems() {
  using C = std::vector<gurumin::OverlayChoice>;
  auto &s = modernSettings;
  items.push_back(choiceItem("Anti-aliasing", "AntiAliasing", s.antiAliasing,
                             C{{0, "Native"}, {1, "FXAA - Low"}, {2, "FXAA - High"}}));
  items.push_back(choiceItem("Shadow edges", "ShadowSoftness", s.shadowSoftness,
                             C{{0, "Sharp"}, {1, "Soft"}, {2, "Softer"}}));
  C filtering{{1, "Native filtering"}, {0, "Nearest (pixelated)"}};
  items.push_back(choiceItem("UI textures", "UIFiltering", s.uiFiltering, filtering));
  items.push_back(choiceItem("World textures", "WorldFiltering", s.worldFiltering, filtering));
  if (sharp_text::installed) {
    C sizes;
    static char sizeNames[sizeof(gurumin::SharpTextSizes) / sizeof(int)][8];
    for (size_t i = 0; i < sizeof(gurumin::SharpTextSizes) / sizeof(int); ++i) {
      snprintf(sizeNames[i], sizeof(sizeNames[i]), "%d%%", gurumin::SharpTextSizes[i]);
      sizes.push_back({gurumin::SharpTextSizes[i], sizeNames[i]});
    }
    items.push_back(choiceItem("Text size (new text)", "SharpTextSize", s.sharpTextSize, sizes));
    items.push_back(choiceItem("Text edge (new text)", "SharpTextEdge", s.sharpTextEdge,
                               C{{0, "None"}, {1, "Outline"}, {2, "Drop shadow"}}));
  }
  if (cameraHooksActive && !vrSession) {
    items.push_back(choiceItem("Free camera", "FreeCamera", s.freeCamera, C{{1, "On"}, {0, "Off"}}));
    items.push_back(choiceItem("Free camera in towns", "CameraOutOfTownOnly", s.cameraOutOfTownOnly,
                               C{{0, "Yes"}, {1, "No"}}));
    items.push_back(choiceItem("Invert camera up/down", "InvertCameraY", s.invertY,
                               C{{0, "Off"}, {1, "On"}}));
  }
  items.push_back(choiceItem("Speedrun timer", "SpeedrunTimer", s.speedrunTimer,
                             C{{gurumin::SpeedrunTimerOff, "Off"},
                               {gurumin::SpeedrunTimerShown, "On screen"},
                               {gurumin::SpeedrunTimerHidden, "Hidden (LiveSplit)"}}));
  items.push_back(choiceItem("Ghost Parin", "GhostParin", s.ghostParin,
                             C{{gurumin::GhostOff, "Off"}, {gurumin::GhostWholeRun, "Whole run"},
                               {gurumin::GhostEachArea, "Each area"}}));
  items.push_back(choiceItem("Collection tracker", "CollectionTracker", s.collectionTracker,
                             C{{gurumin::CollectionOff, "Off"},
                               {gurumin::CollectionAtAreaEntry, "At area entry"},
                               {gurumin::CollectionAlways, "Always"}}));
  items.push_back(choiceItem("Play statistics", "PlayStatistics", s.playStatistics,
                             C{{0, "Off"}, {1, "Count"}}));
  if (vrSession)
    items.push_back({"Show / hide progress", {}, [] { return 0; }, [](int) {
      if (modernSettings.collectionTracker || modernSettings.playStatistics) {
        toggleProgress = true;
        open = false;
      } else
        status = "Enable collection or play statistics first";
    }, nullptr, {}});
  items.push_back(choiceItem("Rank meter", "RankMeter", s.rankMeter,
                             C{{gurumin::RankMeterOff, "Off"}, {gurumin::RankMeterOn, "In dungeon runs"}}));
  items.push_back(choiceItem("Parin's size", "ParinSize", s.parinSize,
                             C{{gurumin::ParinSizeNormal, "Normal"}, {gurumin::ParinSizeTiny, "Tiny"},
                               {gurumin::ParinSizeGiant, "Giant"}}));
  items.push_back(choiceItem("Gravity", "Gravity", s.gravity,
                             C{{gurumin::GravityNormal, "Normal"}, {gurumin::GravityLow, "Low"},
                               {gurumin::GravityMoon, "Moon"}}));
  items.push_back(choiceItem("One-hit kills", "OneHitKills", s.oneHitKills, C{{0, "Off"}, {1, "On"}}));
  items.push_back(choiceItem("Randomizer", "Randomizer", s.randomizer,
                             C{{gurumin::RandomizerOff, "Off"}, {gurumin::RandomizerOn, "On"}}));
  items.push_back(choiceItem("Damage taken", "DamageTaken", s.damageTaken,
                             C{{gurumin::DamageTakenNormal, "Normal"},
                               {gurumin::DamageTakenDouble, "Double"},
                               {gurumin::DamageTakenOneHit, "One hit"}}));
  addLanguageItem("Voices", "VoiceLanguage", s.voiceLanguage, "voices", true);
  addLanguageItem("Text (after a restart)", "TextLanguage", s.textLanguage, "text", false);
  items.push_back({"Save as defaults", {}, [] { return 0; }, [](int) { save(); }, nullptr, {}});
  items.push_back({"Close", {}, [] { return 0; }, [](int) { open = false; }, nullptr, {}});
}
static void install() {
  if (installed || !supported)
    return;
  installed = true;
  buildItems();
  const char *names[] = {"GetAsyncKeyState", "GetKeyState", "GetKeyboardState"};
  void *hooks[] = {reinterpret_cast<void *>(getAsyncKeyStateHook),
                   reinterpret_cast<void *>(getKeyStateHook),
                   reinterpret_cast<void *>(getKeyboardStateHook)};
  void **originals[] = {reinterpret_cast<void **>(&originalGetAsyncKeyState),
                        reinterpret_cast<void **>(&originalGetKeyState),
                        reinterpret_cast<void **>(&originalGetKeyboardState)};
  void *targets[3]{};
  unsigned created = 0, enabled = 0;
  while (created < 3 && MH_CreateHookApiEx(L"user32", names[created], hooks[created],
                                          originals[created], &targets[created]) == MH_OK)
    ++created;
  if (created == 3)
    while (enabled < 3 && MH_EnableHook(targets[enabled]) == MH_OK)
      ++enabled;
  bool keyboard = enabled == 3;
  if (!keyboard) {
    for (unsigned i = 0; i < enabled; ++i)
      MH_DisableHook(targets[i]);
    for (unsigned i = 0; i < created; ++i)
      MH_RemoveHook(targets[i]);
    originalGetAsyncKeyState = GetAsyncKeyState;
  }
  padHooked = hookPadPoll();
  installed = keyboard || padHooked;
  log("Settings overlay: %u rows, keyboard %s, pad %s", unsigned(items.size()),
      keyboard ? "hooked" : "not hooked", padHooked ? "hooked" : "not hooked");
}
// From the pad poll: remember the pad, and hide it from the game while open.
static void filterPad(int *state) {
  if (!installed || !state)
    return;
  memcpy(padSnapshot, state, sizeof(padSnapshot));
  padSnapshotAt = nowSeconds();
  auto *buttons = reinterpret_cast<unsigned char *>(state) + 0x30;
  if (vrSession && ((buttons[8] && buttons[9]) || vrChordSince >= 0))
    buttons[8] = buttons[9] = 0;
  if (!blockingGame())
    return;
  vrGuardHeld = false;
  for (int i = 0; i < 6; ++i)
    state[i] = 0x8000;
  for (int i = 8; i < 12; ++i)
    state[i] = -1;
  memset(reinterpret_cast<unsigned char *>(state) + 0x30, 0, 32);
}
struct Controls {
  bool up, down, left, right, accept, close, toggle, thumbs, any;
};
static Controls readControls() {
  bool front = GetForegroundWindow() == gameWindow;
  auto key = [&](int vk) { return front && (originalGetAsyncKeyState(vk) & 0x8000) != 0; };
  Controls c{};
  const int *pad = padSnapshotAt >= 0 && nowSeconds() - padSnapshotAt < .2 ? padSnapshot : nullptr;
  auto button = [&](int i) { return pad && (reinterpret_cast<const unsigned char *>(pad)[0x30 + i] & 0x80); };
  unsigned pov = pad ? unsigned(pad[8]) : 0xffffffffu;
  bool povUp = pov == 0 || pov == 4500 || pov == 31500, povDown = pov >= 13500 && pov <= 22500;
  bool povLeft = pov >= 22500 && pov <= 31500, povRight = pov >= 4500 && pov <= 13500;
  c.up = key(VK_UP) || povUp || (pad && pad[1] < 0x3000);
  c.down = key(VK_DOWN) || povDown || (pad && pad[1] > 0xd000);
  c.left = key(VK_LEFT) || povLeft || (pad && pad[0] < 0x3000);
  c.right = key(VK_RIGHT) || povRight || (pad && pad[0] > 0xd000);
  c.accept = key(VK_RETURN) || key(VK_SPACE) || button(0);
  c.close = key(VK_ESCAPE) || button(1);
  c.thumbs = button(8) && button(9);
  c.toggle = key(VK_F9) || (!vrSession && c.thumbs);
  c.any = c.up || c.down || c.left || c.right || c.accept || c.close || c.toggle || button(8) || button(9);
  return c;
}
static void handleInput() {
  double now = nowSeconds();
  Controls c = readControls();
  bool toggled = gurumin::overlayKeyFires(keyToggle, c.toggle, now) && keyToggle.pressedAt == now;
  if (vrSession && padHooked) {
    if (c.thumbs) {
      if (vrChordSince < 0)
        vrChordSince = now;
      if (!vrChordHeld && now - vrChordSince >= .65) {
        vrChordHeld = true;
        toggled = true;
      }
    } else if (vrChordSince >= 0) {
      if (!vrChordHeld && !blockingGame())
        vrRecenterRequested = true;
      vrChordSince = -1;
      vrChordHeld = false;
    }
  }
  if (!open) {
    if (draining && !c.any)
      draining = false;
    if (toggled && !draining) {
      open = true;
      dirty = true;
      status = "";
      log("Settings overlay: opened");
    }
    return;
  }
  bool wasOpen = open;
  int rows = int(items.size());
  if (toggled || (gurumin::overlayKeyFires(keyClose, c.close, now) && keyClose.pressedAt == now))
    open = false;
  if (!open) {
    draining = true;
    log("Settings overlay: closed");
    return;
  }
  if (gurumin::overlayKeyFires(keyUp, c.up, now))
    selected = gurumin::overlayNextRow(selected, -1, rows), dirty = true;
  if (gurumin::overlayKeyFires(keyDown, c.down, now))
    selected = gurumin::overlayNextRow(selected, 1, rows), dirty = true;
  Item &item = items[size_t(selected)];
  int step = gurumin::overlayKeyFires(keyLeft, c.left, now)    ? -1
             : gurumin::overlayKeyFires(keyRight, c.right, now) ? 1
                                                                : 0;
  bool accept = gurumin::overlayKeyFires(keyAccept, c.accept, now) && keyAccept.pressedAt == now;
  if (!item.choices.empty() && (step || accept)) {
    int value = gurumin::overlayNextValue(item.choices, item.get(), step ? step : 1);
    item.set(value);
    log("Settings overlay: %s = %d", item.label, value);
    dirty = true;
  } else if (item.choices.empty() && accept) {
    item.set(0);
    statusUntil = now + 3;
    dirty = true;
  }
  if (wasOpen && !open) {
    draining = true; // until every key that closed it is released
    log("Settings overlay: closed");
  }
}

// The panel as an image: GDI text on an opaque background, then a uniform
// alpha.
static bool renderPanel(IDirect3DDevice9 *device, UINT targetHeight) {
  int fontPixels = std::max(14, int(targetHeight / 36));
  if (vrSession)
    fontPixels = std::min(fontPixels, int(targetHeight * 2 / (3 * (items.size() + 3) + 2)));
  int rowHeight = fontPixels * 3 / 2, margin = fontPixels;
  UINT width = UINT(fontPixels * 26), height = UINT(rowHeight * (int(items.size()) + 3) + margin);
  if (!panel || panelDevice != device || panelWidth != width || panelHeight != height) {
    if (panel)
      panel->Release();
    panel = nullptr;
    if (FAILED(device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &panel,
                                     nullptr))) {
      panel = nullptr;
      return false;
    }
    panelDevice = device;
    panelWidth = width;
    panelHeight = height;
    dirty = true;
  }
  if (!dirty)
    return true;
  HFONT font = CreateFontA(-fontPixels, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
  if (!font)
    return false;
  bool showStatus = status[0] && nowSeconds() < statusUntil;
  bool ok = paintOverlayTexture(panel, width, height, 0xe0, [&](HDC dc) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    auto fill = [&](RECT r, COLORREF color) {
      HBRUSH brush = CreateSolidBrush(color);
      FillRect(dc, &r, brush);
      DeleteObject(brush);
    };
    auto text = [&](int x, int y, const char *s, COLORREF color, UINT align = DT_LEFT) {
      RECT r{x, y, LONG(width) - margin, y + rowHeight};
      SetTextColor(dc, color);
      DrawTextA(dc, s, -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    };
    SetBkMode(dc, TRANSPARENT);
    fill({0, 0, LONG(width), LONG(height)}, RGB(24, 28, 40));
    text(margin, margin / 2, "Gurumin Enhanced Rendering", RGB(255, 214, 120));
    for (size_t i = 0; i < items.size(); ++i) {
      int y = margin / 2 + rowHeight * int(i + 1);
      if (int(i) == selected)
        fill({margin / 2, y, LONG(width) - margin / 2, y + rowHeight}, RGB(70, 84, 120));
      const Item &item = items[i];
      text(margin, y, item.label, RGB(235, 235, 235));
      if (!item.choices.empty()) {
        char value[64];
        snprintf(value, sizeof(value), "<  %s  >",
                 item.choices[gurumin::overlayChoiceIndex(item.choices, item.get())].name);
        text(margin, y, value, RGB(255, 230, 150), DT_RIGHT);
      }
    }
    int footer = margin / 2 + rowHeight * int(items.size() + 1) + margin / 4;
    text(margin, footer, showStatus ? status : "Left/Right: change    A/Enter: select    B/Esc: close",
         RGB(170, 176, 190));
    SelectObject(dc, oldFont);
  });
  DeleteObject(font);
  if (ok)
    dirty = showStatus; // redraw until the status line expires
  return ok;
}
static bool drawPanel(IDirect3DDevice9 *device, IDirect3DSurface9 *hud) {
  return drawOverlayImage(device, hud, [&](UINT targetWidth, UINT targetHeight, OverlayImage &image) {
    if (!renderPanel(device, targetHeight))
      return false;
    image = {panel, panelWidth, panelHeight, (float(targetWidth) - float(panelWidth)) / 2,
             (float(targetHeight) - float(panelHeight)) / 2};
    return true;
  });
}
static bool beforePresent(IDirect3DDevice9 *device, IDirect3DSurface9 *hud) {
  if (!installed)
    return false;
  handleInput();
  bool visible = open && drawPanel(device, hud);
  if (visible && hud && diagnostics) {
    static bool logged;
    if (!logged) {
      log("Settings overlay: drawn into the OpenXR HUD");
      logged = true;
    }
  }
  return visible;
}
} // namespace settings_overlay
