// Replacement files: a file anywhere under the mod folders (default mod\ next
// to the game) is opened instead of the game file of the same name, so mods
// install without overwriting game files.
//
// The game opens its files through the statically linked CRT __fsopen (EN
// 0x7e2d39, cdecl(path, mode, share); fopen and fopen_s both call it) and
// streams music and movies through winmm's mmioOpenA. Both are hooked from
// DllMain, before the game reads anything. .itm and .de2 replacements are
// checked first (mod_file_rules.hpp): one that would be refused, or close the
// game, is skipped and the game's own file is used.
//
// Texture packs (textures\<pack>\*.png) replace texture pixels after the .iti
// file is read, so a pack's PNG wins over an .iti in a mod folder; images in
// mod folders are a texture pack of the lowest priority (textures.hpp).
#include "mod_file_rules.hpp"
#include <map>
#include <mmsystem.h>

namespace mod_files {
constexpr uintptr_t FsopenRva = 0x3e2d39, ItmTableRva = 0x44f5e8, ItmKeyRva = 0x44f62c;
using FsopenFn = FILE *(__cdecl *)(const char *, const char *, int);
using MmioOpenFn = HMMIO(WINAPI *)(LPSTR, LPMMIOINFO, DWORD);
using CreateFileAFn = HANDLE(WINAPI *)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFileWFn = HANDLE(WINAPI *)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using AttributesAFn = DWORD(WINAPI *)(LPCSTR);
using AttributesWFn = DWORD(WINAPI *)(LPCWSTR);
using AttributesExAFn = BOOL(WINAPI *)(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
using AttributesExWFn = BOOL(WINAPI *)(LPCWSTR, GET_FILEEX_INFO_LEVELS, LPVOID);
using FindFirstAFn = HANDLE(WINAPI *)(LPCSTR, LPWIN32_FIND_DATAA);
using FindFirstExWFn = HANDLE(WINAPI *)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS,
                                        LPVOID, DWORD);
static FsopenFn fsopen;
static MmioOpenFn mmioOpen;
static CreateFileAFn createFileA;
static CreateFileWFn createFileW;
static AttributesAFn attributesA;
static AttributesWFn attributesW;
static AttributesExAFn attributesExA;
static AttributesExWFn attributesExW;
static FindFirstAFn findFirstA;
static FindFirstExWFn findFirstExW;
// Set while fsopen or mmioOpen is handled: the CreateFile it leads to is the
// same open, already redirected.
static thread_local int insideGameOpen;
static std::string gameFolder; // with the trailing backslash

enum class Verdict { Unchecked, Good, Bad };
struct Replacement {
  std::string path, folder;
  gurumin::ModFileCheck check = gurumin::ModFileCheck::None;
  Verdict verdict = Verdict::Unchecked;
  bool announced = false;
  bool pspVoice = false; // from a PSP voice folder
};
static std::map<std::string, Replacement> replacements; // modFileKey -> file
static std::vector<std::string> folderPaths;            // absolute, by priority
static std::vector<std::string> outfitFiles;            // outfit.ini files, by priority
static int activeMode = gurumin::ModFilesOff;
static std::string activeFolders;
static gurumin::PspVoiceFolder activeVoices = gurumin::PspVoiceFolder::None;
static bool hooked;
static CRITICAL_SECTION lock;
static FILE *openLog;
static gurumin::ItmCipher itmCipher;
static bool itmCipherKnown;

static std::string gameFolderA() {
  char path[MAX_PATH];
  DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(path, '\\') : nullptr;
  if (!slash)
    return {};
  slash[1] = 0;
  return path;
}
// Indexes a mod folder. With voices set, only the files inside the PSP voice
// folders of that language; otherwise everything but the PSP voice folders.
static void indexFolder(const std::string &folder, const std::string &root, unsigned &count,
                        gurumin::PspVoiceFolder voices, bool insideVoices) {
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA((folder + "\\*").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return;
  bool voicesOnly = voices != gurumin::PspVoiceFolder::None;
  do {
    std::string name = found.cFileName;
    if (name == "." || name == "..")
      continue;
    std::string path = folder + "\\" + name;
    if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      gurumin::PspVoiceFolder kind = gurumin::pspVoiceFolder(name);
      if (name[0] != '.' && kind == gurumin::PspVoiceFolder::None)
        indexFolder(path, root, count, voices, insideVoices);
      else if (voicesOnly && kind == voices)
        indexFolder(path, root, count, voices, true);
      continue;
    }
    if (voicesOnly && !insideVoices)
      continue;
    if (!voicesOnly && !_stricmp(name.c_str(), "outfit.ini"))
      outfitFiles.push_back(path);
    if (gurumin::modFileIgnored(name))
      continue;
    std::string key = gurumin::modFileKey(name.c_str());
    auto existing = replacements.find(key);
    if (existing != replacements.end()) {
      if (!existing->second.pspVoice)
        log("Mod files: %s found twice, using %s", key.c_str(), existing->second.path.c_str());
      continue;
    }
    Replacement &entry = replacements[key];
    entry.path = path;
    entry.folder = root;
    entry.check = gurumin::modFileCheckFor(key);
    entry.pspVoice = voicesOnly;
    ++count;
  } while (FindNextFileA(search, &found));
  FindClose(search);
}
static unsigned indexPspVoices(const std::vector<std::string> &roots, gurumin::PspVoiceFolder voices) {
  unsigned count = 0;
  for (const std::string &root : roots)
    indexFolder(root, root, count, voices, false);
  return count;
}
// The PSP voices as installed: in a mod folder outside the voice folders, or in wav\.
static bool loosePspVoices(const std::string &game) {
  if (replacements.count("pspv1331.itm"))
    return true;
  DWORD attributes = GetFileAttributesA((game + "wav\\pspv1331.itm").c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}
// The chosen voice folder comes first, so its files win. Without a choice, the
// PSP voices as installed are used, or else the English, then the Japanese folder.
static void indexFolders(const char *list, gurumin::PspVoiceFolder voices) {
  replacements.clear();
  folderPaths.clear();
  outfitFiles.clear();
  std::string game = gameFolderA();
  for (const std::string &folder : gurumin::modFolderList(list)) {
    std::string root = gurumin::modFolderAbsolute(folder) ? folder : game + folder;
    DWORD attributes = GetFileAttributesA(root.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
      continue;
    folderPaths.push_back(root);
  }
  unsigned voiceFiles = voices != gurumin::PspVoiceFolder::None ? indexPspVoices(folderPaths, voices) : 0;
  for (const std::string &root : folderPaths) {
    unsigned count = 0;
    indexFolder(root, root, count, gurumin::PspVoiceFolder::None, false);
    log("Mod files: %u replacement file(s) in %s", count, root.c_str());
  }
  if (voices == gurumin::PspVoiceFolder::None && !loosePspVoices(game))
    for (auto fallback : {gurumin::PspVoiceFolder::English, gurumin::PspVoiceFolder::Japanese})
      if ((voiceFiles = indexPspVoices(folderPaths, fallback)) > 0) {
        voices = fallback;
        break;
      }
  if (voiceFiles)
    log("Mod files: %u PSP voice file(s) from the %s folders", voiceFiles,
        voices == gurumin::PspVoiceFolder::English ? gurumin::PspVoiceFolderEnglish
                                                   : gurumin::PspVoiceFolderJapanese);
}
// The .itm cipher's key and table, from the game's .rdata.
static void readItmCipher() {
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  const char *key = reinterpret_cast<const char *>(base + ItmKeyRva);
  itmCipherKnown = !IsBadReadPtr(key, 15) && memcmp(key, "GURUguruMinmIN_", 15) == 0 &&
                   !IsBadReadPtr(reinterpret_cast<void *>(base + ItmTableRva), 64);
  if (!itmCipherKnown)
    return;
  memcpy(itmCipher.key, key, 15);
  memcpy(itmCipher.table, reinterpret_cast<void *>(base + ItmTableRva), 64);
}
static std::vector<uint8_t> readWholeFile(const std::string &path) {
  std::vector<uint8_t> bytes;
  HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return bytes;
  LARGE_INTEGER size;
  if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (256ll << 20)) {
    bytes.resize(size_t(size.QuadPart));
    DWORD read = 0;
    if (!ReadFile(file, bytes.data(), DWORD(bytes.size()), &read, nullptr) || read != bytes.size())
      bytes.clear();
  }
  CloseHandle(file);
  return bytes;
}
static bool passesGameCheck(const std::string &key, Replacement &entry) {
  if (entry.verdict != Verdict::Unchecked)
    return entry.verdict == Verdict::Good;
  bool good = true;
  const char *problem = "";
  if (entry.check == gurumin::ModFileCheck::De2) {
    std::vector<uint8_t> header = readWholeFile(entry.path);
    good = gurumin::de2HeaderMatches(header.data(), header.size(), key);
    problem = "its header does not match the file name (de2_header.py)";
  } else if (entry.check == gurumin::ModFileCheck::Itm && itmCipherKnown) {
    std::vector<uint8_t> bytes = readWholeFile(entry.path);
    good = gurumin::itmChecksumsMatch(bytes.data(), bytes.size(), key, itmCipher);
    problem = "its checksums do not match (encode it under this name with itm_tool.py)";
  }
  entry.verdict = good ? Verdict::Good : Verdict::Bad;
  if (!good)
    log("Mod files: %s is not used, %s; the game's file is used", entry.path.c_str(), problem);
  return good;
}
// The replacement for a game file, or nullptr for the game's own.
static const char *replacementFor(const char *path, bool readOnly) {
  if (!path || !readOnly || replacements.empty())
    return nullptr;
  std::string key = gurumin::modFileKey(path);
  auto found = replacements.find(key);
  if (found == replacements.end() || !_stricmp(found->second.path.c_str(), path))
    return nullptr;
  Replacement &entry = found->second;
  if (!passesGameCheck(key, entry))
    return nullptr;
  if (!entry.announced) {
    entry.announced = true;
    log("Mod files: %s <- %s", key.c_str(), entry.path.c_str());
  }
  return entry.path.c_str();
}
static void logOpen(const char *how, const char *path, const char *use, bool opened) {
  if (!openLog)
    return;
  if (use)
    fprintf(openLog, "%s\t%s\t<- %s%s\n", how, path, use, opened ? "" : "\t(cannot open)");
  else
    fprintf(openLog, "%s\t%s%s\n", how, path, opened ? "" : "\t(not found)");
  fflush(openLog);
}

struct GameOpenScope {
  GameOpenScope() { ++insideGameOpen; }
  ~GameOpenScope() { --insideGameOpen; }
};
static FILE *__cdecl fsopenHook(const char *path, const char *mode, int share) {
  GameOpenScope scope;
  EnterCriticalSection(&lock);
  const char *use = activeMode ? replacementFor(path, gurumin::crtModeReadsOnly(mode)) : nullptr;
  std::string replacement = use ? use : "";
  LeaveCriticalSection(&lock);
  FILE *file = fsopen(use ? replacement.c_str() : path, mode, share);
  if (!file && use)
    file = fsopen(path, mode, share); // replacement unreadable: the game's file
  EnterCriticalSection(&lock);
  if (path)
    logOpen("fopen", path, use ? replacement.c_str() : nullptr, file != nullptr);
  LeaveCriticalSection(&lock);
  return file;
}
static HMMIO WINAPI mmioOpenHook(LPSTR path, LPMMIOINFO info, DWORD flags) {
  GameOpenScope scope;
  EnterCriticalSection(&lock);
  const char *use = activeMode ? replacementFor(path, gurumin::mmioFlagsReadOnly(flags)) : nullptr;
  std::string replacement = use ? use : "";
  LeaveCriticalSection(&lock);
  HMMIO handle = nullptr;
  if (use) {
    char copy[MAX_PATH] = {};
    snprintf(copy, sizeof(copy), "%s", replacement.c_str());
    handle = mmioOpen(copy, info, flags);
  }
  if (!handle)
    handle = mmioOpen(path, info, flags);
  EnterCriticalSection(&lock);
  if (path && gurumin::mmioFlagsReadOnly(flags))
    logOpen("mmio", path, use ? replacement.c_str() : nullptr, handle != nullptr);
  LeaveCriticalSection(&lock);
  return handle;
}

// Other readers (the PSP Outfits mod's dinput8.dll, ...) open game files with
// CreateFile and test them with GetFileAttributes: paths in the game folder
// (or relative ones) are redirected the same way.
static bool inGameFolder(const char *path) {
  if (!path || !path[0])
    return false;
  if (!gurumin::modFolderAbsolute(path))
    return true;
  return _strnicmp(path, gameFolder.c_str(), gameFolder.size()) == 0;
}
static std::string ansiPath(LPCWSTR path) {
  char text[MAX_PATH * 2];
  if (!path || !WideCharToMultiByte(CP_ACP, 0, path, -1, text, sizeof(text), nullptr, nullptr))
    return {};
  return text;
}
static std::wstring widePath(const std::string &path) {
  wchar_t text[MAX_PATH * 2];
  if (!MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, text, MAX_PATH * 2))
    return {};
  return text;
}
static bool createReadsOnly(DWORD access, DWORD disposition) {
  return !(access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE)) &&
         disposition == OPEN_EXISTING;
}
// The replacement for a path another module opens, "" for none.
static std::string otherReaderReplacement(const char *path, bool readOnly, const char *how) {
  if (insideGameOpen || !activeMode || !inGameFolder(path))
    return {};
  EnterCriticalSection(&lock);
  const char *use = replacementFor(path, readOnly);
  std::string replacement = use ? use : "";
  logOpen(how, path, use, true);
  LeaveCriticalSection(&lock);
  return replacement;
}
static HANDLE WINAPI createFileAHook(LPCSTR path, DWORD access, DWORD share,
                                     LPSECURITY_ATTRIBUTES security, DWORD disposition,
                                     DWORD flags, HANDLE templateFile) {
  std::string use = otherReaderReplacement(path, createReadsOnly(access, disposition), "CreateFileA");
  if (!use.empty()) {
    HANDLE file = createFileA(use.c_str(), access, share, security, disposition, flags, templateFile);
    if (file != INVALID_HANDLE_VALUE)
      return file;
  }
  return createFileA(path, access, share, security, disposition, flags, templateFile);
}
static HANDLE WINAPI createFileWHook(LPCWSTR path, DWORD access, DWORD share,
                                     LPSECURITY_ATTRIBUTES security, DWORD disposition,
                                     DWORD flags, HANDLE templateFile) {
  std::string use;
  if (!insideGameOpen && activeMode && path)
    use = otherReaderReplacement(ansiPath(path).c_str(), createReadsOnly(access, disposition),
                                 "CreateFileW");
  if (!use.empty()) {
    HANDLE file = createFileW(widePath(use).c_str(), access, share, security, disposition, flags,
                              templateFile);
    if (file != INVALID_HANDLE_VALUE)
      return file;
  }
  return createFileW(path, access, share, security, disposition, flags, templateFile);
}
static DWORD WINAPI attributesAHook(LPCSTR path) {
  DWORD result = attributesA(path);
  if (result == INVALID_FILE_ATTRIBUTES) {
    std::string use = otherReaderReplacement(path, true, "GetFileAttributesA");
    if (!use.empty())
      result = attributesA(use.c_str());
  }
  return result;
}
static DWORD WINAPI attributesWHook(LPCWSTR path) {
  DWORD result = attributesW(path);
  if (result == INVALID_FILE_ATTRIBUTES && !insideGameOpen && activeMode && path) {
    std::string use = otherReaderReplacement(ansiPath(path).c_str(), true, "GetFileAttributesW");
    if (!use.empty())
      result = attributesW(widePath(use).c_str());
  }
  return result;
}
static BOOL WINAPI attributesExAHook(LPCSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
  BOOL result = attributesExA(path, level, info);
  if (!result) {
    std::string use = otherReaderReplacement(path, true, "GetFileAttributesExA");
    if (!use.empty())
      result = attributesExA(use.c_str(), level, info);
  }
  return result;
}
static BOOL WINAPI attributesExWHook(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info) {
  BOOL result = attributesExW(path, level, info);
  if (!result && !insideGameOpen && activeMode && path) {
    std::string use = otherReaderReplacement(ansiPath(path).c_str(), true, "GetFileAttributesExW");
    if (!use.empty())
      result = attributesExW(widePath(use).c_str(), level, info);
  }
  return result;
}
// A search for one file name (no wildcards) finds its replacement.
static bool wildcard(const char *pattern) { return strpbrk(pattern, "*?") != nullptr; }
static HANDLE WINAPI findFirstAHook(LPCSTR pattern, LPWIN32_FIND_DATAA found) {
  HANDLE result = findFirstA(pattern, found);
  if (result == INVALID_HANDLE_VALUE && pattern && !wildcard(pattern)) {
    std::string use = otherReaderReplacement(pattern, true, "FindFirstFileA");
    if (!use.empty())
      result = findFirstA(use.c_str(), found);
  }
  return result;
}
static HANDLE WINAPI findFirstExWHook(LPCWSTR pattern, FINDEX_INFO_LEVELS level, LPVOID found,
                                      FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags) {
  HANDLE result = findFirstExW(pattern, level, found, search, filter, flags);
  if (result == INVALID_HANDLE_VALUE && pattern && !insideGameOpen && activeMode) {
    std::string narrow = ansiPath(pattern);
    std::string use = wildcard(narrow.c_str()) ? std::string()
                                               : otherReaderReplacement(narrow.c_str(), true,
                                                                        "FindFirstFileExW");
    if (!use.empty())
      result = findFirstExW(widePath(use).c_str(), level, found, search, filter, flags);
  }
  return result;
}
template <class F> static bool hookExport(HMODULE module, const char *name, F hook, F &original) {
  void *target = module ? reinterpret_cast<void *>(GetProcAddress(module, name)) : nullptr;
  return target &&
         MH_CreateHook(target, reinterpret_cast<void *>(hook), reinterpret_cast<void **>(&original)) ==
             MH_OK &&
         MH_EnableHook(target) == MH_OK;
}
static bool installHooks() {
  if (hooked)
    return true;
  auto init = MH_Initialize();
  if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED)
    return false;
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  void *fsopenTarget = reinterpret_cast<void *>(base + FsopenRva);
  if (MH_CreateHook(fsopenTarget, reinterpret_cast<void *>(fsopenHook),
                    reinterpret_cast<void **>(&fsopen)) != MH_OK ||
      MH_EnableHook(fsopenTarget) != MH_OK) {
    log("Mod files: cannot hook the game's file open");
    return false;
  }
  gameFolder = gameFolderA();
  bool mmioHooked = hookExport(GetModuleHandleA("winmm.dll"), "mmioOpenA", mmioOpenHook, mmioOpen);
  // KernelBase: the Universal CRT (_wfopen in other DLLs) calls it directly,
  // not through kernel32's forwarders.
  HMODULE kernel = GetModuleHandleA("kernelbase.dll");
  if (!kernel || !GetProcAddress(kernel, "CreateFileW"))
    kernel = GetModuleHandleA("kernel32.dll");
  bool createHooked = hookExport(kernel, "CreateFileA", createFileAHook, createFileA) &&
                      hookExport(kernel, "CreateFileW", createFileWHook, createFileW);
  bool attributesHooked = hookExport(kernel, "GetFileAttributesA", attributesAHook, attributesA) &&
                          hookExport(kernel, "GetFileAttributesW", attributesWHook, attributesW);
  attributesHooked = attributesHooked &&
                     hookExport(kernel, "GetFileAttributesExA", attributesExAHook, attributesExA) &&
                     hookExport(kernel, "GetFileAttributesExW", attributesExWHook, attributesExW);
  bool findHooked = hookExport(kernel, "FindFirstFileA", findFirstAHook, findFirstA) &&
                    hookExport(kernel, "FindFirstFileExW", findFirstExWHook, findFirstExW);
  log("Mod files: replacement loader on (fopen, mmio=%d, CreateFile=%d, GetFileAttributes=%d, "
      "FindFirstFile=%d)",
      mmioHooked, createHooked, attributesHooked, findHooked);
  hooked = true;
  return true;
}

// The Steam EN game.exe (1.4): its PE time stamp and the start of __fsopen
// (push 0xc; push <scope table>; call __SEH_prolog4).
static bool executableMatches() {
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  auto nt = reinterpret_cast<IMAGE_NT_HEADERS *>(
      base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
  const uint8_t *code = reinterpret_cast<const uint8_t *>(base + FsopenRva);
  return nt->FileHeader.TimeDateStamp == 0x553e3cc7 && code[0] == 0x6a && code[1] == 0x0c &&
         code[2] == 0x68 && code[7] == 0xe8;
}
static void writeGuide(const std::string &folder) {
  std::string path = folder + "\\README.txt";
  const char text[] =
      "Gurumin Enhanced Rendering - mod files\r\n"
      "\r\n"
      "A file in this folder, in any sub-folder, is loaded instead of the game file with\r\n"
      "the same name: mod\\My Mod\\map.itm replaces bin\\map.itm, mod\\char02b0.it3 replaces\r\n"
      "3ddata\\char02b0.it3. No two game files share a name, so sort the files into folders\r\n"
      "as you like. Nothing in the game folder is overwritten: delete a file here to get\r\n"
      "the game's own file back.\r\n"
      "\r\n"
      "- Scripts and tables (.itm) and music (.de2) are checked like the game checks them.\r\n"
      "- An outfit.ini adds a custom outfit (see the mod's README, Custom outfits).\r\n"
      "- PSP outfit voices in a \"PSP Voices English\" or \"PSP Voices Japanese\" folder\r\n"
      "  are used only when chosen under PSP outfit voices in the launcher (More settings).\r\n"
      "  A file that would fail is skipped (GuruminModern.log says why) and the game's own\r\n"
      "  file is used, so a broken file never closes the game.\r\n"
      "- PNG and JPEG images here are an HD texture pack of the lowest priority: packs in\r\n"
      "  textures\\ win over them, and over .iti textures here.\r\n"
      "- .txt, .ini and .md files and names starting with a dot are ignored.\r\n"
      "- When two folders have the same file, the one listed first in ModFolders wins\r\n"
      "  (GuruminModern.ini; folders next to the game or full paths, separated by commas).\r\n"
      "- To find the name of a file, choose \"mod folder + log opened files\" under Mod files\r\n"
      "  in the launcher (More settings), or set ModFiles=2, and play to the scene:\r\n"
      "  GuruminModern-files.log lists every file the game opens.\r\n";
  HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    DWORD written;
    WriteFile(file, text, sizeof(text) - 1, &written, nullptr);
    CloseHandle(file);
  }
}
// Called from DllMain with the saved settings and again when settings change;
// indexes the folders again when they changed. Language pack folders come
// first and are used even when mod files are off.
static void apply(int mode, const char *modFolders, const std::string &languageFolders,
                  gurumin::PspVoiceFolder pspVoices, bool executableSupported) {
  static bool lockReady;
  if (!lockReady) {
    InitializeCriticalSection(&lock);
    lockReady = true;
  }
  if (!executableSupported)
    return;
  std::string folders = languageFolders;
  if (mode != gurumin::ModFilesOff && modFolders && *modFolders)
    folders += (folders.empty() ? "" : ",") + std::string(modFolders);
  int effectiveMode = mode == gurumin::ModFilesOff && !languageFolders.empty() ? gurumin::ModFilesOn : mode;
  EnterCriticalSection(&lock);
  bool changed = effectiveMode != activeMode || activeFolders != folders || activeVoices != pspVoices;
  if (changed) {
    activeFolders = folders;
    activeVoices = pspVoices;
    if (effectiveMode != gurumin::ModFilesOff) {
      auto list = gurumin::modFolderList(modFolders);
      if (mode != gurumin::ModFilesOff && !list.empty() && !gurumin::modFolderAbsolute(list[0])) {
        std::string first = gameFolderA() + list[0];
        CreateDirectoryA(first.c_str(), nullptr);
        writeGuide(first);
      }
      indexFolders(folders.c_str(), pspVoices);
    }
    else
      replacements.clear();
    if (effectiveMode == gurumin::ModFilesLog && !openLog)
      openLog = fopen((gameFolderA() + "GuruminModern-files.log").c_str(), "w");
    if (!itmCipherKnown)
      readItmCipher();
  }
  activeMode = effectiveMode;
  LeaveCriticalSection(&lock);
  if (changed && effectiveMode != gurumin::ModFilesOff && (!replacements.empty() || openLog))
    installHooks();
}
// Mod folders in priority order (for the texture pack of mod folder images).
static std::vector<std::string> folders() {
  EnterCriticalSection(&lock);
  std::vector<std::string> copy = activeMode ? folderPaths : std::vector<std::string>{};
  LeaveCriticalSection(&lock);
  return copy;
}
// Whether a game file name has a usable replacement (costume models in mod\).
// The outfit.ini files in the mod folders (outfits.hpp), first folder first.
static std::vector<std::string> outfitDefinitions() {
  EnterCriticalSection(&lock);
  std::vector<std::string> files = activeMode ? outfitFiles : std::vector<std::string>();
  LeaveCriticalSection(&lock);
  return files;
}
static bool hasReplacement(const char *name) {
  EnterCriticalSection(&lock);
  std::string key = gurumin::modFileKey(name);
  bool found = activeMode && replacements.count(key);
  LeaveCriticalSection(&lock);
  return found;
}
} // namespace mod_files
