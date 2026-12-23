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
//
// A language pack's text folder may hold scripts as text (text_script_rules.hpp):
// they are encoded into .itm files in the temporary folder when the folders
// are indexed, and those files replace the game's.
#include "mod_file_rules.hpp"
#include "music_rules.hpp"
#include "text_script_rules.hpp"
#include <atomic>
#include <map>
#include <mmsystem.h>

namespace mod_files {
constexpr uintptr_t FsopenRva = 0x3e2d39, ItmTableRva = 0x44f5e8, ItmKeyRva = 0x44f62c;
constexpr int MaxFolderDepth = 16; // sub-folder levels below a mod folder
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
  std::string script;    // a text script, encoded into `path` (the temporary folder)
  unsigned priority = 0; // its place in searchedFolders, the first wins
};
static std::map<std::string, Replacement> replacements; // modFileKey -> file
static unsigned indexingPriority;
// What is searched, by priority: a mod folder's own files, then its mods
// (sub-folders) in the mod manager's order, switched-off mods left out.
struct SearchedFolder {
  std::string path, root;
  bool withSubFolders;
};
static std::vector<SearchedFolder> searchedFolders;
static std::vector<std::string> outfitFiles;            // outfit.ini files, by priority
// Written under the state lock; the hooks read it without the lock only to skip
// work while mod files are off, and again under the lock before a lookup.
static std::atomic<int> activeMode{gurumin::ModFilesOff};
static bool modFilesOn() { return activeMode != gurumin::ModFilesOff; }
static std::string activeFolders, activeModOrder, activeModsOff;
static gurumin::PspVoiceFolder activeVoices = gurumin::PspVoiceFolder::None;
static std::string activeVoiceLanguage = gurumin::GameLanguage;
static std::vector<std::string> modLanguages;
static bool hooked;
// Guards the replacement index, the folder list and the open-file log. It is
// re-entrant: a lookup may log, and logging may open a file through the hooks.
struct StateLock {
  CRITICAL_SECTION section;
  StateLock() { InitializeCriticalSection(&section); }
};
static CRITICAL_SECTION *stateLock() {
  static StateLock lock;
  return &lock.section;
}
struct LockedState {
  LockedState() { EnterCriticalSection(stateLock()); }
  ~LockedState() { LeaveCriticalSection(stateLock()); }
  LockedState(const LockedState &) = delete;
  LockedState &operator=(const LockedState &) = delete;
};
static FILE *openLog;
// Told about every game file opened for reading (the speedrun timer's end).
static void (*openObserver)(const char *path);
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
static std::wstring widePath(const std::string &path) {
  wchar_t text[MAX_PATH * 2];
  if (!MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, text, MAX_PATH * 2))
    return {};
  return text;
}
struct FolderEntry {
  std::string name;
  DWORD attributes;
};
// What a folder holds, without "." and "..". The game opens files by names in
// the system's code page; a name with other characters (a Japanese folder on
// an English system) would come back from the narrow Windows calls with "?" in
// it and never open. A folder is then used under its short name, if it has one.
static std::vector<FolderEntry> listFolder(const std::string &folder) {
  std::vector<FolderEntry> entries;
  WIN32_FIND_DATAW found;
  HANDLE search = FindFirstFileW((widePath(folder) + L"\\*").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return entries;
  auto narrowName = [](const wchar_t *wide, std::string &name) {
    char text[MAX_PATH * 4] = {};
    BOOL lost = FALSE;
    bool utf8 = GetACP() == CP_UTF8; // takes no flags and loses nothing
    int n = WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, wide, -1, text, sizeof(text),
                                nullptr, utf8 ? nullptr : &lost);
    name = text;
    return n > 1 && !lost;
  };
  do {
    if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L".."))
      continue;
    bool isFolder = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::string name, shortName;
    if (!narrowName(found.cFileName, name)) {
      if (!isFolder || !found.cAlternateFileName[0] || !narrowName(found.cAlternateFileName, shortName)) {
        if (isFolder || !gurumin::modFileIgnored(name))
          log("Mod files: %s\\%s is not used, its name has characters this system's code page lacks; "
              "rename it", folder.c_str(), name.c_str());
        continue;
      }
      name = shortName;
    }
    entries.push_back({name, found.dwFileAttributes});
  } while (FindNextFileW(search, &found));
  FindClose(search);
  return entries;
}
static void noteVoiceLanguage(const std::string &name) {
  if (gurumin::validLanguageName(name.c_str()) && !gurumin::isGameLanguage(name.c_str()) &&
      !gurumin::modNameListed(name, modLanguages))
    modLanguages.push_back(name);
}
static std::vector<std::string> voiceLanguages() {
  LockedState locked;
  return modLanguages;
}
// Linked folders (junctions, symbolic links) are not followed, so a link back to
// a parent folder cannot make the scan loop; nor are folders deeper than
// MaxFolderDepth. With voices set, only the files inside the PSP voice folders
// of that language are indexed; otherwise everything but the PSP voice folders.
static void indexFolder(const std::string &folder, const std::string &root, int depth,
                        unsigned &count, gurumin::PspVoiceFolder voices, bool insideVoices,
                        bool withSubFolders = true, bool lines = false) {
  bool voicesOnly = voices != gurumin::PspVoiceFolder::None;
  for (const FolderEntry &found : listFolder(folder)) {
    const std::string &name = found.name;
    std::string path = folder + "\\" + name;
    if (found.attributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (!withSubFolders)
        continue;
      gurumin::PspVoiceFolder kind = gurumin::pspVoiceFolder(name);
      if (depth == 1 && !_stricmp(name.c_str(), "Voice Lines"))
        continue; // indexed separately by language, never as ordinary files
      if (!voicesOnly && kind == gurumin::PspVoiceFolder::Japanese &&
          !(found.attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        noteVoiceLanguage("Japanese");
      if (name[0] == '.' || (kind != gurumin::PspVoiceFolder::None && kind != voices))
        continue;
      if (found.attributes & FILE_ATTRIBUTE_REPARSE_POINT)
        log("Mod files: %s is a linked folder, not searched", path.c_str());
      else if (depth >= MaxFolderDepth)
        log("Mod files: %s is more than %d folders deep, not searched", path.c_str(),
            MaxFolderDepth);
      else
        indexFolder(path, root, depth + 1, count, voices,
                    insideVoices || kind != gurumin::PspVoiceFolder::None);
      continue;
    }
    if (lines && (!gurumin::endsWithNoCase(name, ".itm") || !_stricmp(name.c_str(), "map.itm") ||
                  !_stricmp(name.c_str(), "sound.itm") || (found.attributes & FILE_ATTRIBUTE_REPARSE_POINT)))
      continue;
    if (voicesOnly && !insideVoices)
      continue;
    if (!voicesOnly && !_stricmp(name.c_str(), "outfit.ini"))
      outfitFiles.push_back(path);
    bool modScript = !voicesOnly && gurumin::endsWithNoCase(folder, "\\Scripts") &&
                     gurumin::endsWithNoCase(name, ".itm.txt");
    std::string scriptKey = (modScript || gurumin::languageTextFolder(root))
                                ? gurumin::textScriptGameName(name) : "";
    if (scriptKey.empty() && gurumin::modFileIgnored(name))
      continue;
    std::string key = scriptKey.empty() ? gurumin::modFileKey(name.c_str()) : scriptKey;
    auto existing = replacements.find(key);
    if (existing != replacements.end()) {
      Replacement &other = existing->second;
      bool sameRoot = other.folder == root && gurumin::languageTextFolder(root);
      if (sameRoot && !scriptKey.empty() && other.script.empty()) {
        other.path = path; // a text script wins over an .itm beside it
        other.script = path;
        continue;
      }
      if (sameRoot && scriptKey.empty() && !other.script.empty())
        continue;
      if (!other.pspVoice && !lines && !voicesOnly)
        log("Mod files: %s found twice, using %s", key.c_str(),
            (other.script.empty() ? other.path : other.script).c_str());
      continue;
    }
    Replacement &entry = replacements[key];
    entry.script = scriptKey.empty() ? "" : path;
    entry.path = path;
    entry.folder = root;
    entry.priority = indexingPriority;
    entry.check = gurumin::modFileCheckFor(key);
    entry.pspVoice = voicesOnly;
    ++count;
  }
}
// The mods in a mod folder: its sub-folders, except hidden and linked ones.
static std::vector<std::string> modsIn(const std::string &root) {
  std::vector<std::string> names;
  for (const FolderEntry &found : listFolder(root)) {
    const std::string &name = found.name;
    if (!(found.attributes & FILE_ATTRIBUTE_DIRECTORY) || name[0] == '.')
      continue;
    if (found.attributes & FILE_ATTRIBUTE_REPARSE_POINT)
      log("Mod files: %s\\%s is a linked folder, not searched", root.c_str(), name.c_str());
    else
      names.push_back(name);
  }
  return names;
}
static void addSearchedFolders(const std::string &root, bool managed, const char *modOrder,
                               const char *modsOff) {
  if (!managed) {
    searchedFolders.push_back({root, root, true});
    return;
  }
  searchedFolders.push_back({root, root, false});
  auto off = gurumin::modNameList(modsOff);
  for (const std::string &mod : gurumin::orderMods(modsIn(root), gurumin::modNameList(modOrder))) {
    if (gurumin::modNameListed(mod, off))
      log("Mod files: %s\\%s is switched off", root.c_str(), mod.c_str());
    else
      searchedFolders.push_back({root + "\\" + mod, root, true});
  }
}
// One flat set per language. Keep mod order, and fill absent lines from
// English before indexing this mod's ordinary files.
static void indexVoiceLines(const SearchedFolder &folder, unsigned &count) {
  std::string base = folder.path + "\\Voice Lines";
  DWORD attr = GetFileAttributesA(base.c_str());
  if (!(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
    return;
  WIN32_FIND_DATAA data;
  HANDLE find = FindFirstFileA((base + "\\*").c_str(), &data);
  if (find == INVALID_HANDLE_VALUE)
    return;
  std::string selected, english;
  do {
    const char *name = data.cFileName;
    if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || !gurumin::validLanguageName(name))
      continue;
    noteVoiceLanguage(name);
    if (!_stricmp(name, activeVoiceLanguage.c_str()))
      selected = name;
    else if (gurumin::isGameLanguage(name))
      english = name;
  } while (FindNextFileA(find, &data));
  FindClose(find);
  for (const auto &name : {selected, english})
    if (!name.empty())
      indexFolder(base + "\\" + name, folder.root, 3, count, gurumin::PspVoiceFolder::None,
                  false, false, true);
}
// A mod that is itself a PSP voice folder holds only voices.
static void indexSearchedFolder(const SearchedFolder &folder, unsigned &count,
                                gurumin::PspVoiceFolder voices) {
  if (!folder.withSubFolders) {
    indexFolder(folder.path, folder.root, 0, count, voices, false, false);
    return;
  }
  bool isMod = folder.path != folder.root;
  gurumin::PspVoiceFolder kind = isMod ? gurumin::pspVoiceFolder(folder.path.substr(folder.root.size() + 1))
                                       : gurumin::PspVoiceFolder::None;
  if (isMod && voices == gurumin::PspVoiceFolder::None) {
    if (kind == gurumin::PspVoiceFolder::Japanese)
      noteVoiceLanguage("Japanese");
    if (kind == gurumin::PspVoiceFolder::None)
      indexVoiceLines(folder, count);
  }
  if (kind != gurumin::PspVoiceFolder::None && kind != voices)
    return;
  indexFolder(folder.path, folder.root, isMod ? 1 : 0, count, voices, kind != gurumin::PspVoiceFolder::None);
}
static unsigned indexPspVoices(gurumin::PspVoiceFolder voices) {
  unsigned count = 0;
  for (const SearchedFolder &folder : searchedFolders)
    indexSearchedFolder(folder, count, voices);
  return count;
}
// Explicit PSP choices override loose mod files. In automatic mode loose
// mods keep priority, then the matching language, then the other set.
// Language pack folders are searched whole; the mod folders' sub-folders are
// mods, in the mod manager's order.
static void indexFolders(const std::string &languageList, const char *modList, const char *modOrder,
                         const char *modsOff, gurumin::PspVoiceFolder voices) {
  replacements.clear();
  searchedFolders.clear();
  outfitFiles.clear();
  std::string game = gameFolderA();
  for (bool managed : {false, true})
    for (const std::string &folder : gurumin::modFolderList(managed ? modList : languageList.c_str())) {
      std::string root = gurumin::modFolderAbsolute(folder) ? folder : game + folder;
      DWORD attributes = GetFileAttributesA(root.c_str());
      if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        continue;
      addSearchedFolders(root, managed, modOrder, modsOff);
    }
  bool follow = voices == gurumin::PspVoiceFolder::None;
  if (follow)
    voices = !_stricmp(activeVoiceLanguage.c_str(), "Japanese") ? gurumin::PspVoiceFolder::Japanese
                                                               : gurumin::PspVoiceFolder::English;
  unsigned voiceFiles = follow ? 0 : indexPspVoices(voices);
  for (const SearchedFolder &folder : searchedFolders) {
    unsigned count = 0;
    indexingPriority = unsigned(&folder - searchedFolders.data());
    indexSearchedFolder(folder, count, gurumin::PspVoiceFolder::None);
    if (count || folder.withSubFolders)
      log("Mod files: %u replacement file(s) in %s", count, folder.path.c_str());
  }
  if (follow)
    voiceFiles = indexPspVoices(voices);
  if (voiceFiles)
    log("Mod files: %u PSP voice file(s) from the %s folders", voiceFiles,
        voices == gurumin::PspVoiceFolder::English ? gurumin::PspVoiceFolderEnglish
                                                   : gurumin::PspVoiceFolderJapanese);
  indexPspVoices(voices == gurumin::PspVoiceFolder::Japanese ? gurumin::PspVoiceFolder::English
                                                           : gurumin::PspVoiceFolder::Japanese);
}
// The .itm cipher's key and table, from the game's .rdata.
static void readItmCipher() {
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  const char *key = reinterpret_cast<const char *>(base + gameRva(ItmKeyRva));
  itmCipherKnown = !IsBadReadPtr(key, 15) && memcmp(key, "GURUguruMinmIN_", 15) == 0 &&
                   !IsBadReadPtr(reinterpret_cast<void *>(base + gameRva(ItmTableRva)), 64);
  if (!itmCipherKnown)
    return;
  memcpy(itmCipher.key, key, 15);
  memcpy(itmCipher.table, reinterpret_cast<void *>(base + gameRva(ItmTableRva)), 64);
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
static std::string utf8Of(const std::wstring &text) {
  if (text.empty())
    return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(n > 0 ? n : 0), '\0');
  if (n > 0)
    WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), &out[0], n, nullptr, nullptr);
  return out;
}
static bool writeWholeFile(const std::string &path, const std::vector<uint8_t> &bytes) {
  HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  DWORD written = 0;
  bool good = WriteFile(file, bytes.data(), DWORD(bytes.size()), &written, nullptr) &&
              written == bytes.size();
  CloseHandle(file);
  return good;
}
// Encodes the text scripts found by indexFolders into .itm files in
// %TEMP%\Gurumin Enhanced Rendering, which then replace the game's files.
static void encodeTextScripts() {
  char temp[MAX_PATH];
  DWORD n = GetTempPathA(MAX_PATH, temp);
  std::string cache = n && n < MAX_PATH ? std::string(temp) + "Gurumin Enhanced Rendering" : "";
  bool cacheReady = !cache.empty();
  if (cacheReady)
    CreateDirectoryA(cache.c_str(), nullptr);
  for (auto it = replacements.begin(); it != replacements.end();) {
    const std::string &key = it->first;
    Replacement &entry = it->second;
    if (entry.script.empty()) {
      ++it;
      continue;
    }
    std::vector<uint8_t> file = readWholeFile(entry.script);
    const char *problem = !itmCipherKnown ? "the .itm cipher was not found in the game"
                          : !cacheReady   ? "there is no temporary folder"
                          : file.empty()  ? "it cannot be read (or is empty)"
                                          : nullptr;
    std::string encodedPath = cache + "\\" + key;
    if (!problem) {
      gurumin::ScriptText text = gurumin::scriptTextToGame(
          std::string(file.begin(), file.end()), unicode_text::gameBytesFor);
      if (!writeWholeFile(encodedPath, gurumin::itmEncode(text.bytes, key, itmCipher)))
        problem = "its encoded copy cannot be written to the temporary folder";
      else {
        log("Mod files: text script %s encoded as %s (%s)", entry.script.c_str(), key.c_str(),
            text.fromUtf8 ? "UTF-8" : "Shift-JIS");
        if (!text.missing.empty())
          log("Mod files: %s: %u character(s) left out, no code left for them: %.200s",
              entry.script.c_str(), unsigned(text.missing.size()), utf8Of(text.missing).c_str());
      }
    }
    if (problem) {
      log("Mod files: text script %s is not used, %s", entry.script.c_str(), problem);
      it = replacements.erase(it);
      continue;
    }
    entry.path = encodedPath;
    ++it;
  }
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
// The replacement for a game file, or nullptr for the game's own. Called with
// the state lock held, so the mode it reads is the one the index was built for.
static const char *replacementFor(const char *path, bool readOnly) {
  if (!modFilesOn() || !path || !readOnly || replacements.empty())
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
    log("Mod files: %s <- %s", key.c_str(), (entry.script.empty() ? entry.path : entry.script).c_str());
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
  std::string replacement;
  {
    LockedState locked;
    const char *use = replacementFor(path, gurumin::crtModeReadsOnly(mode));
    replacement = use ? use : "";
  }
  bool use = !replacement.empty();
  FILE *file = fsopen(use ? replacement.c_str() : path, mode, share);
  if (!file && use)
    file = fsopen(path, mode, share); // replacement unreadable: the game's file
  if (path) {
    LockedState locked;
    logOpen("fopen", path, use ? replacement.c_str() : nullptr, file != nullptr);
  }
  if (path && openObserver && gurumin::crtModeReadsOnly(mode))
    openObserver(path);
  return file;
}
static HMMIO WINAPI mmioOpenHook(LPSTR path, LPMMIOINFO info, DWORD flags) {
  GameOpenScope scope;
  std::string replacement;
  {
    LockedState locked;
    const char *use = replacementFor(path, gurumin::mmioFlagsReadOnly(flags));
    replacement = use ? use : "";
  }
  bool use = !replacement.empty();
  HMMIO handle = nullptr;
  if (use) {
    char copy[MAX_PATH] = {};
    snprintf(copy, sizeof(copy), "%s", replacement.c_str());
    handle = mmioOpen(copy, info, flags);
  }
  if (!handle)
    handle = mmioOpen(path, info, flags);
  if (path && gurumin::mmioFlagsReadOnly(flags)) {
    LockedState locked;
    logOpen("mmio", path, use ? replacement.c_str() : nullptr, handle != nullptr);
  }
  if (path && openObserver && gurumin::mmioFlagsReadOnly(flags))
    openObserver(path);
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
static bool createReadsOnly(DWORD access, DWORD disposition, DWORD flags) {
  constexpr DWORD readAccess = GENERIC_READ | FILE_GENERIC_READ;
  return disposition == OPEN_EXISTING && !(flags & FILE_FLAG_DELETE_ON_CLOSE) &&
         !(access & ~readAccess);
}
// The replacement for a path another module opens, "" for none.
static std::string otherReaderReplacement(const char *path, bool readOnly, const char *how) {
  if (insideGameOpen || !modFilesOn() || !inGameFolder(path))
    return {};
  LockedState locked;
  const char *use = replacementFor(path, readOnly);
  logOpen(how, path, use, true);
  return use ? use : "";
}
static HANDLE WINAPI createFileAHook(LPCSTR path, DWORD access, DWORD share,
                                     LPSECURITY_ATTRIBUTES security, DWORD disposition,
                                     DWORD flags, HANDLE templateFile) {
  std::string use =
      otherReaderReplacement(path, createReadsOnly(access, disposition, flags), "CreateFileA");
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
  if (!insideGameOpen && modFilesOn() && path)
    use = otherReaderReplacement(ansiPath(path).c_str(), createReadsOnly(access, disposition, flags),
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
  if (result == INVALID_FILE_ATTRIBUTES && !insideGameOpen && modFilesOn() && path) {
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
  if (!result && !insideGameOpen && modFilesOn() && path) {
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
  if (result == INVALID_HANDLE_VALUE && pattern && !insideGameOpen && modFilesOn()) {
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
  void *fsopenTarget = reinterpret_cast<void *>(base + gameRva(FsopenRva));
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

// A supported game build (Steam or GOG 1.4): its PE time stamp and the start of __fsopen
// (push 0xc; push <scope table>; call __SEH_prolog4). Checked once, before the
// hook overwrites those bytes.
static bool executableBytesMatch();
static bool executableMatches() {
  static const bool matches = executableBytesMatch();
  return matches;
}
static bool executableBytesMatch() {
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  auto nt = reinterpret_cast<IMAGE_NT_HEADERS *>(
      base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
  const uint8_t *code = reinterpret_cast<const uint8_t *>(base + gameRva(FsopenRva));
  return game_build::buildWithTimestamp(nt->FileHeader.TimeDateStamp) && code[0] == 0x6a && code[1] == 0x0c &&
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
      "- Music: bgm05.ogg (or .flac, .mp3, .wav) plays instead of bgm\\bgm05.de2, looping at\r\n"
      "  its LOOPSTART and LOOPEND tags (see the mod's README, Music).\r\n"
      "- An outfit.ini adds a custom outfit (see the mod's README, Custom outfits).\r\n"
      "- PSP outfit voices in a \"PSP Voices English\" or \"PSP Voices Japanese\" folder\r\n"
      "  follow Voices unless overridden. Custom lines go in Voice Lines\\<Language>\\.\r\n"
      "  A file that would fail is skipped (GuruminModern.log says why) and the game's own\r\n"
      "  file is used, so a broken file never closes the game.\r\n"
      "- PNG and JPEG images here are an HD texture pack of the lowest priority: packs in\r\n"
      "  textures\\ win over them, and over .iti textures here.\r\n"
      "- .txt, .ini and .md files and names starting with a dot are ignored.\r\n"
      "- Sub-folders are searched up to 16 levels deep. Linked folders (junctions,\r\n"
      "  symbolic links) are not followed: list another folder in ModFolders instead.\r\n"
      "- Each folder here is a mod. \"Manage mods...\" in the launcher (More settings)\r\n"
      "  switches mods on and off and sets their order: the higher mod wins when two\r\n"
      "  have the same file. Files directly in this folder win over all mods.\r\n"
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
// Sets the mode, folders and PSP voice folder, indexing the folders again when
// they changed; true when the file hooks are needed. Language pack folders come
// first and are used even when mod files are off.
static bool updateSettings(int mode, const char *modFolders, const char *modOrder, const char *modsOff,
                           const std::string &languageFolders, gurumin::PspVoiceFolder pspVoices,
                           const char *language = gurumin::GameLanguage) {
  bool modFoldersUsed = mode != gurumin::ModFilesOff && modFolders && *modFolders;
  std::string folders = languageFolders;
  if (modFoldersUsed)
    folders += (folders.empty() ? "" : ",") + std::string(modFolders);
  int effectiveMode = mode == gurumin::ModFilesOff && !languageFolders.empty() ? gurumin::ModFilesOn : mode;
  LockedState locked;
  bool changed = activeVoiceLanguage != language || effectiveMode != activeMode || activeFolders != folders || activeVoices != pspVoices ||
                 activeModOrder != modOrder || activeModsOff != modsOff;
  if (changed) {
    activeFolders = folders;
    activeModOrder = modOrder;
    activeModsOff = modsOff;
    activeVoices = pspVoices;
    activeVoiceLanguage = language;
    modLanguages.clear();
    if (effectiveMode != gurumin::ModFilesOff) {
      auto list = gurumin::modFolderList(modFolders);
      if (mode != gurumin::ModFilesOff && !list.empty() && !gurumin::modFolderAbsolute(list[0])) {
        std::string first = gameFolderA() + list[0];
        CreateDirectoryA(first.c_str(), nullptr);
        writeGuide(first);
      }
      if (!itmCipherKnown)
        readItmCipher();
      indexFolders(languageFolders, modFoldersUsed ? modFolders : "", modOrder, modsOff, pspVoices);
      encodeTextScripts();
    }
    else
      replacements.clear();
    if (effectiveMode == gurumin::ModFilesLog && !openLog)
      openLog = fopen((gameFolderA() + "GuruminModern-files.log").c_str(), "w");
    if (!itmCipherKnown)
      readItmCipher();
  }
  activeMode = effectiveMode;
  return changed && effectiveMode != gurumin::ModFilesOff && (!replacements.empty() || openLog);
}
// Reports the game's file opens to `observer`, installing the open hooks if
// mod files did not need them (they then pass every file through).
static bool watchOpens(void (*observer)(const char *)) {
  openObserver = observer;
  return installHooks();
}
// Called at start-up with the saved settings and again when the launcher's
// settings are accepted.
static void apply(int mode, const char *modFolders, const char *modOrder, const char *modsOff,
                  const std::string &languageFolders, gurumin::PspVoiceFolder pspVoices,
                  bool executableSupported, const char *language) {
  if (executableSupported && updateSettings(mode, modFolders, modOrder, modsOff, languageFolders, pspVoices, language))
    installHooks();
}
// The folders searched, in priority order (for the texture pack of mod folder
// images); a mod folder's own files come without its sub-folders.
static std::vector<SearchedFolder> folders() {
  LockedState locked;
  return modFilesOn() ? searchedFolders : std::vector<SearchedFolder>{};
}
// The mods (sub-folders) of the mod folders listed in `modFolders`, for the
// mod manager: name and full path, in priority order, each name once.
struct ModFolderEntry {
  std::string name, path;
};
static std::vector<ModFolderEntry> modsForManager(const char *modFolders, const char *modOrder) {
  std::vector<ModFolderEntry> mods;
  std::string game = gameFolderA();
  std::vector<std::string> names;
  std::vector<std::string> paths;
  for (const std::string &folder : gurumin::modFolderList(modFolders)) {
    std::string root = gurumin::modFolderAbsolute(folder) ? folder : game + folder;
    for (const std::string &name : modsIn(root))
      if (!gurumin::modNameListed(name, names)) {
        names.push_back(name);
        paths.push_back(root + "\\" + name);
      }
  }
  for (const std::string &name : gurumin::orderMods(names, gurumin::modNameList(modOrder)))
    for (size_t i = 0; i < names.size(); ++i)
      if (names[i] == name)
        mods.push_back({name, paths[i]});
  return mods;
}
// Whether a game file name has a usable replacement (costume models in mod\).
// The outfit.ini files in the mod folders (outfits.hpp), first folder first.
static std::vector<std::string> outfitDefinitions() {
  LockedState locked;
  return modFilesOn() ? outfitFiles : std::vector<std::string>{};
}
static bool hasReplacement(const char *name) {
  LockedState locked;
  return modFilesOn() && replacements.count(gurumin::modFileKey(name));
}
// The music file for a game track ("bgm05" -> ...\bgm05.ogg), or "" for the
// game's own. The first mod wins; within a mod the order of MusicExtensions.
static std::string musicReplacement(const std::string &track) {
  LockedState locked;
  if (!modFilesOn() || replacements.empty())
    return {};
  const Replacement *best = nullptr;
  for (const char *extension : gurumin::MusicExtensions) {
    auto found = replacements.find(track + extension);
    if (found != replacements.end() && (!best || found->second.priority < best->priority))
      best = &found->second;
  }
  return best ? best->path : std::string();
}
} // namespace mod_files
