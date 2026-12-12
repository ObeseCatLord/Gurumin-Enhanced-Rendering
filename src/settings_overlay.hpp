// In-game settings overlay: F9 (or both stick clicks) opens a panel over the
// game with the settings that apply at once. While it is open the game sees
// neither the keyboard nor the pad; Save writes the shown settings to
// GuruminModern.ini. Settings that need a restart stay in the launcher.
#include "settings_overlay_menu.hpp"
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
static void buildItems() {
  using C = std::vector<gurumin::OverlayChoice>;
  auto &s = modernSettings;
  if (!vrSession)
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
  HDC dc = CreateCompatibleDC(nullptr);
  BITMAPINFO info{};
  info.bmiHeader = {sizeof(BITMAPINFOHEADER), LONG(width), -LONG(height), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
  void *pixels = nullptr;
  HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0) : nullptr;
  HFONT font = CreateFontA(-fontPixels, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                           OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
  bool ok = dc && bitmap && pixels && font;
  if (ok) {
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap), oldFont = SelectObject(dc, font);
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
    bool showStatus = status[0] && nowSeconds() < statusUntil;
    text(margin, footer, showStatus ? status : "Left/Right: change    A/Enter: select    B/Esc: close",
         RGB(170, 176, 190));
    GdiFlush();
    D3DLOCKED_RECT locked{};
    ok = SUCCEEDED(panel->LockRect(0, &locked, nullptr, 0));
    if (ok) {
      for (UINT y = 0; y < height; ++y) {
        auto source = static_cast<const uint32_t *>(pixels) + size_t(y) * width;
        auto row = reinterpret_cast<uint32_t *>(static_cast<unsigned char *>(locked.pBits) +
                                                size_t(y) * locked.Pitch);
        for (UINT x = 0; x < width; ++x)
          row[x] = 0xe0000000u | (source[x] & 0xffffff);
      }
      panel->UnlockRect(0);
    }
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    dirty = showStatus; // redraw until the status line expires
  }
  if (font)
    DeleteObject(font);
  if (bitmap)
    DeleteObject(bitmap);
  if (dc)
    DeleteDC(dc);
  return ok;
}
static bool drawPanel(IDirect3DDevice9 *device, IDirect3DSurface9 *hud) {
  IDirect3DSurface9 *target = hud, *previousTarget = nullptr;
  D3DSURFACE_DESC desc{};
  D3DVIEWPORT9 previousViewport{};
  if (target)
    target->AddRef();
  else if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &target)))
    return false;
  IDirect3DStateBlock9 *state = nullptr;
  bool ok = false;
  if (SUCCEEDED(target->GetDesc(&desc)) && renderPanel(device, desc.Height) &&
      SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state)) &&
      SUCCEEDED(device->GetViewport(&previousViewport)) &&
      SUCCEEDED(device->GetRenderTarget(0, &previousTarget)) && SUCCEEDED(device->BeginScene())) {
    if (SUCCEEDED(setTarget(device, 0, target))) {
      D3DVIEWPORT9 viewport{0, 0, desc.Width, desc.Height, 0, 1};
      setViewport(device, &viewport);
      device->SetVertexShader(nullptr);
      device->SetPixelShader(nullptr);
      device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
      device->SetRenderState(D3DRS_ZENABLE, FALSE);
      device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
      device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
      device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
      device->SetRenderState(D3DRS_FOGENABLE, FALSE);
      device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
      device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
      device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
      device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
      device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
      device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
      if (hud) {
        // The OpenXR HUD image uses premultiplied RGB and coverage alpha.
        device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
        device->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
        device->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
      }
      device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
      device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
      device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
      device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
      device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
      device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
      device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
      device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
      device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
      setSampler(device, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
      setSampler(device, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
      setSampler(device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
      setSampler(device, 0, D3DSAMP_SRGBTEXTURE, FALSE);
      device->SetTexture(0, panel);
      struct Vertex {
        float x, y, z, rhw, u, v;
      };
      float left = (float(desc.Width) - float(panelWidth)) / 2 - .5f;
      float top = (float(desc.Height) - float(panelHeight)) / 2 - .5f;
      float right = left + float(panelWidth), bottom = top + float(panelHeight);
      Vertex quad[4] = {{left, top, 0, 1, 0, 0},
                        {right, top, 0, 1, 1, 0},
                        {left, bottom, 0, 1, 0, 1},
                        {right, bottom, 0, 1, 1, 1}};
      ok = SUCCEEDED(drawUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex)));
    }
    device->EndScene();
    state->Apply();
    setTarget(device, 0, previousTarget);
    setViewport(device, &previousViewport);
    textures::refreshBinding(device);
  }
  if (previousTarget)
    previousTarget->Release();
  if (state)
    state->Release();
  target->Release();
  return ok;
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
