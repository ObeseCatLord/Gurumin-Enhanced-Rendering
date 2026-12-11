// Characters beyond Shift-JIS (see unicode_text_map.hpp). For every
// placeholder in text\characters.tsv the mod draws its character into the
// game's own font record: the 17-row bitmap the game blits, and the glyph
// width its layout uses. The bitmap font then shows the character, and sharp
// text draws it with the TrueType font.
//
// Font record (144 bytes, game font object at RVA 0x524d68, record table at
// +0x238c, record index from textGlyphRecord): words 0-3 a header whose word 3
// holds the glyph width in bits 9-13, then 17 rows of 8 bytes, 16 pixels of
// 4-bit coverage each, the leftmost pixel in the low nibble.
#include "sharp_text_layout.hpp"
#include "unicode_text_map.hpp"

namespace unicode_text {
constexpr uintptr_t FontObjectRva = 0x524d68;
constexpr unsigned FontRecordsOffset = 0x238c;
constexpr int RecordRows = 17, RecordColumns = 16, RecordHeaderWords = 4;
static std::unordered_map<unsigned, wchar_t> characters;
static const uint16_t *patchedRecords;

static wchar_t character(unsigned code) {
  auto found = characters.find(code);
  return found == characters.end() ? 0 : found->second;
}
static void load() {
  char path[MAX_PATH];
  DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(path, '\\') : nullptr;
  if (!slash || size_t(slash - path) + 21 >= MAX_PATH)
    return;
  strcpy(slash + 1, "text\\characters.tsv");
  FILE *file = fopen(path, "rb");
  if (!file)
    return;
  std::string contents;
  char buffer[4096];
  for (size_t read; (read = fread(buffer, 1, sizeof(buffer), file)) > 0;)
    contents.append(buffer, read);
  fclose(file);
  std::string error;
  for (auto entry : gurumin::parseUnicodeCharacters(contents, error))
    characters[entry.code] = entry.character;
  log("Unicode text: %u characters from text\\characters.tsv%s%s", unsigned(characters.size()),
      error.empty() ? "" : "; skipped ", error.c_str());
}
// The row below the bitmap font's baseline: one past the lowest row of 'A'.
static int baselineRow(const uint16_t *records) {
  const uint16_t *letter = records + gurumin::textGlyphRecord(0x8260);
  for (int row = RecordRows - 1; row >= 0; --row)
    for (int word = 0; word < 4; ++word)
      if (letter[RecordHeaderWords + row * 4 + word])
        return row + 1;
  return 13;
}
// A GDI font with `c`, tried in order of how close it is to the game's font.
static HFONT fontWith(HDC dc, wchar_t c) {
  for (const char *face : {"MS PGothic", "Arial", "Segoe UI", "Tahoma"}) {
    LOGFONTA lf{};
    lf.lfHeight = RecordRows; // the cell height, as the game's GDI fallback
    lf.lfWeight = FW_BOLD; // the bitmap font's strokes are about this heavy
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    lf.lfQuality = ANTIALIASED_QUALITY;
    snprintf(lf.lfFaceName, sizeof(lf.lfFaceName), "%s", face);
    HFONT font = CreateFontIndirectA(&lf);
    if (!font)
      continue;
    HGDIOBJ previous = SelectObject(dc, font);
    WORD glyph = 0xffff;
    bool present = GetGlyphIndicesW(dc, &c, 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS) == 1 &&
                   glyph != 0xffff;
    SelectObject(dc, previous);
    if (present)
      return font;
    DeleteObject(font);
  }
  return nullptr;
}
// Draws `c` into `record` and sets its width; false when no font has it.
static bool drawIntoRecord(HDC dc, const uint32_t *pixels, int pitch, uint16_t *record, wchar_t c,
                           int baseline) {
  HFONT font = fontWith(dc, c);
  if (!font)
    return false;
  HGDIOBJ previous = SelectObject(dc, font);
  TEXTMETRICA metrics{};
  GetTextMetricsA(dc, &metrics);
  SIZE size{};
  GetTextExtentPoint32W(dc, &c, 1, &size);
  RECT all{0, 0, pitch, RecordRows};
  FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
  TextOutW(dc, 0, baseline - int(metrics.tmAscent), &c, 1);
  GdiFlush();
  SelectObject(dc, previous);
  DeleteObject(font);
  // The bold advance equals the bitmap font's widths (A 12, a 9); the game
  // advances by the width plus a 1-texel gap.
  int width = std::clamp(int(size.cx), 1, RecordColumns);
  record[3] = uint16_t((record[3] & ~(0x1f << 9)) | (width << 9));
  auto rows = reinterpret_cast<uint8_t *>(record + RecordHeaderWords);
  for (int row = 0; row < RecordRows; ++row)
    for (int pair = 0; pair < RecordColumns / 2; ++pair) {
      auto level = [&](int column) { return ((pixels[row * pitch + column] >> 8) & 0xff) >> 4; };
      rows[row * 8 + pair] = uint8_t(level(pair * 2) | (level(pair * 2 + 1) << 4));
    }
  return true;
}
// Once per font record table (the game loads it once; a new table is patched
// again): every mapped placeholder gets its character.
static void patchFontRecords() {
  if (characters.empty() || !supported)
    return;
  auto records = *reinterpret_cast<uint16_t **>(gameBase + FontObjectRva + FontRecordsOffset);
  if (!records || records == patchedRecords)
    return;
  patchedRecords = records;
  HDC dc = CreateCompatibleDC(nullptr);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = 32;
  info.bmiHeader.biHeight = -RecordRows;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void *pixels = nullptr;
  HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0) : nullptr;
  if (!bitmap || !pixels) {
    log("Unicode text: GDI setup failed");
    if (dc)
      DeleteDC(dc);
    return;
  }
  HGDIOBJ previousBitmap = SelectObject(dc, bitmap);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(255, 255, 255));
  SetTextAlign(dc, TA_TOP | TA_LEFT | TA_NOUPDATECP);
  int baseline = baselineRow(records), drawn = 0;
  if (diagnostics) { // how GDI widths compare with the bitmap font's own
    HFONT font = fontWith(dc, L'A');
    HGDIOBJ previous = SelectObject(dc, font);
    SIZE upper{}, lower{};
    GetTextExtentPoint32W(dc, L"A", 1, &upper);
    GetTextExtentPoint32W(dc, L"a", 1, &lower);
    SelectObject(dc, previous);
    DeleteObject(font);
    auto stored = [&](unsigned code) {
      return (records[gurumin::textGlyphRecord(code) + 3] >> 9) & 0x1f;
    };
    log("Unicode text: GDI advance A=%ld a=%ld, font widths A=%d a=%d", long(upper.cx),
        long(lower.cx), stored(0x8260), stored(0x8281));
  }
  for (auto [code, c] : characters) {
    uint16_t *record = records + gurumin::textGlyphRecord(code);
    if (drawIntoRecord(dc, static_cast<uint32_t *>(pixels), 32, record, c, baseline))
      ++drawn;
    else
      log("Unicode text: no font has U+%04X (code %04X)", unsigned(c), code);
  }
  SelectObject(dc, previousBitmap);
  DeleteObject(bitmap);
  DeleteDC(dc);
  log("Unicode text: %d of %u characters drawn into the font (baseline row %d)", drawn,
      unsigned(characters.size()), baseline);
}
} // namespace unicode_text
