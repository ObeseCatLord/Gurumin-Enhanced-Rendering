// Runs the mod files code (src/mod_files.hpp) on real folders in %TEMP%: the
// folder scan (nesting, linked folders) and file opens while the setting
// changes. Build after ./build.sh, from the repository folder:
//   i686-w64-mingw32-g++ -std=c++17 -O1 -static -Ivendor/minhook/include
//     tests/mod_files_test.cpp dist/buffer.o dist/hook.o dist/trampoline.o
//     dist/hde32.o dist/audio_decoders.o -o build/mod_files_test.exe -ladvapi32 -lgdi32 -lole32
//     -lwindowscodecs
#include "../src/display.cpp"
#include <cassert>
#include <share.h>
#include <thread>

static void writeText(const std::string &path, const char *text) {
  HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  assert(file != INVALID_HANDLE_VALUE);
  DWORD written = 0;
  WriteFile(file, text, DWORD(strlen(text)), &written, nullptr);
  CloseHandle(file);
}
static std::string readText(FILE *file) {
  char text[32] = {};
  size_t n = fread(text, 1, sizeof(text) - 1, file);
  return std::string(text, n);
}
static std::string readText(HANDLE file) {
  char text[32] = {};
  DWORD n = 0;
  ReadFile(file, text, sizeof(text) - 1, &n, nullptr);
  return std::string(text, n);
}
// Deletes a test folder; linked folders are removed as links, never followed.
static void removeTree(const std::string &folder) {
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA((folder + "\\*").c_str(), &found);
  if (search != INVALID_HANDLE_VALUE) {
    do {
      std::string name = found.cFileName;
      if (name == "." || name == "..")
        continue;
      std::string path = folder + "\\" + name;
      if (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
        RemoveDirectoryA(path.c_str());
      else if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        removeTree(path);
      else
        DeleteFileA(path.c_str());
    } while (FindNextFileA(search, &found));
    FindClose(search);
  }
  RemoveDirectoryA(folder.c_str());
}
static bool makeJunction(const std::string &link, const std::string &target) {
  std::string command = "cmd /c mklink /J \"" + link + "\" \"" + target + "\" >nul";
  return system(command.c_str()) == 0 &&
         (GetFileAttributesA(link.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT);
}
static std::string testFolder() {
  char temp[MAX_PATH];
  GetTempPathA(MAX_PATH, temp);
  std::string folder = std::string(temp) + "gurumin_mod_files_test_" +
                       std::to_string(GetCurrentProcessId());
  removeTree(folder);
  CreateDirectoryA(folder.c_str(), nullptr);
  return folder;
}

static void updateModFiles(int mode, const char *folder,
                           gurumin::PspVoiceFolder voices = gurumin::PspVoiceFolder::None,
                           const char *modOrder = "", const char *modsOff = "") {
  mod_files::updateSettings(mode, folder, modOrder, modsOff, "", voices);
}
static std::string replacementPath(const char *name) {
  auto found = mod_files::replacements.find(name);
  return found == mod_files::replacements.end() ? "" : found->second.path;
}

static void testFolderScan(const std::string &root) {
  std::string mod = root + "\\scan";
  CreateDirectoryA(mod.c_str(), nullptr);
  writeText(mod + "\\top.dat", "top");
  std::string folder = mod;
  for (int level = 1; level <= mod_files::MaxFolderDepth + 1; ++level) {
    folder += "\\" + std::to_string(level);
    CreateDirectoryA(folder.c_str(), nullptr);
    writeText(folder + "\\level" + std::to_string(level) + ".dat", "deep");
  }
  std::string outside = root + "\\outside";
  CreateDirectoryA(outside.c_str(), nullptr);
  writeText(outside + "\\linked.dat", "linked");
  assert(makeJunction(mod + "\\loop", mod));
  assert(makeJunction(mod + "\\elsewhere", outside));

  updateModFiles(gurumin::ModFilesOn, mod.c_str());
  assert(mod_files::hasReplacement("top.dat"));
  assert(mod_files::hasReplacement("level1.dat"));
  assert(mod_files::hasReplacement("level16.dat"));
  assert(!mod_files::hasReplacement("level17.dat"));
  assert(!mod_files::hasReplacement("linked.dat"));
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
  assert(!mod_files::hasReplacement("top.dat"));
}

// Only the chosen PSP voice folder is used; without a choice the English one.
static void testPspVoiceFolders(const std::string &root) {
  std::string mod = root + "\\voices";
  for (const char *language : {"English", "Japanese"}) {
    std::string folder = mod + "\\PSP Outfits\\PSP Voices " + language;
    CreateDirectoryA((mod).c_str(), nullptr);
    CreateDirectoryA((mod + "\\PSP Outfits").c_str(), nullptr);
    CreateDirectoryA(folder.c_str(), nullptr);
    writeText(folder + "\\pspv1331.itm", language);
  }
  writeText(mod + "\\PSP Outfits\\char02b13.it3", "model");
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::Japanese);
  assert(replacementPath("pspv1331.itm").find("PSP Voices Japanese") != std::string::npos);
  assert(mod_files::hasReplacement("char02b13.it3"));
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::English);
  assert(replacementPath("pspv1331.itm").find("PSP Voices English") != std::string::npos);
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::None);
  assert(replacementPath("pspv1331.itm").find("PSP Voices English") != std::string::npos);
  writeText(mod + "\\pspv1331.itm", "loose");
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::None);
  assert(replacementPath("pspv1331.itm") == mod + "\\pspv1331.itm");
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
}

static void testVoiceLanguage(const std::string &root) {
  using namespace gurumin;
  std::string mod = root + "\\localized", pack = mod + "\\Pack";
  for (auto dir : {mod, pack, pack + "\\Voice Lines", pack + "\\Voice Lines\\Japanese",
                   pack + "\\Voice Lines\\English", pack + "\\PSP Voices English",
                   pack + "\\PSP Voices Japanese", pack + "\\Scripts"})
    CreateDirectoryA(dir.c_str(), nullptr);
  for (std::string language : {"English", "Japanese"}) {
    writeText(pack + "\\Voice Lines\\" + language + "\\line.itm", "audio");
    writeText(pack + "\\PSP Voices " + language + "\\pspv1331.itm", "audio");
  }
  writeText(pack + "\\Voice Lines\\Japanese\\map.itm", "ignore");
  writeText(pack + "\\Voice Lines\\Japanese\\outfit.ini", "ignore");
  writeText(pack + "\\Voice Lines\\English\\extra.itm", "fallback");
  writeText(pack + "\\PSP Voices English\\pspv1332.itm", "fallback");
  writeText(pack + "\\Scripts\\scene.itm.txt", "script");
  writeText(pack + "\\Scripts\\readme.txt", "ignore");
  mod_files::indexFolders("", mod.c_str(), "", "", PspVoiceFolder::None);
  assert(mod_files::replacements.at("scene.itm").script == pack + "\\Scripts\\scene.itm.txt");
  assert(!mod_files::hasReplacement("readme.itm"));
  auto choose = [&](const char *language, PspVoiceFolder psp, const char *off = "") {
    mod_files::updateSettings(ModFilesOn, mod.c_str(), "", off, "", psp, language);
  };
  choose("Japanese", PspVoiceFolder::None);
  assert(modNameListed("Japanese", mod_files::voiceLanguages()));
  assert(replacementPath("line.itm") == pack + "\\Voice Lines\\Japanese\\line.itm");
  assert(replacementPath("extra.itm").find("English") != std::string::npos);
  assert(replacementPath("pspv1331.itm").find("Japanese") != std::string::npos);
  assert(replacementPath("pspv1332.itm").find("English") != std::string::npos);
  assert(!mod_files::hasReplacement("map.itm") && mod_files::outfitDefinitions().empty());
  choose("English", PspVoiceFolder::None);
  assert(replacementPath("line.itm").find("English") != std::string::npos);
  assert(replacementPath("pspv1331.itm").find("English") != std::string::npos);
  choose("Japanese", PspVoiceFolder::English);
  assert(replacementPath("line.itm").find("Japanese") != std::string::npos);
  assert(replacementPath("pspv1331.itm").find("English") != std::string::npos);
  choose("Japanese", PspVoiceFolder::None, "Pack");
  assert(mod_files::voiceLanguages().empty());
  assert(!mod_files::hasReplacement("line.itm") && !mod_files::hasReplacement("pspv1331.itm"));
  updateModFiles(ModFilesOff, mod.c_str());
}

// Mod manager: loose files win, then mods in ModOrder, then the rest by name;
// a switched-off mod gives no files, outfits or PSP voices.
static void testModOrder(const std::string &root) {
  std::string mod = root + "\\ordered";
  CreateDirectoryA(mod.c_str(), nullptr);
  for (const char *name : {"Alpha", "Beta", "Gamma", "Gamma\\PSP Voices English"})
    CreateDirectoryA((mod + "\\" + name).c_str(), nullptr);
  writeText(mod + "\\Alpha\\shared.dat", "alpha");
  writeText(mod + "\\Beta\\shared.dat", "beta");
  writeText(mod + "\\Beta\\loose.dat", "beta");
  writeText(mod + "\\loose.dat", "loose");
  writeText(mod + "\\Gamma\\outfit.ini", "[Outfit]");
  writeText(mod + "\\Gamma\\PSP Voices English\\pspv1331.itm", "voice");
  updateModFiles(gurumin::ModFilesOn, mod.c_str());
  assert(replacementPath("shared.dat") == mod + "\\Alpha\\shared.dat");
  assert(replacementPath("loose.dat") == mod + "\\loose.dat");
  assert(mod_files::outfitDefinitions().size() == 1);
  assert(mod_files::hasReplacement("pspv1331.itm"));
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::None, "beta|Missing");
  assert(replacementPath("shared.dat") == mod + "\\Beta\\shared.dat");
  assert(replacementPath("loose.dat") == mod + "\\loose.dat");
  auto searched = mod_files::folders();
  assert(searched.size() == 4 && !searched[0].withSubFolders && searched[1].path == mod + "\\Beta" &&
         searched[2].path == mod + "\\Alpha" && searched[3].path == mod + "\\Gamma");
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::None, "Beta", "BETA|gamma");
  assert(replacementPath("shared.dat") == mod + "\\Alpha\\shared.dat");
  assert(mod_files::outfitDefinitions().empty());
  assert(!mod_files::hasReplacement("pspv1331.itm"));
  assert(mod_files::folders().size() == 2);
  auto listed = mod_files::modsForManager(mod.c_str(), "Gamma");
  assert(listed.size() == 3 && listed[0].name == "Gamma" && listed[1].name == "Alpha" &&
         listed[2].name == "Beta" && listed[1].path == mod + "\\Alpha");
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
}

// The first mod with a track wins, whatever its extension; within a mod .ogg
// comes before .mp3, also when they are in different sub-folders.
static void testMusicOrder(const std::string &root) {
  std::string mod = root + "\\music";
  for (const char *name : {"", "\\A", "\\A\\one", "\\A\\two", "\\B"})
    CreateDirectoryA((mod + name).c_str(), nullptr);
  writeText(mod + "\\A\\one\\bgm01.mp3", "a");
  writeText(mod + "\\A\\two\\bgm01.ogg", "a");
  writeText(mod + "\\A\\one\\bgm02.wav", "a");
  writeText(mod + "\\B\\bgm02.ogg", "b");
  updateModFiles(gurumin::ModFilesOn, mod.c_str());
  assert(mod_files::musicReplacement("bgm01") == mod + "\\A\\two\\bgm01.ogg");
  assert(mod_files::musicReplacement("bgm02") == mod + "\\A\\one\\bgm02.wav");
  assert(mod_files::musicReplacement("bgm03").empty());
  updateModFiles(gurumin::ModFilesOn, mod.c_str(), gurumin::PspVoiceFolder::None, "B");
  assert(mod_files::musicReplacement("bgm02") == mod + "\\B\\bgm02.ogg");
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
}

// Names the system's code page cannot hold never reach the game as "?".
static void testForeignNames(const std::string &root) {
  std::string mod = root + "\\foreign";
  CreateDirectoryA(mod.c_str(), nullptr);
  std::wstring wide = mod_files::widePath(mod), folder = wide + L"\\\u8863\u88c5";
  assert(CreateDirectoryW(folder.c_str(), nullptr));
  auto write = [](const std::wstring &path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    assert(file != INVALID_HANDLE_VALUE);
    CloseHandle(file);
  };
  write(folder + L"\\inside.dat");
  write(wide + L"\\\u8863.dat");
  write(wide + L"\\plain.dat");
  updateModFiles(gurumin::ModFilesOn, mod.c_str());
  assert(mod_files::hasReplacement("plain.dat"));
  for (const auto &entry : mod_files::replacements) {
    assert(entry.second.path.find('?') == std::string::npos);
    assert(GetFileAttributesA(entry.second.path.c_str()) != INVALID_FILE_ATTRIBUTES);
  }
  printf("foreign folder %s\n", mod_files::hasReplacement("inside.dat") ? "used" : "skipped");
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
  DeleteFileW((folder + L"\\inside.dat").c_str());
  RemoveDirectoryW(folder.c_str());
  DeleteFileW((wide + L"\\\u8863.dat").c_str());
}

// A replacement that cannot be opened falls back to the game's file.
static void testUnreadableReplacement(const std::string &root) {
  std::string game = root + "\\game", mod = root + "\\gone";
  CreateDirectoryA(game.c_str(), nullptr);
  CreateDirectoryA(mod.c_str(), nullptr);
  writeText(game + "\\gone.bin", "game");
  writeText(mod + "\\gone.bin", "mod");
  updateModFiles(gurumin::ModFilesOn, mod.c_str());
  DeleteFileA((mod + "\\gone.bin").c_str());
  FILE *file = mod_files::fsopenHook((game + "\\gone.bin").c_str(), "rb", _SH_DENYNO);
  assert(file);
  assert(readText(file) == "game");
  fclose(file);
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
}

static void testReadOnlyRedirect(const std::string &root) {
  std::string game = root + "\\read-only-game", mod = root + "\\read-only-mod";
  CreateDirectoryA(game.c_str(), nullptr);
  CreateDirectoryA(mod.c_str(), nullptr);
  std::string original = game + "\\test.bin", replacement = mod + "\\test.bin";
  auto originalWide = mod_files::widePath(original);
  mod_files::gameFolder = game + "\\";
  writeText(replacement, "mod");
  updateModFiles(gurumin::ModFilesOn, mod.c_str());

  assert(mod_files::createReadsOnly(0, OPEN_EXISTING, 0));
  assert(mod_files::createReadsOnly(FILE_GENERIC_READ, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN));
  assert(!mod_files::createReadsOnly(GENERIC_READ, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE));
  assert(!mod_files::createReadsOnly(GENERIC_READ, OPEN_ALWAYS, 0));
  assert(!mod_files::createReadsOnly(MAXIMUM_ALLOWED, OPEN_EXISTING, 0));
  assert(!mod_files::createReadsOnly(WRITE_DAC, OPEN_EXISTING, 0));
  assert(!mod_files::createReadsOnly(WRITE_OWNER, OPEN_EXISTING, 0));

  for (bool wide : {false, true}) {
    auto open = [&](DWORD access, DWORD flags) {
      constexpr DWORD share = FILE_SHARE_READ | FILE_SHARE_DELETE;
      return wide ? mod_files::createFileWHook(originalWide.c_str(), access, share, nullptr,
                                               OPEN_EXISTING, flags, nullptr)
                  : mod_files::createFileAHook(original.c_str(), access, share, nullptr,
                                               OPEN_EXISTING, flags, nullptr);
    };
    writeText(original, "game");
    HANDLE file = open(GENERIC_READ, FILE_ATTRIBUTE_NORMAL);
    assert(file != INVALID_HANDLE_VALUE && readText(file) == "mod");
    CloseHandle(file);
    for (DWORD access : {DWORD(FILE_WRITE_ATTRIBUTES), DWORD(FILE_WRITE_EA)}) {
      file = open(GENERIC_READ | access, FILE_ATTRIBUTE_NORMAL);
      assert(file != INVALID_HANDLE_VALUE && readText(file) == "game");
      CloseHandle(file);
    }
    file = open(GENERIC_READ, FILE_FLAG_DELETE_ON_CLOSE);
    assert(file != INVALID_HANDLE_VALUE && readText(file) == "game");
    CloseHandle(file);
    assert(GetFileAttributesA(original.c_str()) == INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesA(replacement.c_str()) != INVALID_FILE_ATTRIBUTES);
  }
  updateModFiles(gurumin::ModFilesOff, mod.c_str());
}

// Readers on several threads open a game file while the setting is switched
// between off, on and logging and between two mod folders: every open gets
// the game's file or a replacement, never nothing.
static void testSettingChangesDuringReads(const std::string &root) {
  std::string game = root + "\\game", first = root + "\\first", second = root + "\\second";
  CreateDirectoryA(game.c_str(), nullptr);
  CreateDirectoryA(first.c_str(), nullptr);
  CreateDirectoryA(second.c_str(), nullptr);
  std::string gameFile = game + "\\data.bin";
  mod_files::gameFolder = game + "\\";
  writeText(gameFile, "game");
  writeText(first + "\\data.bin", "first");
  writeText(second + "\\data.bin", "second");

  std::atomic<bool> stop{false};
  std::atomic<int> failures{0}, gameReads{0}, modReads{0};
  auto countRead = [&](const std::string &text) {
    if (text == "game")
      ++gameReads;
    else if (text == "first" || text == "second")
      ++modReads;
    else
      ++failures;
  };
  auto readThroughFopen = [&] {
    while (!stop) {
      FILE *file = mod_files::fsopenHook(gameFile.c_str(), "rb", _SH_DENYNO);
      if (!file) {
        ++failures;
        continue;
      }
      countRead(readText(file));
      fclose(file);
    }
  };
  auto readThroughCreateFile = [&] {
    while (!stop) {
      HANDLE file = mod_files::createFileAHook(gameFile.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                               nullptr);
      if (file == INVALID_HANDLE_VALUE) {
        ++failures;
        continue;
      }
      countRead(readText(file));
      CloseHandle(file);
    }
  };
  std::vector<std::thread> readers;
  for (int i = 0; i < 3; ++i) {
    readers.emplace_back(readThroughFopen);
    readers.emplace_back(readThroughCreateFile);
  }
  const int modes[] = {gurumin::ModFilesOn, gurumin::ModFilesOff, gurumin::ModFilesLog,
                       gurumin::ModFilesOn};
  for (int round = 0; round < 400; ++round) {
    const std::string &folder = round % 2 ? first : second;
    updateModFiles(modes[round % 4], folder.c_str());
    Sleep(round % 3);
  }
  stop = true;
  for (std::thread &reader : readers)
    reader.join();
  updateModFiles(gurumin::ModFilesOff, first.c_str());
  printf("mod files: %d game reads, %d replacement reads, %d failures\n", gameReads.load(),
         modReads.load(), failures.load());
  assert(failures == 0);
  assert(gameReads > 0 && modReads > 0);
}

int main() {
  mod_files::fsopen = _fsopen;
  mod_files::createFileA = CreateFileA;
  mod_files::createFileW = CreateFileW;
  std::string root = testFolder();
  testFolderScan(root);
  testPspVoiceFolders(root);
  testVoiceLanguage(root);
  testModOrder(root);
  testMusicOrder(root);
  testForeignNames(root);
  testUnreadableReplacement(root);
  testReadOnlyRedirect(root);
  testSettingChangesDuringReads(root);
  if (mod_files::openLog) {
    fclose(mod_files::openLog);
    mod_files::openLog = nullptr;
    DeleteFileA((mod_files::gameFolderA() + "GuruminModern-files.log").c_str());
  }
  removeTree(root);
  puts("mod files tests passed");
  return 0;
}
