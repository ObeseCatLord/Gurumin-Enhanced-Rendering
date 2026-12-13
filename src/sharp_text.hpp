// Sharp text: the game's dialogue, menu and subtitle lines drawn with a
// TrueType font at output resolution instead of the 17-texel bitmap font.
//
// The font object (EN VA 0xda747c, made by Font_Init 0x7a1b50) caches 32
// lines. A cache miss rasterizes the line (0x7a2790) into the slot's buffer,
// uploads it to the slot's 640x32 ARGB4444 texture and draws it as one quad
// (0x78ae20, clipped 0x71d180). The hook lets the game do all of that and
// renders the same layout into a texture `scale` times larger; the quad is
// drawn with that texture and the UVs rescaled, so layout never changes.
// Menus draw more lines than the game's 32 slots hold, so the game redraws the
// same lines every frame; finished lines are kept by text and colour (and
// style) and reused, and each is only as wide as its text.
//
// Speech balloons draw the speaker's name in dark brown over four white
// copies one game pixel away (0x5cd4f0). Those copies are halo lines: no edge
// (a black edge on each made a thin stroke inside the halo) and letters grown
// by about a screen pixel so the four copies join as one outline.
#include "sharp_text_layout.hpp"

namespace sharp_text {
constexpr uintptr_t RasterizeRva = 0x3a2790, DrawTextRva = 0x38fd50, ResourceTable = 0x198f6a0,
                    DeviceTextures = 0x1dff508; // 0x7a11e0's cache, 0x200 entries
constexpr int Slots = 32, CellRows = 17, TextureRows = 18, RenderedLines = 128,
              ColumnStep = 32, ColumnMargin = 8;
constexpr unsigned ResourceCount = 1600, ResourceStride = 0x38;
// Font object fields (relative to the object).
constexpr unsigned SlotBuffers = 0xc, SlotTextures = 0x208c, FontRecords = 0x238c,
                   FontRecordsYen = 0x2390, DigitWidth = 0x2398;
// A line drawn with the TrueType font.
struct RenderedLine {
  std::string key;                      // text, colour and style; empty when unused
  IDirect3DTexture9 *texture = nullptr; // columns*scale x 18*scale texels
  int columns = 0;                      // game columns (of 640) the texture covers
  int scale = 0;
  unsigned lastUse = 0;
};
struct Slot {
  void **resource = nullptr; // the game's slot texture resource
  int line = -1;             // index into renderedLines
};
static Slot slots[Slots];
static RenderedLine renderedLines[RenderedLines];
static unsigned useCounter;
static IDirect3DDevice9 *device;
static HDC dc;
static HBITMAP bitmap;
static uint32_t *bits;
static HFONT font;
static int gdiScale, gdiSize, maxTextureWidth;
static bool fontHasFullWidth; // the font has its own full-width Latin forms
static std::unordered_map<wchar_t, int> advances;
using RasterizeFn = unsigned(__thiscall *)(void *, void *, int, int, const char *,
                                           unsigned, void *);
static RasterizeFn rasterize;
using DrawTextFn = int(__fastcall *)(void *, void *, int x, int y, const char *text, int colour,
                                     float depth, float alpha, float scale);
static DrawTextFn drawText;
// Return addresses of the balloon's four white copies of the speaker name.
constexpr uintptr_t BalloonHaloCalls[] = {0x1cd8d5, 0x1cd938, 0x1cd99e, 0x1cda01};
static bool drawingHalo; // a halo copy's DrawText is running (it rasterizes on a cache miss)
static bool installed;
static unsigned lines, reusedLines, substitutions, layoutMismatches;

// The texture 0x7a58b0 binds for a resource: entry[0], or for resources with
// entry[7] set (the text slots) the device copy 0x7a11e0 keeps for entry[5].
static IDirect3DBaseTexture9 *boundTexture(void **resource) {
  if (!resource)
    return nullptr;
  if (!resource[7])
    return static_cast<IDirect3DBaseTexture9 *>(resource[0]);
  auto handle = reinterpret_cast<intptr_t>(resource[5]);
  if (handle < 0 || handle >= 0x200)
    return nullptr;
  return game<IDirect3DBaseTexture9 *>(DeviceTextures, handle * 4);
}
static void releaseGdi() {
  if (dc)
    DeleteDC(dc);
  if (bitmap)
    DeleteObject(bitmap);
  if (font)
    DeleteObject(font);
  dc = nullptr;
  bitmap = nullptr;
  font = nullptr;
  bits = nullptr;
  gdiScale = 0;
  advances.clear();
}
static int top; // the row TextOut starts letters at
// Larger letters keep the baseline of the 100 % size where they fit; the
// accents (inside the internal leading) and the descenders stay in the texture.
static int letterTop(const TEXTMETRICA &metrics, int scale) {
  int baseline = int(metrics.tmAscent) * 100 / modernSettings.sharpTextSize;
  int y = baseline - int(metrics.tmAscent);
  y = std::min(y, TextureRows * scale - int(metrics.tmHeight));
  return std::max(y, -int(metrics.tmInternalLeading));
}
static bool prepareGdi(int scale) {
  if (dc && gdiScale == scale && gdiSize == modernSettings.sharpTextSize)
    return true;
  releaseGdi();
  dc = CreateCompatibleDC(nullptr);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = 640 * scale;
  info.bmiHeader.biHeight = -TextureRows * scale;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void *pixels = nullptr;
  bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0)
              : nullptr;
  LOGFONTA lf{};
  // The cell height, as the game's GDI fallback, times the chosen size.
  lf.lfHeight = (CellRows * scale * modernSettings.sharpTextSize + 50) / 100;
  lf.lfWeight = modernSettings.sharpTextBold ? FW_BOLD : FW_NORMAL;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfOutPrecision = OUT_TT_PRECIS;
  lf.lfQuality = ANTIALIASED_QUALITY;
  snprintf(lf.lfFaceName, sizeof(lf.lfFaceName), "%s", modernSettings.sharpTextFont);
  font = CreateFontIndirectA(&lf);
  if (!dc || !bitmap || !pixels || !font) {
    log("Sharp text: GDI setup failed scale=%d", scale);
    releaseGdi();
    return false;
  }
  bits = static_cast<uint32_t *>(pixels);
  SelectObject(dc, bitmap);
  SelectObject(dc, font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(255, 255, 255));
  SetTextAlign(dc, TA_TOP | TA_LEFT | TA_NOUPDATECP);
  gdiScale = scale;
  gdiSize = modernSettings.sharpTextSize;
  WORD glyphIndex = 0xffff;
  fontHasFullWidth = GetGlyphIndicesW(dc, L"\xff21", 1, &glyphIndex,
                                      GGI_MARK_NONEXISTING_GLYPHS) == 1 &&
                     glyphIndex != 0xffff;
  char face[LF_FACESIZE] = {};
  GetTextFaceA(dc, LF_FACESIZE, face);
  TEXTMETRICA metrics{};
  GetTextMetricsA(dc, &metrics);
  top = letterTop(metrics, scale);
  log("Sharp text font requested=%s used=%s scale=%d size=%d%% height=%ld ascent=%ld top=%d "
      "fullWidth=%d edge=%d",
      modernSettings.sharpTextFont, face, scale, modernSettings.sharpTextSize,
      (long)metrics.tmHeight, (long)metrics.tmAscent, top, fontHasFullWidth,
      modernSettings.sharpTextEdge);
  return true;
}
static int advance(wchar_t c) {
  auto found = advances.find(c);
  if (found != advances.end())
    return found->second;
  SIZE size{};
  int width = GetTextExtentPoint32W(dc, &c, 1, &size) ? int(size.cx) : 0;
  advances[c] = width;
  return width;
}
static void releaseRenderedLines() {
  for (auto &rendered : renderedLines) {
    if (rendered.texture)
      rendered.texture->Release();
    rendered = {};
  }
  for (auto &slot : slots)
    slot.line = -1;
}
// The game columns a line's texture needs: the text plus room for letters
// reaching past their box and the edge, in steps so textures get reused.
static int textureColumns(const gurumin::TextLine &line) {
  int columns = (line.width + ColumnMargin + ColumnStep - 1) / ColumnStep * ColumnStep;
  return std::min(640, std::max(ColumnStep, columns));
}
// Draws the characters (0 = none) at their left edges in one GDI call, each
// character's advance being the distance to the next one drawn.
static bool drawCharacters(const std::vector<wchar_t> &characters, const std::vector<int> &left) {
  std::vector<wchar_t> text;
  std::vector<INT> distances;
  int firstLeft = 0, previousLeft = 0;
  for (size_t i = 0; i < characters.size(); ++i) {
    if (!characters[i])
      continue;
    if (text.empty())
      firstLeft = left[i];
    else
      distances.back() = left[i] - previousLeft;
    previousLeft = left[i];
    text.push_back(characters[i]);
    distances.push_back(0);
  }
  if (text.empty())
    return true;
  return ExtTextOutW(dc, firstLeft, top, 0, nullptr, text.data(), UINT(text.size()),
                     distances.data());
}
static bool render(RenderedLine &rendered, const gurumin::TextLine &line, int scale, bool halo) {
  int columns = textureColumns(line);
  int width = columns * scale, height = TextureRows * scale, bitmapWidth = 640 * scale;
  if (rendered.texture && (rendered.scale != scale || rendered.columns < columns)) {
    rendered.texture->Release();
    rendered.texture = nullptr;
  }
  if (!rendered.texture) {
    if (FAILED(device->CreateTexture(width, height, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
                                     &rendered.texture, nullptr))) {
      rendered.texture = nullptr;
      return false;
    }
    rendered.columns = columns;
    rendered.scale = scale;
  }
  // A reused texture may be wider than this line; it is cleared to its width.
  columns = rendered.columns;
  width = columns * scale;
  if (!prepareGdi(scale))
    return false;
  for (int y = 0; y < height; ++y)
    memset(bits + size_t(y) * bitmapWidth, 0, size_t(width) * 4);
  std::vector<wchar_t> characters(line.glyphs.size(), 0);
  std::vector<int> advances(line.glyphs.size(), 0);
  for (size_t i = 0; i < line.glyphs.size(); ++i) {
    const auto &glyph = line.glyphs[i];
    char bytes[2] = {char(glyph.code >> 8), char(glyph.code & 0xff)};
    wchar_t c = unicode_text::character(glyph.code);
    if (!c && (glyph.code >> 8) < 0x80) {
      // ASCII the game reads as the first byte of a character ('%' in "10%
      // Shop Discount" with the space after it): its first byte as typed.
      c = wchar_t(glyph.code >> 8);
    } else if (!c) {
      if (MultiByteToWideChar(932, MB_ERR_INVALID_CHARS, bytes, 2, &c, 1) != 1)
        return false;
      // Full-width forms only where the font draws them about as wide as the
      // bitmap glyph (MS PGothic); em-wide or font-linked ones become ASCII.
      wchar_t ascii = gurumin::sharpTextCharacter(c, false);
      if (ascii != c && !(fontHasFullWidth && advance(c) * 4 <= (glyph.width + 1) * scale * 5))
        c = ascii;
    }
    characters[i] = c == L' ' ? 0 : c;
    // Unknown characters keep the game's box as their advance.
    advances[i] = characters[i] ? advance(c) : (glyph.width + 1) * scale;
  }
  auto left = gurumin::placeSharpGlyphs(line.glyphs, advances, scale, advance(L' '));
  bool drewLine = drawCharacters(characters, left);
  GdiFlush();
  if (!drewLine)
    return false;
  // Per game column: colour and whether the game filled it (rows 0..16).
  uint32_t color[640];
  unsigned char filled[640] = {};
  uint32_t first = gurumin::argb4444To8888(line.glyphs.empty()
                                               ? (line.spans.empty() ? 0 : line.spans[0].color)
                                               : line.glyphs[0].color);
  for (auto &c : color)
    c = first & 0xffffff;
  for (const auto &span : line.spans)
    for (int x = std::max(0, span.x0); x < std::min(640, span.x1); ++x) {
      color[x] = gurumin::argb4444To8888(span.color);
      filled[x] = span.clear ? 0 : 1;
    }
  for (const auto &glyph : line.glyphs)
    for (int x = std::max(0, glyph.x); x < std::min(640, glyph.x + glyph.width + 1); ++x)
      color[x] = (color[x] & 0xff000000) | (gurumin::argb4444To8888(glyph.color) & 0xffffff);
  std::vector<uint8_t> coverage(size_t(width) * height);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x)
      coverage[size_t(y) * width + x] = uint8_t((bits[size_t(y) * bitmapWidth + x] >> 8) & 0xff);
  // The edge reaches about one screen pixel at any scale; the shadow falls
  // one game texel away.
  int reach = modernSettings.sharpTextEdge == gurumin::SharpTextShadow ? scale
                                                                        : std::max(1, (scale + 1) / 2);
  int edgeStyle = gurumin::sharpTextLineHasEdge(first) && !halo ? modernSettings.sharpTextEdge
                                                                 : gurumin::SharpTextPlain;
  auto edge = gurumin::sharpTextEdgeAlpha(coverage, width, height, edgeStyle, reach);
  if (halo)
    coverage = gurumin::sharpTextEdgeAlpha(coverage, width, height, gurumin::SharpTextOutline,
                                           std::max(1, scale / 2));
  D3DLOCKED_RECT locked{};
  if (FAILED(rendered.texture->LockRect(0, &locked, nullptr, 0)))
    return false;
  for (int y = 0; y < height; ++y) {
    auto row = reinterpret_cast<uint32_t *>(static_cast<unsigned char *>(locked.pBits) +
                                            size_t(y) * locked.Pitch);
    bool cellRow = y < CellRows * scale;
    for (int x = 0; x < width; ++x) {
      int column = x / scale;
      uint32_t base = color[column];
      uint32_t background = cellRow && filled[column] ? base >> 24 : 0;
      size_t at = size_t(y) * width + x;
      uint32_t texel = gurumin::sharpTextOverEdge(base, coverage[at], edge[at]);
      uint32_t alpha = std::max(background, texel >> 24);
      row[x] = (alpha << 24) | (texel & 0xffffff);
    }
  }
  rendered.texture->UnlockRect(0);
  return true;
}
// Everything besides the text and colour that changes how a line looks.
static std::string lineKey(const char *text, unsigned color, int scale, bool halo) {
  char style[96];
  snprintf(style, sizeof(style), "\x01%04x %d %d %d %d %d %s", color & 0xffff, scale,
           modernSettings.sharpTextSize, modernSettings.sharpTextEdge,
           modernSettings.sharpTextBold, int(halo), modernSettings.sharpTextFont);
  return std::string(text) + style;
}
static bool usedBySlot(int line) {
  for (const auto &slot : slots)
    if (slot.line == line)
      return true;
  return false;
}
// The rendered line for `key`: the one already drawn, or a free or least
// recently used one (never one a slot still shows) that the caller draws.
static int findRenderedLine(const std::string &key, bool &found) {
  int unused = -1;
  for (int i = 0; i < RenderedLines; ++i) {
    if (renderedLines[i].key == key) {
      found = true;
      return i;
    }
    if (usedBySlot(i))
      continue;
    if (unused < 0 || renderedLines[i].lastUse < renderedLines[unused].lastUse)
      unused = i;
  }
  found = false;
  return unused;
}
static unsigned __fastcall rasterizeHook(void *object, void *, void *buffer, int x,
                                         int y, const char *text, unsigned color,
                                         void *mode) {
  unsigned width = rasterize(object, buffer, x, y, text, color, mode);
  if (!modernSettings.sharpText || mode || x || y || !text)
    return width;
  auto base = static_cast<unsigned char *>(object);
  int index = -1;
  for (int i = 0; i < Slots; ++i)
    if (*reinterpret_cast<void **>(base + SlotBuffers + i * 4) == buffer)
      index = i;
  auto records = *reinterpret_cast<const uint16_t *const *>(base + FontRecords);
  if (index < 0 || !records)
    return width;
  Slot &slot = slots[index];
  slot.line = -1;
  auto yen = *reinterpret_cast<const uint16_t *const *>(base + FontRecordsYen);
  int digitWidth = *reinterpret_cast<int *>(base + DigitWidth);
  auto stored = [&](unsigned code) {
    const uint16_t *table = code == gurumin::SjisYen && yen ? yen : records;
    return int(table[gurumin::textGlyphRecord(code) + 3] >> 9) & 0x1f;
  };
  auto line = gurumin::layoutGameText(text, color & 0xffff, digitWidth, stored);
  if (line.width != int(width)) {
    if (layoutMismatches++ < 8)
      log("Sharp text layout mismatch slot=%d game=%u ours=%d text=%.80s", index,
          width, line.width, text);
    return width;
  }
  auto d = game<IDirect3DDevice9 *>(0x1da3540);
  if (!d)
    return width;
  if (d != device) { // a new device: our textures belonged to the old one
    releaseRenderedLines();
    device = d;
    D3DCAPS9 caps{};
    maxTextureWidth = SUCCEEDED(d->GetDeviceCaps(&caps)) ? int(caps.MaxTextureWidth) : 2048;
  }
  int resource = *reinterpret_cast<int *>(base + SlotTextures + index * 4);
  if (unsigned(resource) >= ResourceCount)
    return width;
  auto entry = reinterpret_cast<void **>(gameAddress(ResourceTable) + resource * ResourceStride);
  int scale = gurumin::sharpTextScale(int(outputHeight), maxTextureWidth);
  slot.resource = entry;
  std::string key = lineKey(text, color, scale, drawingHalo);
  bool found = false;
  int chosen = findRenderedLine(key, found);
  if (chosen < 0)
    return width;
  RenderedLine &rendered = renderedLines[chosen];
  if (!found) {
    rendered.key.clear();
    if (!render(rendered, line, scale, drawingHalo))
      return width;
    rendered.key = key;
    ++lines;
  } else {
    ++reusedLines;
  }
  rendered.lastUse = ++useCounter;
  slot.line = chosen;
  if (diagnostics && lines + reusedLines < 40)
    log("Sharp text line slot=%d width=%u scale=%d color=%04x managed=%d reused=%d "
        "columns=%d text=%.80s",
        index, width, scale, color & 0xffff, reinterpret_cast<int *>(entry)[7] != 0, found,
        rendered.columns, text);
  return width;
}
static int __fastcall drawTextHook(void *renderer, void *edx, int x, int y, const char *text,
                                   int colour, float depth, float alpha, float scale) {
  uintptr_t caller = steamRva(uintptr_t(__builtin_return_address(0)));
  bool halo = false;
  for (uintptr_t call : BalloonHaloCalls)
    halo |= caller == call;
  bool saved = drawingHalo;
  drawingHalo = halo;
  int result = drawText(renderer, edx, x, y, text, colour, depth, alpha, scale);
  drawingHalo = saved;
  return result;
}
// Called for every native DrawPrimitiveUP; draws a text quad with the sharp
// texture when one of the cached lines' textures is bound.
static bool draw(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, UINT count,
                 const void *data, UINT stride, HRESULT &result) {
  if (!installed || !modernSettings.sharpText || d != device || stride != 32 ||
      type != D3DPT_TRIANGLESTRIP || count != 2)
    return false;
  IDirect3DBaseTexture9 *bound = nullptr;
  if (FAILED(d->GetTexture(0, &bound)) || !bound)
    return false;
  Slot *slot = nullptr;
  for (auto &s : slots)
    if (s.line >= 0 && renderedLines[s.line].texture && boundTexture(s.resource) == bound)
      slot = &s;
  if (!slot) {
    bound->Release();
    return false;
  }
  RenderedLine &rendered = renderedLines[slot->line];
  alignas(float) unsigned char copy[4 * 32];
  memcpy(copy, data, sizeof(copy));
  // UVs address the game's 640x32 texture.
  float uScale = 640.f / float(rendered.columns), vScale = 32.f / TextureRows;
  for (int i = 0; i < 4; ++i) {
    reinterpret_cast<float *>(copy + i * 32)[6] *= uScale;
    reinterpret_cast<float *>(copy + i * 32)[7] *= vScale;
  }
  DWORD minFilter = 0, magFilter = 0, mipFilter = 0, addressU = 0, addressV = 0;
  if (FAILED(d->GetSamplerState(0, D3DSAMP_MINFILTER, &minFilter)) ||
      FAILED(d->GetSamplerState(0, D3DSAMP_MAGFILTER, &magFilter)) ||
      FAILED(d->GetSamplerState(0, D3DSAMP_MIPFILTER, &mipFilter)) ||
      FAILED(d->GetSamplerState(0, D3DSAMP_ADDRESSU, &addressU)) ||
      FAILED(d->GetSamplerState(0, D3DSAMP_ADDRESSV, &addressV)) ||
      FAILED(d->SetTexture(0, rendered.texture))) {
    bound->Release();
    return false;
  }
  d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
  d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
  d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
  d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
  result = drawUP(d, type, count, copy, stride);
  d->SetSamplerState(0, D3DSAMP_MINFILTER, minFilter);
  d->SetSamplerState(0, D3DSAMP_MAGFILTER, magFilter);
  d->SetSamplerState(0, D3DSAMP_MIPFILTER, mipFilter);
  d->SetSamplerState(0, D3DSAMP_ADDRESSU, addressU);
  d->SetSamplerState(0, D3DSAMP_ADDRESSV, addressV);
  d->SetTexture(0, bound);
  bound->Release();
  if (diagnostics && substitutions < 40) {
    auto f = reinterpret_cast<const float *>(copy);
    auto g = reinterpret_cast<const float *>(copy + 3 * 32);
    log("Sharp text draw slot=%d scale=%d xy=%.1f,%.1f..%.1f,%.1f uv=%.4f,%.4f..%.4f,%.4f",
        int(slot - slots), rendered.scale, f[0], f[1], g[0], g[1], f[6], f[7], g[6], g[7]);
  }
  ++substitutions;
  return true;
}
// Font files in the `fonts` folder next to the game, loaded for this process
// only (nothing is installed in Windows); they are then chosen by family name.
static void loadFontFolder() {
  static bool loaded;
  if (loaded)
    return;
  loaded = true;
  wchar_t folder[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, folder, MAX_PATH);
  wchar_t *slash = n && n < MAX_PATH ? wcsrchr(folder, L'\\') : nullptr;
  if (!slash || size_t(slash - folder) + 9 >= MAX_PATH)
    return;
  wcscpy(slash + 1, L"fonts\\");
  wchar_t *name = slash + 7, pattern[MAX_PATH];
  swprintf(pattern, MAX_PATH, L"%ls*", folder);
  WIN32_FIND_DATAW entry;
  HANDLE find = FindFirstFileW(pattern, &entry);
  if (find == INVALID_HANDLE_VALUE)
    return;
  int files = 0, faces = 0;
  do {
    if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        !gurumin::sharpTextFontFile(entry.cFileName) ||
        size_t(name - folder) + wcslen(entry.cFileName) >= MAX_PATH)
      continue;
    wcscpy(name, entry.cFileName);
    int added = AddFontResourceExW(folder, FR_PRIVATE, nullptr);
    ++files;
    faces += added;
    if (!added)
      log("Sharp text: font file not loaded: %ls", entry.cFileName);
  } while (FindNextFileW(find, &entry));
  FindClose(find);
  log("Sharp text: fonts folder files=%d faces=%d", files, faces);
}
static void install() {
  if (installed || !modernSettings.sharpText || !supported)
    return;
  loadFontFolder();
  if (!gurumin::validSharpTextFont(modernSettings.sharpTextFont)) {
    log("Sharp text: invalid font name; bitmap font kept");
    return;
  }
  auto target = reinterpret_cast<void *>(gameAddress(RasterizeRva));
  auto status = MH_CreateHook(target, reinterpret_cast<void *>(rasterizeHook),
                              reinterpret_cast<void **>(&rasterize));
  if (status == MH_OK) {
    status = MH_EnableHook(target);
    if (status != MH_OK)
      MH_RemoveHook(target);
  }
  installed = status == MH_OK;
  auto drawTextTarget = reinterpret_cast<void *>(gameAddress(DrawTextRva));
  bool haloHook = installed &&
                  MH_CreateHook(drawTextTarget, reinterpret_cast<void *>(drawTextHook),
                                reinterpret_cast<void **>(&drawText)) == MH_OK;
  if (haloHook && MH_EnableHook(drawTextTarget) != MH_OK) {
    MH_RemoveHook(drawTextTarget);
    haloHook = false;
  }
  log("Sharp text balloon halo hook=%d", haloHook);
  log("Sharp text hook=%d font=%s bold=%d size=%d%% edge=%d", status,
      modernSettings.sharpTextFont, modernSettings.sharpTextBold, modernSettings.sharpTextSize,
      modernSettings.sharpTextEdge);
}
} // namespace sharp_text
