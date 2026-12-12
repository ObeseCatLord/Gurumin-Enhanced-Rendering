// Translated menus (see menu_text_rules.hpp). The code reaches each string in
// .rdata through a 32-bit address, and every such address is listed in the
// executable's relocation table. For each line of the text language's
// menus.tsv the addresses of the English string are pointed at the translation,
// so every menu, help line and message that uses it shows the translation.
// A new text language (the launcher) puts the English addresses back first.
#include "menu_text_rules.hpp"
#include <deque>

namespace menu_text {
constexpr DWORD SupportedTimestamp = 0x553e3cc7; // the Steam game.exe the addresses are for
struct Patch {
  uint32_t *site;
  uint32_t original;
};
static std::vector<Patch> patches;
static std::deque<std::string> translations; // stable storage for the patched addresses
static std::unordered_map<uint32_t, std::vector<uint32_t *>> sitesByAddress;
static uintptr_t rdataBegin, rdataEnd;

static IMAGE_NT_HEADERS *headers(uintptr_t base) {
  return reinterpret_cast<IMAGE_NT_HEADERS *>(
      base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
}
// Every relocated 32-bit address that points into .rdata, by the address.
static bool indexAddresses(uintptr_t base) {
  if (!sitesByAddress.empty())
    return true;
  IMAGE_NT_HEADERS *nt = headers(base);
  IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
  for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
    if (memcmp(section->Name, ".rdata", 7) == 0) {
      rdataBegin = base + section->VirtualAddress;
      rdataEnd = rdataBegin + section->Misc.VirtualSize;
    }
  const IMAGE_DATA_DIRECTORY &relocations =
      nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
  if (!rdataBegin || !relocations.VirtualAddress || !relocations.Size)
    return false;
  auto block = reinterpret_cast<const uint8_t *>(base + relocations.VirtualAddress);
  auto blocksEnd = block + relocations.Size;
  while (block + sizeof(IMAGE_BASE_RELOCATION) <= blocksEnd) {
    auto header = reinterpret_cast<const IMAGE_BASE_RELOCATION *>(block);
    if (header->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION))
      break;
    auto entries = reinterpret_cast<const uint16_t *>(header + 1);
    size_t count = (header->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / 2;
    for (size_t i = 0; i < count; ++i) {
      if ((entries[i] >> 12) != IMAGE_REL_BASED_HIGHLOW)
        continue;
      auto site = reinterpret_cast<uint32_t *>(base + header->VirtualAddress + (entries[i] & 0xfff));
      if (*site >= rdataBegin && *site < rdataEnd)
        sitesByAddress[*site].push_back(site);
    }
    block += header->SizeOfBlock;
  }
  return true;
}
static bool writeAddress(uint32_t *site, uint32_t value) {
  DWORD old;
  if (!VirtualProtect(site, sizeof(value), PAGE_EXECUTE_READWRITE, &old))
    return false;
  *site = value;
  DWORD unused;
  VirtualProtect(site, sizeof(value), old, &unused);
  return true;
}
static void restoreEnglish() {
  for (auto it = patches.rbegin(); it != patches.rend(); ++it)
    writeAddress(it->site, it->original);
  if (!patches.empty())
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
  patches.clear();
  translations.clear();
}
// Addresses of `english` as a whole string in .rdata (it can be stored twice).
static std::vector<uint32_t> englishAddresses(const std::string &english) {
  std::vector<uint32_t> found;
  std::string needle = std::string(1, '\0') + english + std::string(1, '\0');
  auto begin = reinterpret_cast<const char *>(rdataBegin), end = reinterpret_cast<const char *>(rdataEnd);
  for (auto at = std::search(begin, end, needle.begin(), needle.end()); at != end;
       at = std::search(at + 1, end, needle.begin(), needle.end()))
    found.push_back(uint32_t(reinterpret_cast<uintptr_t>(at + 1)));
  return found;
}
static unsigned shiftJisCode(wchar_t c) {
  char bytes[4] = {};
  BOOL usedDefault = FALSE;
  int n = WideCharToMultiByte(932, WC_NO_BEST_FIT_CHARS, &c, 1, bytes, sizeof(bytes), nullptr,
                              &usedDefault);
  if (n == 2 && !usedDefault)
    return (unsigned(uint8_t(bytes[0])) << 8) | uint8_t(bytes[1]);
  return unicode_text::codeFor(c);
}
static std::string readTable(const std::string &path) {
  std::string contents;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file)
    return contents;
  char buffer[4096];
  for (size_t read; (read = fread(buffer, 1, sizeof(buffer), file)) > 0;)
    contents.append(buffer, read);
  fclose(file);
  return contents;
}
static void apply(const char *language) {
  restoreEnglish();
  if (gurumin::isGameLanguage(language))
    return;
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  if (headers(base)->FileHeader.TimeDateStamp != SupportedTimestamp)
    return;
  char exe[MAX_PATH];
  DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(exe, '\\') : nullptr;
  if (!slash)
    return;
  std::string relative = std::string("languages\\") + language + "\\text\\menus.tsv";
  std::string contents = readTable(std::string(exe, slash + 1) + relative);
  if (contents.empty())
    return;
  if (!indexAddresses(base)) {
    log("Menus: no relocation table; menus stay English");
    return;
  }
  std::string error;
  auto table = gurumin::parseMenuTable(contents, error);
  int translated = 0, sites = 0;
  for (const auto &line : table) {
    std::wstring missing;
    std::string text = gurumin::menuGameText(line.translation, shiftJisCode, missing);
    if (!missing.empty())
      log("Menus: %u character(s) without a code in \"%s\"", unsigned(missing.size()),
          line.english.c_str());
    auto addresses = englishAddresses(line.english);
    if (addresses.empty()) {
      log("Menus: not in game.exe: \"%s\"", line.english.c_str());
      continue;
    }
    translations.push_back(text);
    auto translatedAddress = uint32_t(reinterpret_cast<uintptr_t>(translations.back().c_str()));
    int used = 0;
    for (uint32_t address : addresses) {
      auto found = sitesByAddress.find(address);
      if (found == sitesByAddress.end())
        continue;
      for (uint32_t *site : found->second)
        if (writeAddress(site, translatedAddress)) {
          patches.push_back({site, address});
          ++used;
        }
    }
    translated += used > 0;
    sites += used;
  }
  FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
  log("Menus: %d of %u lines from %s (%d uses)%s%s", translated, unsigned(table.size()),
      relative.c_str(), sites, error.empty() ? "" : "; skipped ", error.c_str());
}
} // namespace menu_text
