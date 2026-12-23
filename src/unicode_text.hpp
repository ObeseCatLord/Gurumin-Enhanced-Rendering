// Characters beyond Shift-JIS (see unicode_text_map.hpp). For every
// placeholder in text\characters.tsv (and the text language's
// languages\<Language>\text\characters.tsv) the mod draws its character into the
// game's own font record: the 17-row bitmap the game blits, and the glyph
// width its layout uses. The bitmap font then shows the character, and sharp
// text draws it with the TrueType font.
//
// Font record (72 words, game font object at RVA 0x524d68, record table at
// +0x238c, record index from textGlyphRecord), as the blit (0x7a3720) reads it:
// 17 rows of 4 words from word 0, 5 pixels of 3-bit coverage in each word, the
// leftmost pixel in the low bits. Word 3 also holds the glyph width in bits
// 9-13: the first row's columns 18 and 19, which no glyph reaches.
#include "sharp_text_layout.hpp"
#include "mod_file_rules.hpp"
#include "unicode_text_map.hpp"
#include "text_script_rules.hpp"

namespace unicode_text {
constexpr uintptr_t FontObjectRva = 0x524d68;
constexpr unsigned FontRecordsOffset = 0x238c;
constexpr int RecordRows = 17, RecordColumns = 16;
static std::unordered_map<unsigned, wchar_t> characters;
// Spare codes given to letters of the language's text scripts that neither
// Shift-JIS nor characters.tsv has (see gameBytesFor).
static std::unordered_map<unsigned, wchar_t> scriptCharacters;
static const uint16_t *patchedRecords;

static std::string textLanguage; // the running text language's pack, "" for English
static bool loaded;

static void loadCharacterFile(const std::string &gameFolder, const std::string &relative) {
  FILE *file = fopen((gameFolder + relative).c_str(), "rb");
  if (!file)
    return;
  std::string contents;
  char buffer[4096];
  for (size_t read; (read = fread(buffer, 1, sizeof(buffer), file)) > 0;)
    contents.append(buffer, read);
  fclose(file);
  std::string error;
  auto entries = gurumin::parseUnicodeCharacters(contents, error);
  for (auto entry : entries)
    characters[entry.code] = entry.character;
  log("Unicode text: %u characters from %s%s%s", unsigned(entries.size()), relative.c_str(),
      error.empty() ? "" : "; skipped ", error.c_str());
}
// text\characters.tsv next to the game, then the text language's own, which
// wins where both give a code.
static void load() {
  loaded = true;
  characters.clear();
  char path[MAX_PATH];
  DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(path, '\\') : nullptr;
  if (!slash)
    return;
  std::string gameFolder(path, slash + 1);
  loadCharacterFile(gameFolder, "text\\characters.tsv");
  if (!textLanguage.empty())
    loadCharacterFile(gameFolder, "languages\\" + textLanguage + "\\text\\characters.tsv");
  for (auto [code, c] : scriptCharacters)
    characters.emplace(code, c);
}
static void useTextLanguage(const char *language) {
  std::string pack = gurumin::isGameLanguage(language) ? "" : language;
  if (pack != textLanguage) {
    textLanguage = pack;
    loaded = false;
    scriptCharacters.clear();
    patchedRecords = nullptr;
  }
}
static wchar_t character(unsigned code) {
  if (!loaded)
    load();
  auto found = characters.find(code);
  return found == characters.end() ? 0 : found->second;
}
// The code text\characters.tsv gives `c`, 0 when it has none.
static unsigned codeFor(wchar_t c) {
  if (!loaded)
    load();
  for (auto [code, character] : characters)
    if (character == c)
      return code;
  return 0;
}
// The game's two bytes for `c`: its Shift-JIS code, the code characters.tsv
// gives it, else the next spare code nothing uses yet (drawn into the font like
// the characters.tsv ones). "" when every spare code is taken.
static std::string gameBytesFor(wchar_t c) {
  char bytes[4] = {};
  BOOL usedDefault = FALSE;
  int n = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, &c, 1, bytes, sizeof(bytes), nullptr,
                              &usedDefault);
  if (n > 0 && !usedDefault)
    return std::string(bytes, n);
  unsigned code = codeFor(c);
  if (!code) {
    static const std::vector<unsigned> spareCodes = gurumin::placeholderCodesInOrder();
    for (unsigned spare : spareCodes)
      if (!characters.count(spare)) {
        code = spare;
        break;
      }
    if (!code)
      return {};
    characters[code] = c;
    scriptCharacters[code] = c;
    patchedRecords = nullptr;
  }
  return {char(code >> 8), char(code & 0xff)};
}
// The row below the bitmap font's baseline: one past the lowest row of 'A'.
static int baselineRow(const uint16_t *records) {
  const uint16_t *letter = records + gurumin::textGlyphRecord(0x8260);
  for (int row = RecordRows - 1; row >= 0; --row)
    for (int column = 0; column < RecordColumns; ++column)
      if (gurumin::fontRecordPixel(letter, column, row))
        return row + 1;
  return 13;
}
// Chinese, Japanese and Korean characters (and full-width forms) fill the
// whole cell; Latin and other scripts sit on the bitmap font's baseline.
static bool wideCharacter(wchar_t c) { return c >= 0x2e80; }
// A GDI font with `c`, tried in order of how close it is to the game's font.
// Latin letters: bold at the cell height, as heavy as the bitmap font's.
// Wide characters: regular at a 16-pixel em, whose built-in bitmaps (SimSun)
// have 1-pixel strokes like the game's own kanji; bold ones smear at this size.
static HFONT fontWith(HDC dc, wchar_t c) {
  static const char *const latinFaces[] = {"MS PGothic", "Arial", "Segoe UI", "Tahoma"};
  static const char *const wideFaces[] = {"SimSun", "Microsoft YaHei", "MS PGothic", "Malgun Gothic"};
  bool wide = wideCharacter(c);
  for (const char *face : wide ? wideFaces : latinFaces) {
    LOGFONTA lf{};
    lf.lfHeight = wide ? -RecordColumns : RecordRows; // Latin: the cell height, as the game's GDI fallback
    lf.lfWeight = wide ? FW_NORMAL : FW_BOLD;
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
constexpr int ScratchSize = 32; // the GDI bitmap letters are drawn in, ScratchSize square
constexpr int WideMargin = 4;   // where a wide character is drawn, before it is moved into the cell
// Where the ink of a wide character goes in the cell: centred across 15
// columns and down rows 0-13 (the rows the game's kanji use), from the top
// when it is taller.
struct InkShift {
  int x = 0, y = 0;
};
static InkShift centreWideInk(const uint32_t *pixels) {
  int top = ScratchSize, bottom = -1, left = ScratchSize, right = -1;
  for (int y = 0; y < ScratchSize; ++y)
    for (int x = 0; x < ScratchSize; ++x)
      if ((pixels[y * ScratchSize + x] >> 8) & 0xff) {
        top = std::min(top, y);
        bottom = std::max(bottom, y);
        left = std::min(left, x);
        right = std::max(right, x);
      }
  if (bottom < 0)
    return {};
  int height = bottom - top + 1, width = right - left + 1;
  return {-left + std::max(0, (RecordColumns - 1 - width) / 2),
          -top + std::max(0, (14 - height) / 2)};
}
// Draws `c` into `record` and sets its width; false when no font has it.
static bool drawIntoRecord(HDC dc, const uint32_t *pixels, uint16_t *record, wchar_t c,
                           int baseline) {
  HFONT font = fontWith(dc, c);
  if (!font)
    return false;
  bool wide = wideCharacter(c);
  HGDIOBJ previous = SelectObject(dc, font);
  TEXTMETRICA metrics{};
  GetTextMetricsA(dc, &metrics);
  SIZE size{};
  GetTextExtentPoint32W(dc, &c, 1, &size);
  RECT all{0, 0, ScratchSize, ScratchSize};
  FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
  if (wide)
    TextOutW(dc, WideMargin, WideMargin, &c, 1);
  else
    TextOutW(dc, 0, baseline - int(metrics.tmAscent), &c, 1);
  GdiFlush();
  SelectObject(dc, previous);
  DeleteObject(font);
  InkShift shift = wide ? centreWideInk(pixels) : InkShift{};
  // The bold advance equals the bitmap font's widths (A 12, a 9); the game
  // advances by the width plus a 1-texel gap.
  int width = wide ? RecordColumns - 1 : std::clamp(int(size.cx), 1, RecordColumns);
  record[3] = uint16_t((record[3] & ~(0x1f << 9)) | (width << 9));
  auto level = [&](int column, int row) {
    int x = column - shift.x, y = row - shift.y;
    if (x < 0 || y < 0 || x >= ScratchSize || y >= ScratchSize)
      return 0;
    return (int((pixels[y * ScratchSize + x] >> 8) & 0xff) * 7 + 127) / 255;
  };
  for (int row = 0; row < RecordRows; ++row)
    for (int column = 0; column < RecordColumns; ++column)
      gurumin::setFontRecordPixel(record, column, row, level(column, row));
  return true;
}
// Once per font record table (the game loads it once; a new table is patched
// again): every mapped placeholder gets its character.
static void patchFontRecords() {
  if (!loaded)
    load();
  if (characters.empty() || !supported)
    return;
  auto records = *reinterpret_cast<uint16_t **>(gameAddress(FontObjectRva) + FontRecordsOffset);
  if (!records || records == patchedRecords)
    return;
  patchedRecords = records;
  HDC dc = CreateCompatibleDC(nullptr);
  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = ScratchSize;
  info.bmiHeader.biHeight = -ScratchSize;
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
    if (drawIntoRecord(dc, static_cast<uint32_t *>(pixels), record, c, baseline))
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
// The glyph blit (0x7a3720) gives the digit width to the full-width digits
// 0x824f-0x8258 by testing the code as stored (trail byte high) for
// 0x4f82 <= code <= 0x5882, which also takes in every kanji whose trail byte is
// 0x50-0x57 (天 0x9356): they were squeezed to 10 texels and cut off. The fixed
// test also wants the lead byte 0x82; it fits the same 16 bytes, and the code
// after it sets ecx again.
constexpr uintptr_t DigitWidthTestRva = 0x3a3816;
static void fixDigitWidthTest() {
  static const unsigned char original[] = {0x8d, 0x81, 0x7e, 0xb0, 0xff, 0xff, // lea eax,[ecx-0x4f82]
                                           0xb9, 0x00, 0x09, 0x00, 0x00,       // mov ecx,0x900
                                           0x66, 0x3b, 0xc1,                   // cmp ax,cx
                                           0x77, 0x10};                        // ja skip
  static const unsigned char fixed[] = {0x8d, 0x81, 0x7e, 0xb0, 0xff, 0xff, // lea eax,[ecx-0x4f82]
                                        0x84, 0xc0,                         // test al,al
                                        0x75, 0x16,                         // jne skip
                                        0x66, 0x3d, 0x00, 0x09,             // cmp ax,0x900
                                        0x77, 0x10};                        // ja skip
  static_assert(sizeof(original) == sizeof(fixed), "same length");
  if (!supported)
    return;
  auto site = reinterpret_cast<unsigned char *>(gameAddress(DigitWidthTestRva));
  if (memcmp(site, original, sizeof(original)) != 0) {
    log("Kanji width fix: unexpected code at the digit test; left alone");
    return;
  }
  DWORD old;
  if (!VirtualProtect(site, sizeof(fixed), PAGE_EXECUTE_READWRITE, &old))
    return;
  memcpy(site, fixed, sizeof(fixed));
  DWORD unused;
  VirtualProtect(site, sizeof(fixed), old, &unused);
  FlushInstructionCache(GetCurrentProcess(), site, sizeof(fixed));
  log("Kanji width fix: only the full-width digits take the digit width");
}
} // namespace unicode_text
