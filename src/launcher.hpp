// Original MFC launcher adapter. Included after executable verification
// helpers. The loader-lock bootstrap only swaps one identified import pointer.
// All file access, verification, configuration and UI work happens outside
// DllMain (mod files start at the C runtime's first GetCommandLineA call).
static char modernIni[MAX_PATH];
static bool modernIniPath() {
  if (modernIni[0])
    return true;
  DWORD n = GetModuleFileNameA(nullptr, modernIni, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(modernIni, '\\') : nullptr;
  if (!slash || size_t(slash - modernIni) + 20 >= MAX_PATH) {
    modernIni[0] = 0;
    return false;
  }
  strcpy(slash + 1, "GuruminModern.ini");
  return true;
}
static bool steamFrame();
// The costume unlock word the game last reported (written by costume.hpp
// when it changes); -1 until the game has run once with this mod.
static long long knownCostumeUnlocks = -1;
// A mod list into its setting; one too long is cut between two names.
static void keepModNames(char (&names)[sizeof(gurumin::ModernSettings::modOrder)],
                         const std::string &list, const char *key) {
  std::string fitting = gurumin::fitModNames(list, sizeof(names));
  if (fitting.size() < list.size())
    log("Mod files: %s is longer than %u characters, its last mods are left out", key,
        unsigned(sizeof(names) - 1));
  snprintf(names, sizeof(names), "%s", fitting.c_str());
}
static void readModFileSettings(gurumin::ModernSettings &s, const char *ini) {
  int mode = int(GetPrivateProfileIntA("GuruminModern", "ModFiles", gurumin::ModFilesOn, ini));
  s.modFiles = gurumin::validModFiles(mode) ? mode : gurumin::ModFilesOn;
  char folders[sizeof(s.modFolders)] = {};
  GetPrivateProfileStringA("GuruminModern", "ModFolders", "mod", folders, sizeof(folders), ini);
  snprintf(s.modFolders, sizeof(s.modFolders), "%s", folders);
  auto readNames = [&](const char *key, char (&names)[sizeof(s.modOrder)]) {
    std::vector<char> text(sizeof(names) * 4);
    GetPrivateProfileStringA("GuruminModern", key, "", text.data(), DWORD(text.size()), ini);
    keepModNames(names, text.data(), key);
  };
  readNames("ModOrder", s.modOrder);
  readNames("ModsOff", s.modsOff);
  int voices = int(GetPrivateProfileIntA("GuruminModern", "PspOutfitVoices",
                                         gurumin::PspOutfitVoicesMod, ini));
  s.pspOutfitVoices = gurumin::validPspOutfitVoices(voices) ? voices : gurumin::PspOutfitVoicesMod;
  auto readLanguage = [&](const char *key, char (&language)[32]) {
    char name[32] = {};
    GetPrivateProfileStringA("GuruminModern", key, gurumin::GameLanguage, name, sizeof(name), ini);
    snprintf(language, sizeof(language), "%s",
             gurumin::isGameLanguage(name) ? gurumin::GameLanguage : name);
  };
  readLanguage("TextLanguage", s.textLanguage);
  readLanguage("VoiceLanguage", s.voiceLanguage);
  char ghostFile[sizeof(s.ghostFile)] = {};
  GetPrivateProfileStringA("GuruminModern", "GhostFile", "", ghostFile, sizeof(ghostFile), ini);
  snprintf(s.ghostFile, sizeof(s.ghostFile), "%s",
           gurumin::validGhostFileName(ghostFile) ? ghostFile : "");
}
// The game reads its map script and font once, early, so the text language
// only changes before the game has started (the launcher) or after a restart;
// voices change at once.
static char runningTextLanguage[32];
static gurumin::PspVoiceFolder chosenPspVoiceFolder(int pspOutfitVoices) {
  if (pspOutfitVoices == gurumin::PspOutfitVoicesEnglishFolder)
    return gurumin::PspVoiceFolder::English;
  if (pspOutfitVoices == gurumin::PspOutfitVoicesJapaneseFolder)
    return gurumin::PspVoiceFolder::Japanese;
  return gurumin::PspVoiceFolder::None;
}
static void applyReplacementFiles(const gurumin::ModernSettings &s, bool textLanguageToo) {
  if (textLanguageToo || !runningTextLanguage[0])
    snprintf(runningTextLanguage, sizeof(runningTextLanguage), "%s", s.textLanguage);
  unicode_text::useTextLanguage(runningTextLanguage);
  mod_files::apply(s.modFiles, s.modFolders, s.modOrder, s.modsOff,
                   gurumin::languageFolders(runningTextLanguage, s.voiceLanguage),
                   chosenPspVoiceFolder(s.pspOutfitVoices), mod_files::executableMatches(), s.voiceLanguage);
  outfits::modFilesChanged();
  if (textLanguageToo)
    menu_text::apply(runningTextLanguage);
}
// Language packs in languages\ that have a text (or voices) folder, by name.
static std::vector<std::string> installedLanguages(const char *part) {
  std::vector<std::string> names;
  if (!modernIniPath())
    return names;
  if (!_stricmp(part, "voices"))
    names = mod_files::voiceLanguages();
  std::string game(modernIni, strrchr(modernIni, '\\') + 1);
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA((game + "languages\\*").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return names;
  do {
    std::string folder = game + "languages\\" + found.cFileName + "\\" + part;
    DWORD attributes = GetFileAttributesA(folder.c_str());
    if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
        gurumin::validLanguageName(found.cFileName) && !gurumin::isGameLanguage(found.cFileName) &&
        attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
      if (!gurumin::modNameListed(found.cFileName, names))
        names.push_back(found.cFileName);
  } while (FindNextFileA(search, &found));
  FindClose(search);
  std::sort(names.begin(), names.end());
  return names;
}
static void loadModernSettings() {
  modernSettings = {};
  if (!modernIniPath())
    return;
  auto read = [](const char *key, int fallback) {
    return int(
        GetPrivateProfileIntA("GuruminModern", key, fallback, modernIni));
  };
  gurumin::Resolution r{read("Width", 0), read("Height", 0)};
  // A direct DLL install has no patched executable or saved resolution yet.
  // Use the desktop until the user chooses a resolution in the native launcher.
  if (r.width == 0 && r.height == 0)
    r = {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
  if (gurumin::validResolution(r))
    modernSettings.resolution = r;
  int cap = read("FrameCap", 0);
  if (gurumin::validFrameCap(cap))
    modernSettings.frameCap = cap;
  modernSettings.freeCamera = read("FreeCamera", 0) != 0;
  // The obsolete interiors-only key has different semantics; absent new keys
  // use the town exclusion default instead of inheriting that preference.
  modernSettings.cameraOutOfTownOnly = read("CameraOutOfTownOnly", 1) != 0;
  modernSettings.invertX = read("InvertCameraX", 1) != 0;
  modernSettings.invertY = read("InvertCameraY", 0) != 0;
  modernSettings.cameraYawSpeed =
      std::clamp(read("CameraYawSpeed", 120), 30, 360);
  modernSettings.cameraPitchSpeed =
      std::clamp(read("CameraPitchSpeed", 90), 30, 180);
  modernSettings.cameraDeadzone =
      std::clamp(read("CameraDeadzone", 8689), 0, 29490);
  modernSettings.cameraDistance =
      gurumin::clampCameraDistance(read("CameraDistance", 100));
  modernSettings.cameraStickZoom = read("CameraStickZoom", 0) != 0;
  modernSettings.cameraWheelZoom = std::clamp(read("CameraWheelZoom", 1), 0, 2);
  int zoomIn = read("CameraZoomInKey", 0x21), zoomOut = read("CameraZoomOutKey", 0x22);
  modernSettings.cameraZoomInKey = zoomIn > 0 && zoomIn < 255 ? zoomIn : 0x21;
  modernSettings.cameraZoomOutKey = zoomOut > 0 && zoomOut < 255 ? zoomOut : 0x22;
  int softness = read("ShadowSoftness", 0);
  if (softness >= 0 && softness <= 2)
    modernSettings.shadowSoftness = softness;
  int shadow = read("ShadowResolution", 256);
  if (gurumin::validShadowResolution(shadow))
    modernSettings.shadowResolution = shadow;
  int renderScale = read("RenderScale", 100);
  if (gurumin::validRenderScale(renderScale))
    modernSettings.renderScale = renderScale;
  int aa = read("AntiAliasing", 0);
  if (gurumin::validAntiAliasing(aa))
    modernSettings.antiAliasing = aa;
  modernSettings.uiFiltering = read("UIFiltering", 1) != 0;
  modernSettings.worldFiltering = read("WorldFiltering", 1) != 0;
  modernSettings.vrEnabled = gurumin::vrEnabledByDefault(read("VREnabled", -1), steamFrame());
  int vrScale = read("VRScale", 0);
  if (gurumin::validVrScale(vrScale))
    modernSettings.vrScale = vrScale;
  modernSettings.vrSnapTurn = read("VRFirstPersonSnapTurn", 1) != 0;
  int palm = read("VRPalmHud", 1);
  if (gurumin::validVrPalmHud(palm))
    modernSettings.vrPalmHud = palm;
  int turn = read("VRSmoothTurnSpeed", 120);
  if (gurumin::validVrTurnSpeed(turn))
    modernSettings.vrTurnSpeed = turn;
  int look = read("CostumeLook", gurumin::CostumeLookEquipped);
  if (gurumin::validCostumeLook(look))
    modernSettings.costumeLook = look;
  int voices = read("PspOutfitVoices", gurumin::PspOutfitVoicesMod);
  if (gurumin::validPspOutfitVoices(voices))
    modernSettings.pspOutfitVoices = voices;
  int unlocks = read("KnownCostumeUnlocks", -1);
  knownCostumeUnlocks = unlocks >= 0 ? unlocks : -1;
  modernSettings.seasonalOutfitsAllYear = read("SeasonalOutfitsAllYear", 0) != 0;
  int speedrunTimer = read("SpeedrunTimer", gurumin::SpeedrunTimerOff);
  if (gurumin::validSpeedrunTimer(speedrunTimer))
    modernSettings.speedrunTimer = speedrunTimer;
  int speedrunSplits = read("SpeedrunSplits", gurumin::SpeedrunSplitsClears);
  if (gurumin::validSpeedrunSplits(speedrunSplits))
    modernSettings.speedrunSplits = speedrunSplits;
  int ghostParin = read("GhostParin", gurumin::GhostOff);
  if (gurumin::validGhostMode(ghostParin))
    modernSettings.ghostParin = ghostParin;
  int tracker = read("CollectionTracker", gurumin::CollectionOff);
  if (gurumin::validCollectionTracker(tracker))
    modernSettings.collectionTracker = tracker;
  modernSettings.playStatistics = read("PlayStatistics", 0) != 0;
  int randomizer = read("Randomizer", gurumin::RandomizerOff);
  if (gurumin::validRandomizer(randomizer))
    modernSettings.randomizer = randomizer;
  modernSettings.randomizerSeed = std::max(0, read("RandomizerSeed", 0));
  int outfitColours = read("OutfitColours", gurumin::OutfitColoursOriginal);
  if (gurumin::validOutfitColours(outfitColours))
    modernSettings.outfitColours = outfitColours;
  modernSettings.outfitHue = read("OutfitHue", 0);
  modernSettings.outfitSaturation = read("OutfitSaturation", 100);
  modernSettings.outfitBrightness = read("OutfitBrightness", 100);
  int rankMeter = read("RankMeter", gurumin::RankMeterOff);
  if (gurumin::validRankMeter(rankMeter))
    modernSettings.rankMeter = rankMeter;
  int parinSize = read("ParinSize", gurumin::ParinSizeNormal);
  if (gurumin::validParinSize(parinSize))
    modernSettings.parinSize = parinSize;
  int gravity = read("Gravity", gurumin::GravityNormal);
  if (gurumin::validGravity(gravity))
    modernSettings.gravity = gravity;
  modernSettings.oneHitKills = read("OneHitKills", 0) != 0;
  int damageTaken = read("DamageTaken", gurumin::DamageTakenNormal);
  if (gurumin::validDamageTaken(damageTaken))
    modernSettings.damageTaken = damageTaken;
  modernSettings.sharpText = read("SharpText", 0) != 0;
  modernSettings.sharpTextBold = read("SharpTextBold", 0) != 0;
  int textSize = read("SharpTextSize", 100);
  if (gurumin::validSharpTextSize(textSize))
    modernSettings.sharpTextSize = textSize;
  int textEdge = read("SharpTextEdge", 0);
  if (gurumin::validSharpTextEdge(textEdge))
    modernSettings.sharpTextEdge = textEdge;
  char face[64] = {};
  GetPrivateProfileStringA("GuruminModern", "SharpTextFont", "", face, sizeof(face), modernIni);
  if (gurumin::validSharpTextFont(face))
    strcpy(modernSettings.sharpTextFont, face);
  int textureMode = read("Textures", 1);
  modernSettings.textures = textureMode >= 0 && textureMode <= 2 ? textureMode : 1;
  char packs[sizeof(modernSettings.texturePacks)] = {};
  GetPrivateProfileStringA("GuruminModern", "TexturePacks", "*", packs, sizeof(packs), modernIni);
  if (packs[0])
    strcpy(modernSettings.texturePacks, packs);
  readModFileSettings(modernSettings, modernIni);
}
// Proton (Wine): Linux PCs, Steam Deck and Steam Frame.
static bool runningUnderWine() {
  HMODULE ntdll = GetModuleHandleA("ntdll.dll");
  return ntdll && GetProcAddress(ntdll, "wine_get_version");
}
// Steam Frame: the Windows game runs under Proton (Wine) with x86 emulation
// on an Arm64 device. Only there does VR default to on; Windows PCs, Linux PCs
// and Steam Deck keep flat play unless VR is chosen.
static bool steamFrame() {
  static int cached = -1;
  if (cached >= 0)
    return cached != 0;
  bool wine = runningUnderWine();
  USHORT process = 0, native = 0;
  using IsWow64Process2Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
  auto query = reinterpret_cast<IsWow64Process2Fn>(reinterpret_cast<void *>(
      GetProcAddress(GetModuleHandleA("kernel32.dll"), "IsWow64Process2")));
  bool arm64 = query && query(GetCurrentProcess(), &process, &native) &&
               native == 0xAA64; // IMAGE_FILE_MACHINE_ARM64
  cached = wine && arm64;
  log("Platform wine=%d nativeMachine=%04x steamFrame=%d", int(wine), unsigned(native),
      cached);
  return cached != 0;
}
// The in-game camera distance is a single key; other settings stay untouched.
static void saveCameraDistance(int percent) {
  if (!modernIniPath())
    return;
  char text[16];
  snprintf(text, sizeof(text), "%d", gurumin::clampCameraDistance(percent));
  if (!WritePrivateProfileStringA("GuruminModern", "CameraDistance", text, modernIni))
    log("Camera distance save error=%lu", (unsigned long)GetLastError());
}
template <class Write> static bool updateModernIni(Write write) {
  if (!modernIniPath())
    return false;
  char folder[MAX_PATH], temp[MAX_PATH];
  strcpy(folder, modernIni);
  *strrchr(folder, '\\') = 0;
  if (!GetTempFileNameA(folder, "gmo", 0, temp)) {
    log("Settings save temp creation error=%lu", (unsigned long)GetLastError());
    return false;
  }
  bool ok = GetFileAttributesA(modernIni) == INVALID_FILE_ATTRIBUTES ||
            CopyFileA(modernIni, temp, FALSE);
  if (!ok)
    log("Settings save copy error=%lu", (unsigned long)GetLastError());
  if (ok)
    ok = write(temp);
  // Keep unrelated settings, comments and advanced controller preferences.
  if (ok) {
    // The profile-cache flush returns zero even on success (Win32 contract).
    WritePrivateProfileStringA(nullptr, nullptr, nullptr, temp);
    HANDLE file = CreateFileA(temp, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ok = file != INVALID_HANDLE_VALUE;
    if (ok) {
      ok = FlushFileBuffers(file) != FALSE;
      CloseHandle(file);
    }
    if (!ok)
      log("Settings save file flush error=%lu", (unsigned long)GetLastError());
  }
  if (ok) {
    ok = MoveFileExA(temp, modernIni,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok)
      log("Settings save replace error=%lu", (unsigned long)GetLastError());
  }
  if (!ok)
    DeleteFileA(temp);
  return ok;
}
static bool saveModernSettings(const gurumin::ModernSettings &s) {
  return updateModernIni([&](const char *temp) {
    bool ok = true;
    auto write = [&](const char *key, int value) {
      char text[24];
      snprintf(text, sizeof(text), "%d", value);
      if (ok) {
        ok = WritePrivateProfileStringA("GuruminModern", key, text, temp) != FALSE;
        if (!ok)
          log("Settings save key=%s error=%lu", key, (unsigned long)GetLastError());
      }
    };
    write("Width", s.resolution.width);
    write("Height", s.resolution.height);
    write("FrameCap", s.frameCap);
    write("FreeCamera", s.freeCamera);
    write("CameraOutOfTownOnly", s.cameraOutOfTownOnly);
    write("InvertCameraX", s.invertX);
    write("InvertCameraY", s.invertY);
    write("ShadowResolution", s.shadowResolution);
    write("ShadowSoftness", s.shadowSoftness);
    write("AntiAliasing", s.antiAliasing);
    write("RenderScale", s.renderScale);
    write("UIFiltering", s.uiFiltering);
    write("WorldFiltering", s.worldFiltering);
    write("VREnabled", s.vrEnabled);
    write("VRScale", s.vrScale);
    write("VRFirstPersonSnapTurn", s.vrSnapTurn);
    write("VRPalmHud", s.vrPalmHud);
    write("VRSmoothTurnSpeed", s.vrTurnSpeed);
    write("CostumeLook", s.costumeLook);
    write("PspOutfitVoices", s.pspOutfitVoices);
    write("SeasonalOutfitsAllYear", s.seasonalOutfitsAllYear);
    write("SharpText", s.sharpText);
    write("SharpTextSize", s.sharpTextSize);
    write("SharpTextEdge", s.sharpTextEdge);
    write("Textures", s.textures);
    write("ModFiles", s.modFiles);
    write("SpeedrunTimer", s.speedrunTimer);
    write("SpeedrunSplits", s.speedrunSplits);
    write("GhostParin", s.ghostParin);
    write("CollectionTracker", s.collectionTracker);
    write("PlayStatistics", s.playStatistics);
    write("Randomizer", s.randomizer);
    write("RandomizerSeed", s.randomizerSeed);
    write("OutfitColours", s.outfitColours);
    write("OutfitHue", s.outfitHue);
    write("OutfitSaturation", s.outfitSaturation);
    write("OutfitBrightness", s.outfitBrightness);
    write("RankMeter", s.rankMeter);
    write("ParinSize", s.parinSize);
    write("Gravity", s.gravity);
    write("OneHitKills", s.oneHitKills);
    write("DamageTaken", s.damageTaken);
    for (auto [key, language] : {std::pair{"TextLanguage", s.textLanguage},
                                  std::pair{"VoiceLanguage", s.voiceLanguage},
                                  std::pair{"ModOrder", s.modOrder},
                                  std::pair{"ModsOff", s.modsOff},
                                  std::pair{"GhostFile", s.ghostFile}})
      if (ok) {
        ok = WritePrivateProfileStringA("GuruminModern", key, language, temp) != FALSE;
        if (!ok)
          log("Settings save key=%s error=%lu", key, (unsigned long)GetLastError());
      }
    if (ok && gurumin::validSharpTextFont(s.sharpTextFont)) {
      ok = WritePrivateProfileStringA("GuruminModern", "SharpTextFont", s.sharpTextFont, temp) != FALSE;
      if (!ok)
        log("Settings save key=SharpTextFont error=%lu", (unsigned long)GetLastError());
    }
    return ok;
  });
}
using CreateDialogFn = HWND(WINAPI *)(HINSTANCE, LPCDLGTEMPLATEA, HWND, DLGPROC,
                                      LPARAM);
using EndDialogFn = BOOL(WINAPI *)(HWND, INT_PTR);
static CreateDialogFn originalCreateDialog;
static EndDialogFn originalEndDialog;
static HWND launcherWindow, graphicsPage, resolutionCombo, capCombo,
    freeCameraCheck, outOfTownOnlyCheck, invertXCheck, invertYCheck, vrCheck,
    vrScaleCombo;
static WNDPROC launcherProc;
static WNDPROC graphicsProc;
static std::vector<gurumin::Resolution> launcherModes;
static gurumin::ModernSettings launcherDraft;
static bool pendingAcceptance, acceptedSettings;

// Fonts offered for sharp text: a few common ones first, then every other
// scalable family (installed or in the `fonts` folder), plus the saved one.
static std::vector<std::string> sharpTextFonts;
static int CALLBACK fontFound(const LOGFONTA *font, const TEXTMETRICA *, DWORD type,
                              LPARAM found) {
  // GDI marks TrueType and OpenType outlines with this flag. Other font
  // types need not provide the extended metrics structure.
  if (type & TRUETYPE_FONTTYPE)
    reinterpret_cast<std::vector<std::string> *>(found)->push_back(font->lfFaceName);
  return 1;
}
// Families matching `name` ("" for all); Japanese fonts report their
// localized names on a Japanese system.
static std::vector<std::string> scalableFonts(const char *name) {
  std::vector<std::string> found;
  if (HDC screen = GetDC(nullptr)) {
    LOGFONTA lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    strncpy(lf.lfFaceName, name, LF_FACESIZE - 1);
    EnumFontFamiliesExA(screen, &lf, fontFound, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, screen);
  }
  return found;
}
static void listSharpTextFonts(const char *saved) {
  sharp_text::loadFontFolder();
  std::vector<std::string> preferred, aliases;
  for (const char *name : {"MS PGothic", "Meiryo UI", "Yu Gothic UI", "Segoe UI", "Arial",
                           "Verdana", "Tahoma", "Trebuchet MS", "Georgia", "Comic Sans MS"}) {
    auto names = scalableFonts(name);
    if (names.empty())
      continue;
    preferred.push_back(name);
    aliases.insert(aliases.end(), names.begin(), names.end());
  }
  sharpTextFonts = gurumin::orderSharpTextFonts(scalableFonts(""), preferred, saved, aliases);
}
// Mod manager: the sub-folders of the mod folders, switched on or off and put
// in order (the top one wins when two mods have the same file). It edits
// modManagerOrder / modManagerOff; the More settings dialog keeps them on Apply.
static std::string modManagerOrder, modManagerOff;
static std::vector<mod_files::ModFolderEntry> managedMods;
static std::vector<bool> managedModOn;
// A mod's description.txt or readme, for the manager.
static std::wstring modDescription(const std::string &folder) {
  for (const char *name : {"description.txt", "readme.txt", "readme.md", "read me.txt"}) {
    HANDLE file = CreateFileA((folder + "\\" + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
      continue;
    char text[4096] = {};
    DWORD read = 0;
    ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
    CloseHandle(file);
    text[gurumin::wholeUtf8Length(text, read)] = 0; // the limit can cut a character
    const char *start = read >= 3 && !memcmp(text, "\xef\xbb\xbf", 3) ? text + 3 : text;
    UINT codePage =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, start, -1, nullptr, 0) ? CP_UTF8 : CP_ACP;
    int n = MultiByteToWideChar(codePage, 0, start, -1, nullptr, 0);
    std::wstring wide(size_t(n > 0 ? n : 1), L'\0');
    MultiByteToWideChar(codePage, 0, start, -1, &wide[0], n);
    wide.resize(wcslen(wide.c_str()));
    std::wstring lines; // the edit control needs \r\n
    for (wchar_t c : wide) {
      if (c == L'\n' && (lines.empty() || lines.back() != L'\r'))
        lines += L'\r';
      lines += c;
    }
    return lines;
  }
  return L"(This mod has no description.txt or readme.txt.)";
}
static void showManagedMods(HWND window, int selected) {
  HWND list = GetDlgItem(window, 6201);
  SendMessageA(list, LB_RESETCONTENT, 0, 0);
  for (size_t i = 0; i < managedMods.size(); ++i) {
    std::string label = (managedModOn[i] ? "[on]    " : "[off]    ") + managedMods[i].name;
    SendMessageA(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
  }
  bool any = selected >= 0 && size_t(selected) < managedMods.size();
  if (any)
    SendMessageA(list, LB_SETCURSEL, selected, 0);
  SendMessageA(GetDlgItem(window, 6202), BM_SETCHECK,
               any && managedModOn[selected] ? BST_CHECKED : BST_UNCHECKED, 0);
  EnableWindow(GetDlgItem(window, 6202), any);
  EnableWindow(GetDlgItem(window, 6205), any);
  EnableWindow(GetDlgItem(window, 6203), any && selected > 0);
  EnableWindow(GetDlgItem(window, 6204), any && size_t(selected) + 1 < managedMods.size());
  SetWindowTextW(GetDlgItem(window, 6206),
                 any                   ? modDescription(managedMods[selected].path).c_str()
                 : managedMods.empty() ? L"There are no mods yet. Put each mod in its own folder "
                                         L"inside the mod folder next to gurumin.exe."
                                       : L"");
}
// Mods missing now keep their place and their switch, for when they return.
static void keepManagerChoices() {
  std::vector<std::string> order, off, present;
  for (size_t i = 0; i < managedMods.size(); ++i) {
    order.push_back(managedMods[i].name);
    present.push_back(managedMods[i].name);
    if (!managedModOn[i])
      off.push_back(managedMods[i].name);
  }
  for (const std::string &name : gurumin::modNameList(modManagerOrder.c_str()))
    if (!gurumin::modNameListed(name, order))
      order.push_back(name);
  for (const std::string &name : gurumin::modNameList(modManagerOff.c_str()))
    if (!gurumin::modNameListed(name, present) && !gurumin::modNameListed(name, off))
      off.push_back(name);
  modManagerOrder = gurumin::joinModNames(order);
  modManagerOff = gurumin::joinModNames(off);
}
static INT_PTR CALLBACK modManagerProc(HWND window, UINT message, WPARAM wParam, LPARAM) {
  if (message == WM_INITDIALOG) {
    HFONT font = reinterpret_cast<HFONT>(SendMessageA(resolutionCombo, WM_GETFONT, 0, 0));
    auto control = [&](const char *cls, const char *text, DWORD style, int id, int x, int y, int w,
                       int h, DWORD extended = 0) {
      RECT r{x, y, x + w, y + h};
      MapDialogRect(window, &r);
      HWND c = CreateWindowExA(extended, cls, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top,
                               r.right - r.left, r.bottom - r.top, window,
                               reinterpret_cast<HMENU>(uintptr_t(id)), GetModuleHandleA(nullptr), nullptr);
      if (c)
        SendMessageA(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
      return c;
    };
    control("STATIC", "Each folder inside the mod folder is a mod. When two mods have the same file, "
            "the one higher in the list wins; files lying directly in the mod folder win over all "
            "mods. Double-click a mod to switch it on or off.",
            0, 6200, 8, 6, 380, 26);
    control("LISTBOX", "", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 6201, 8, 36,
            220, 168, WS_EX_CLIENTEDGE);
    control("BUTTON", "Use this mod", WS_TABSTOP | BS_AUTOCHECKBOX, 6202, 236, 36, 150, 12);
    control("BUTTON", "Move up", WS_TABSTOP, 6203, 236, 54, 72, 16);
    control("BUTTON", "Move down", WS_TABSTOP, 6204, 314, 54, 72, 16);
    control("BUTTON", "Open folder", WS_TABSTOP, 6205, 236, 76, 72, 16);
    control("EDIT", "", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 6206, 236, 98, 150,
            106, WS_EX_CLIENTEDGE);
    control("BUTTON", "OK", WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, 244, 212, 68, 16);
    control("BUTTON", "Cancel", WS_TABSTOP, IDCANCEL, 318, 212, 68, 16);
    managedMods = mod_files::modsForManager(launcherDraft.modFolders, modManagerOrder.c_str());
    auto off = gurumin::modNameList(modManagerOff.c_str());
    managedModOn.assign(managedMods.size(), true);
    for (size_t i = 0; i < managedMods.size(); ++i)
      managedModOn[i] = !gurumin::modNameListed(managedMods[i].name, off);
    showManagedMods(window, managedMods.empty() ? -1 : 0);
    return TRUE;
  }
  if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(wParam) == IDCANCEL)) {
    EndDialog(window, IDCANCEL);
    return TRUE;
  }
  if (message != WM_COMMAND)
    return FALSE;
  int selected = int(SendMessageA(GetDlgItem(window, 6201), LB_GETCURSEL, 0, 0));
  bool valid = selected >= 0 && size_t(selected) < managedMods.size();
  switch (LOWORD(wParam)) {
  case IDOK:
    keepManagerChoices();
    EndDialog(window, IDOK);
    return TRUE;
  case 6201:
    if (HIWORD(wParam) == LBN_DBLCLK && valid)
      managedModOn[selected] = !managedModOn[selected];
    if (HIWORD(wParam) == LBN_SELCHANGE || HIWORD(wParam) == LBN_DBLCLK)
      showManagedMods(window, selected);
    return TRUE;
  case 6202:
    if (valid) {
      managedModOn[selected] = SendMessageA(GetDlgItem(window, 6202), BM_GETCHECK, 0, 0) == BST_CHECKED;
      showManagedMods(window, selected);
    }
    return TRUE;
  case 6203:
  case 6204: {
    int other = selected + (LOWORD(wParam) == 6203 ? -1 : 1);
    if (valid && other >= 0 && size_t(other) < managedMods.size()) {
      std::swap(managedMods[selected], managedMods[other]);
      bool on = managedModOn[selected];
      managedModOn[selected] = managedModOn[other];
      managedModOn[other] = on;
      showManagedMods(window, other);
    }
    return TRUE;
  }
  case 6205:
    if (valid)
      ShellExecuteA(window, "open", managedMods[selected].path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return TRUE;
  }
  return FALSE;
}
static void openModManager(HWND owner) {
  const wchar_t title[] = L"Gurumin Enhanced Rendering - Mods";
  std::vector<unsigned char> bytes(sizeof(DLGTEMPLATE) + 4 + sizeof(title), 0);
  auto t = reinterpret_cast<DLGTEMPLATE *>(bytes.data());
  t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER;
  t->cx = 394;
  t->cy = 236;
  memcpy(bytes.data() + sizeof(DLGTEMPLATE) + 4, title, sizeof(title));
  DialogBoxIndirectParamA(GetModuleHandleA(nullptr), t, owner, modManagerProc, 0);
}
static std::vector<std::string> textLanguages, voiceLanguages, otherGhosts;
// Other players' ghosts: *.ghost files in speedrun\ghosts next to the game.
static std::vector<std::string> installedGhosts() {
  std::vector<std::string> names;
  if (!modernIniPath())
    return names;
  std::string game(modernIni, strrchr(modernIni, '\\') + 1);
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA((game + "speedrun\\ghosts\\*.ghost").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return names;
  do {
    if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
        gurumin::validGhostFileName(found.cFileName))
      names.push_back(found.cFileName);
  } while (FindNextFileA(search, &found));
  FindClose(search);
  std::sort(names.begin(), names.end());
  return names;
}
// More settings: combo rows are 6110 + row, their labels 6300 + row.
constexpr int MoreSettingsRows = 32, ManageModsButton = 6190, MoreSettingsNotes = 6191,
              MoreSettingsFirstGroup = 6170;
static INT_PTR CALLBACK moreGraphicsProc(HWND window, UINT message,
                                         WPARAM wParam, LPARAM) {
  if (message == WM_INITDIALOG) {
    HFONT font = reinterpret_cast<HFONT>(
        SendMessageA(resolutionCombo, WM_GETFONT, 0, 0));
    auto control = [&](const char *cls, const char *text, DWORD style, int id,
                       int x, int y, int w, int h) {
      RECT r{x,y,x+w,y+h};
      MapDialogRect(window, &r);
      HWND c = CreateWindowExA(0, cls, text, WS_CHILD | WS_VISIBLE | style,
          r.left,r.top,r.right-r.left,r.bottom-r.top,window,
          reinterpret_cast<HMENU>(uintptr_t(id)),GetModuleHandleA(nullptr),nullptr);
      if(c) SendMessageA(c,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
      return c;
    };
    // A row's number is its combo id (6110 + row) and its place in the Apply
    // handler's values[]; the groups only decide where it is shown.
    const char *labels[] = {"Shadow resolution", "Anti-aliasing", "UI textures",
                            "World textures", "Turning", "Smooth turn speed",
                            "Wrist HUD", "Costume look", "PSP outfit voices",
                            "Seasonal outfits", "Font", "HD textures", "Supersampling",
                            "Shadow edges", "Size", "Edge", "Mod files",
                            "Text language", "Voice language", "Timer", "Splits",
                            "Parin's size", "Gravity", "Enemies", "Damage taken",
                            "Ghost Parin", "Race against", "Collection", "Play statistics", "Randomizer", "Outfit colours", "Rank meter"};
    struct Group { const char *title; int column; std::vector<int> rows; };
    const Group groups[] = {
        {"Graphics", 0, {0, 13, 1, 12, 2, 3, 11}},
        {"Text", 0, {10, 14, 15}},
        {"Language", 0, {17, 18}},
        {"Speedrun and progress", 0, {19, 20, 25, 26, 27, 28, 31}},
        {"Parin's costumes", 1, {7, 30, 8, 9}},
        {"VR, first person", 1, {4, 5, 6}},
        {"Mods", 1, {16}},
        {"Mutators", 1, {21, 22, 23, 24, 29}},
    };
    constexpr int ColumnWidth = 274, RowHeight = 17;
    int columnBottom[2] = {6, 6};
    for (size_t g = 0; g < sizeof(groups) / sizeof(groups[0]); ++g) {
      const Group &group = groups[g];
      int x = 8 + group.column * (ColumnWidth + 8), top = columnBottom[group.column];
      int y = top + 12;
      for (int row : group.rows) {
        control("STATIC",labels[row],0,6300+row,x+8,y+2,96,10);
        if(!control("COMBOBOX","",WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,
                    6110+row,x+108,y,ColumnWidth-116,150)) {
          EndDialog(window,IDCANCEL); return TRUE;
        }
        y += RowHeight;
      }
      if (!strcmp(group.title, "Mods")) {
        control("BUTTON","Manage mods...",WS_TABSTOP,ManageModsButton,x+108,y,ColumnWidth-116,14);
        y += RowHeight;
      }
      // After its rows, so the frame stays behind them.
      control("BUTTON",group.title,BS_GROUPBOX,MoreSettingsFirstGroup+int(g),x,top,ColumnWidth,y-top+2);
      columnBottom[group.column] = y + 8;
    }
    modManagerOrder=launcherDraft.modOrder;
    modManagerOff=launcherDraft.modsOff;
    auto choice = [&](int id,const char *text,int value,int selected) {
      HWND c = GetDlgItem(window,id);
      LRESULT index=SendMessageA(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
      SendMessageA(c,CB_SETITEMDATA,index,value);
      if(value==selected) SendMessageA(c,CB_SETCURSEL,index,0);
    };
    for(int edge : {256,512,1024,2048}) {
      char label[40]; snprintf(label,sizeof(label),"%d x %d%s",edge,edge,
                              edge==256?" (original)":"");
      choice(6110,label,edge,launcherDraft.shadowResolution);
    }
    choice(6111,"Native",0,launcherDraft.antiAliasing);
    choice(6111,"FXAA - Low",1,launcherDraft.antiAliasing);
    choice(6111,"FXAA - High",2,launcherDraft.antiAliasing);
    for(int id : {6112,6113}) {
      bool selected=id==6112?launcherDraft.uiFiltering:launcherDraft.worldFiltering;
      choice(id,"Native filtering",1,selected);
      choice(id,"Nearest (pixelated)",0,selected);
    }
    // VR, first person: right-stick turning and the map / money palm panel.
    choice(6114,"Snap (30 degree steps)",1,launcherDraft.vrSnapTurn);
    choice(6114,"Smooth",0,launcherDraft.vrSnapTurn);
    for(int speed : gurumin::VrTurnSpeeds) {
      char label[40];
      snprintf(label,sizeof(label),"%d degrees per second%s",speed,speed==120?" (default)":"");
      choice(6115,label,speed,launcherDraft.vrTurnSpeed);
    }
    choice(6116,"Left palm",gurumin::VrPalmLeft,launcherDraft.vrPalmHud);
    choice(6116,"Right palm",gurumin::VrPalmRight,launcherDraft.vrPalmHud);
    choice(6116,"Off (on the HUD)",gurumin::VrPalmOff,launcherDraft.vrPalmHud);
    // Costume look: only the model changes; stats follow the equipped costume.
    choice(6117,"Same as equipped (default)",gurumin::CostumeLookEquipped,
           launcherDraft.costumeLook);
    bool lookListed=launcherDraft.costumeLook==gurumin::CostumeLookEquipped;
    for(int id=0;id<=gurumin::CostumeMax;++id) {
      bool named=id<13 ? id!=gurumin::CostumePopon : outfits::find(id)!=nullptr;
      if(!named || (id>=13 && !outfits::modelPresent("char02b",id) &&
                    id!=launcherDraft.costumeLook))
        continue;
      char label[64];
      snprintf(label,sizeof(label),"%s%s",outfits::displayName(id),
               gurumin::costumeKnownLocked(id,knownCostumeUnlocks)?" (locked)":"");
      choice(6117,label,id,launcherDraft.costumeLook);
      lookListed=lookListed || id==launcherDraft.costumeLook;
    }
    if(!lookListed) {
      char label[64];
      snprintf(label,sizeof(label),"Outfit %d (no outfit.ini)",launcherDraft.costumeLook);
      choice(6117,label,launcherDraft.costumeLook,launcherDraft.costumeLook);
    }
    choice(6118,"Follow voice language",gurumin::PspOutfitVoicesMod,
           launcherDraft.pspOutfitVoices);
    choice(6118,"English (game files)",gurumin::PspOutfitVoicesGame,
           launcherDraft.pspOutfitVoices);
    choice(6118,"English PSP (PSP Voices English folder)",gurumin::PspOutfitVoicesEnglishFolder,
           launcherDraft.pspOutfitVoices);
    choice(6118,"Japanese PSP (PSP Voices Japanese folder)",gurumin::PspOutfitVoicesJapaneseFolder,
           launcherDraft.pspOutfitVoices);
    choice(6119,"On their dates (default)",0,launcherDraft.seasonalOutfitsAllYear);
    choice(6119,"In the closet all year",1,launcherDraft.seasonalOutfitsAllYear);
    // Text font: 0 the game's bitmap font, n the (n-1)th listed TrueType font.
    listSharpTextFonts(launcherDraft.sharpTextFont);
    int selectedFont = 0;
    for(size_t i=0;i<sharpTextFonts.size();++i)
      if(launcherDraft.sharpText && !_stricmp(sharpTextFonts[i].c_str(),launcherDraft.sharpTextFont))
        selectedFont=int(i)+1;
    choice(6120,"Original bitmap font (default)",0,selectedFont);
    for(size_t i=0;i<sharpTextFonts.size();++i) {
      char label[64];
      snprintf(label,sizeof(label),"%s (sharp)",sharpTextFonts[i].c_str());
      choice(6120,label,int(i)+1,selectedFont);
    }
    // HD textures: PNG packs in textures\<pack>\; 2 also exports the game's textures.
    choice(6121,"Texture packs (default)",1,launcherDraft.textures);
    choice(6121,"Texture packs + export game textures",2,launcherDraft.textures);
    choice(6121,"Off",0,launcherDraft.textures);
    // Use the live checkbox before the main dialog has committed its draft.
    // Keep the desktop choice as item data so Apply preserves it in VR.
    bool vrChecked = SendMessageA(vrCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (gurumin::vrRequested(vrChecked, GetCommandLineA())) {
      choice(6122,"Controlled by OpenXR",launcherDraft.renderScale,launcherDraft.renderScale);
      EnableWindow(GetDlgItem(window,6122),FALSE);
    } else {
      choice(6122,"Off (default)",100,launcherDraft.renderScale);
      choice(6122,"150% (needs a fast GPU)",150,launcherDraft.renderScale);
      choice(6122,"200% (needs a very fast GPU)",200,launcherDraft.renderScale);
    }
    choice(6123,"Sharp (default)",0,launcherDraft.shadowSoftness);
    choice(6123,"Soft",1,launcherDraft.shadowSoftness);
    choice(6123,"Softer",2,launcherDraft.shadowSoftness);
    // Sharp text only: letter size and a dark edge for thin fonts.
    for(int size : gurumin::SharpTextSizes) {
      char label[40];
      snprintf(label,sizeof(label),"%d%%%s",size,size==100?" (default)":"");
      choice(6124,label,size,launcherDraft.sharpTextSize);
    }
    choice(6125,"None (default)",gurumin::SharpTextPlain,launcherDraft.sharpTextEdge);
    choice(6125,"Outline",gurumin::SharpTextOutline,launcherDraft.sharpTextEdge);
    choice(6125,"Drop shadow",gurumin::SharpTextShadow,launcherDraft.sharpTextEdge);
    // Mod files: files in mod\\ replace the game's files of the same name.
    choice(6129,"Off (default)",gurumin::SpeedrunTimerOff,launcherDraft.speedrunTimer);
    choice(6129,"On screen",gurumin::SpeedrunTimerShown,launcherDraft.speedrunTimer);
    choice(6129,"Hidden (LiveSplit only)",gurumin::SpeedrunTimerHidden,launcherDraft.speedrunTimer);
    choice(6130,"Stage clears (default)",gurumin::SpeedrunSplitsClears,launcherDraft.speedrunSplits);
    choice(6130,"Every area change",gurumin::SpeedrunSplitsAreas,launcherDraft.speedrunSplits);
    choice(6135,"Off (default)",gurumin::GhostOff,launcherDraft.ghostParin);
    choice(6135,"Race the whole run",gurumin::GhostWholeRun,launcherDraft.ghostParin);
    choice(6135,"Race each area",gurumin::GhostEachArea,launcherDraft.ghostParin);
    otherGhosts=installedGhosts();
    // A saved choice whose files are missing stays in its list: Apply must not
    // change what the player did not touch.
    auto choices = [&](int id,std::vector<std::string> &names,const char *saved,const char *missing) {
      size_t found=names.size();
      if(*saved && !gurumin::modNameListed(saved,names)) names.push_back(saved);
      for(size_t i=0;i<names.size();++i)
        choice(id,(i<found?names[i]:names[i]+missing).c_str(),int(i)+1,
               gurumin::sameNoCase(names[i].c_str(),saved)?int(i)+1:-1);
    };
    choice(6136,"Your best or last run (default)",0,0);
    choices(6136,otherGhosts,launcherDraft.ghostFile," (not found)");
    choice(6137,"Off (default)",gurumin::CollectionOff,launcherDraft.collectionTracker);
    choice(6137,"Show at each area entry",gurumin::CollectionAtAreaEntry,launcherDraft.collectionTracker);
    choice(6137,"Always shown",gurumin::CollectionAlways,launcherDraft.collectionTracker);
    choice(6138,"Off (default)",0,launcherDraft.playStatistics);
    choice(6138,"Count (stats folder)",1,launcherDraft.playStatistics);
    for(int preset=gurumin::OutfitColoursOriginal;preset<gurumin::OutfitColoursCustom;++preset)
      choice(6140,preset==0?"Original (default)":gurumin::outfitColourPresets()[preset].name,preset,
             launcherDraft.outfitColours);
    choice(6140,"Custom (OutfitHue... in the INI)",gurumin::OutfitColoursCustom,launcherDraft.outfitColours);
    choice(6141,"Off (default)",gurumin::RankMeterOff,launcherDraft.rankMeter);
    choice(6141,"In dungeon time runs",gurumin::RankMeterOn,launcherDraft.rankMeter);
    choice(6139,"Off (default)",gurumin::RandomizerOff,launcherDraft.randomizer);
    choice(6139,"Chests, drops and prices",gurumin::RandomizerOn,launcherDraft.randomizer);
    choice(6131,"Normal (default)",gurumin::ParinSizeNormal,launcherDraft.parinSize);
    choice(6131,"Tiny",gurumin::ParinSizeTiny,launcherDraft.parinSize);
    choice(6131,"Giant",gurumin::ParinSizeGiant,launcherDraft.parinSize);
    choice(6132,"Normal (default)",gurumin::GravityNormal,launcherDraft.gravity);
    choice(6132,"Low",gurumin::GravityLow,launcherDraft.gravity);
    choice(6132,"Moon",gurumin::GravityMoon,launcherDraft.gravity);
    choice(6133,"Normal health (default)",0,launcherDraft.oneHitKills);
    choice(6133,"One-hit kills",1,launcherDraft.oneHitKills);
    choice(6134,"Normal (default)",gurumin::DamageTakenNormal,launcherDraft.damageTaken);
    choice(6134,"Double",gurumin::DamageTakenDouble,launcherDraft.damageTaken);
    choice(6134,"One hit and Parin is out",gurumin::DamageTakenOneHit,launcherDraft.damageTaken);
    choice(6126,"mod folder (default)",gurumin::ModFilesOn,launcherDraft.modFiles);
    choice(6126,"mod folder + log opened files",gurumin::ModFilesLog,launcherDraft.modFiles);
    choice(6126,"Off (game files only)",gurumin::ModFilesOff,launcherDraft.modFiles);
    // Language packs in languages\<name>\: item data is the index in the list, 0 = English.
    textLanguages=installedLanguages("text");
    voiceLanguages=installedLanguages("voices");
    for(auto [id,names,current] : {std::tuple{6127,&textLanguages,launcherDraft.textLanguage},
                                   std::tuple{6128,&voiceLanguages,launcherDraft.voiceLanguage}}) {
      choice(id,"English (game files)",0,0);
      choices(id,*names,gurumin::isGameLanguage(current)?"":current," (not installed)");
    }
    control("STATIC","Costume looks and outfit colours change how Parin looks, not her stats. "
            "Supersampling is for flat play. Set VR resolution in OpenXR or SteamVR. "
            "Text size and edge apply to sharp fonts only. Mod files: see mod\\README.txt. "
            "Languages: packs in languages\\ (see languages\\README.txt). "
            "Speedrun and Ghost Parin: see speedrun\\README.txt. F8 in game shows the "
            "collection and play statistics. "
            "Mutators and the randomizer (RandomizerSeed in the INI) also apply in the F9 menu. "
            "Changes apply when you accept the main settings window.",
            0,MoreSettingsNotes,290,columnBottom[1]+2,ColumnWidth,76);
    int buttons = std::max(columnBottom[0], columnBottom[1] + 80);
    control("BUTTON","Apply",WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK,420,buttons,68,16);
    control("BUTTON","Cancel",WS_TABSTOP,IDCANCEL,496,buttons,68,16);
    return TRUE;
  }
  if(message==WM_CLOSE) { EndDialog(window,IDCANCEL); return TRUE; }
  if(message==WM_COMMAND && LOWORD(wParam)==IDCANCEL) {
    EndDialog(window,IDCANCEL); return TRUE;
  }
  if(message==WM_COMMAND && LOWORD(wParam)==ManageModsButton) { openModManager(window); return TRUE; }
  if(message==WM_COMMAND && LOWORD(wParam)==IDOK) {
    int values[MoreSettingsRows];
    for(int row=0;row<MoreSettingsRows;++row) {
      HWND c=GetDlgItem(window,6110+row);
      LRESULT i=SendMessageA(c,CB_GETCURSEL,0,0);
      if(i==CB_ERR) return TRUE;
      values[row]=int(SendMessageA(c,CB_GETITEMDATA,i,0));
    }
    if(!gurumin::validShadowResolution(values[0]) ||
       !gurumin::validAntiAliasing(values[1]) ||
       values[2]<0 || values[2]>1 || values[3]<0 || values[3]>1 ||
       values[4]<0 || values[4]>1 || !gurumin::validVrTurnSpeed(values[5]) ||
       !gurumin::validVrPalmHud(values[6]) ||
       !gurumin::validCostumeLook(values[7]) ||
       !gurumin::validPspOutfitVoices(values[8]) ||
       values[9]<0 || values[9]>1 || values[10]<0 ||
       values[10]>int(sharpTextFonts.size()) || values[11]<0 || values[11]>2 ||
       !gurumin::validRenderScale(values[12]) || values[13]<0 || values[13]>2 ||
       !gurumin::validSharpTextSize(values[14]) || !gurumin::validSharpTextEdge(values[15]) ||
       !gurumin::validModFiles(values[16]) ||
       values[17]<0 || values[17]>int(textLanguages.size()) ||
       values[18]<0 || values[18]>int(voiceLanguages.size()) ||
       !gurumin::validSpeedrunTimer(values[19]) || !gurumin::validSpeedrunSplits(values[20]) ||
       !gurumin::validParinSize(values[21]) || !gurumin::validGravity(values[22]) ||
       values[23]<0 || values[23]>1 || !gurumin::validDamageTaken(values[24]) ||
       !gurumin::validGhostMode(values[25]) ||
       values[26]<0 || values[26]>int(otherGhosts.size()) ||
       !gurumin::validCollectionTracker(values[27]) || values[28]<0 || values[28]>1 ||
       !gurumin::validRandomizer(values[29]) || !gurumin::validOutfitColours(values[30]) ||
       !gurumin::validRankMeter(values[31]))
      return TRUE;
    launcherDraft.shadowResolution=values[0];
    launcherDraft.antiAliasing=values[1];
    launcherDraft.uiFiltering=values[2]!=0;
    launcherDraft.worldFiltering=values[3]!=0;
    launcherDraft.vrSnapTurn=values[4]!=0;
    launcherDraft.vrTurnSpeed=values[5];
    launcherDraft.vrPalmHud=values[6];
    launcherDraft.costumeLook=values[7];
    launcherDraft.pspOutfitVoices=values[8];
    launcherDraft.seasonalOutfitsAllYear=values[9]!=0;
    launcherDraft.sharpText=values[10]!=0;
    launcherDraft.textures=values[11];
    launcherDraft.renderScale=values[12];
    launcherDraft.shadowSoftness=values[13];
    launcherDraft.sharpTextSize=values[14];
    launcherDraft.sharpTextEdge=values[15];
    launcherDraft.modFiles=values[16];
    launcherDraft.speedrunTimer=values[19];
    launcherDraft.speedrunSplits=values[20];
    launcherDraft.parinSize=values[21];
    launcherDraft.gravity=values[22];
    launcherDraft.oneHitKills=values[23];
    launcherDraft.damageTaken=values[24];
    launcherDraft.ghostParin=values[25];
    launcherDraft.collectionTracker=values[27];
    launcherDraft.playStatistics=values[28];
    launcherDraft.randomizer=values[29];
    launcherDraft.outfitColours=values[30];
    launcherDraft.rankMeter=values[31];
    snprintf(launcherDraft.ghostFile,sizeof(launcherDraft.ghostFile),"%s",
             values[26] ? otherGhosts[values[26]-1].c_str() : "");
    snprintf(launcherDraft.textLanguage,sizeof(launcherDraft.textLanguage),"%s",
             values[17] ? textLanguages[values[17]-1].c_str() : gurumin::GameLanguage);
    snprintf(launcherDraft.voiceLanguage,sizeof(launcherDraft.voiceLanguage),"%s",
             values[18] ? voiceLanguages[values[18]-1].c_str() : gurumin::GameLanguage);
    keepModNames(launcherDraft.modOrder,modManagerOrder,"ModOrder");
    keepModNames(launcherDraft.modsOff,modManagerOff,"ModsOff");
    if(values[10]>0)
      snprintf(launcherDraft.sharpTextFont,sizeof(launcherDraft.sharpTextFont),"%s",
               sharpTextFonts[values[10]-1].c_str());
    EndDialog(window,IDOK); return TRUE;
  }
  return FALSE;
}
static void openMoreGraphics() {
  // A standard native modal, with an empty template and controls created in
  // WM_INITDIALOG. No parallel settings store or acceptance path.
  const wchar_t title[]=L"Gurumin Enhanced Rendering - Graphics and VR";
  std::vector<unsigned char> bytes(sizeof(DLGTEMPLATE)+4+sizeof(title),0);
  auto t=reinterpret_cast<DLGTEMPLATE*>(bytes.data());
  t->style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER;
  t->cx=572; t->cy=440;
  memcpy(bytes.data()+sizeof(DLGTEMPLATE)+4,title,sizeof(title));
  DialogBoxIndirectParamA(GetModuleHandleA(nullptr),t,launcherWindow,
                          moreGraphicsProc,0);
}
static LRESULT CALLBACK modernGraphicsProc(HWND window, UINT message,
                                           WPARAM wParam, LPARAM lParam) {
  if(message==WM_COMMAND && LOWORD(wParam)==6002 &&
     HIWORD(wParam)==BN_CLICKED)
    EnableWindow(outOfTownOnlyCheck,
        SendMessageA(freeCameraCheck,BM_GETCHECK,0,0)==BST_CHECKED);
  if(message==WM_COMMAND && LOWORD(wParam)==6009 &&
     HIWORD(wParam)==BN_CLICKED)
    EnableWindow(vrScaleCombo,
        SendMessageA(vrCheck,BM_GETCHECK,0,0)==BST_CHECKED);
  if(message==WM_COMMAND && LOWORD(wParam)==6007 &&
     HIWORD(wParam)==BN_CLICKED) { openMoreGraphics(); return 0; }
  return CallWindowProcA(graphicsProc,window,message,wParam,lParam);
}

// Bound all directory walks to the loaded PE image. Verify the actual imported
// name, not merely a presumed slot or executable timestamp.
static void **importSlot(uintptr_t base, const char *name,
                         const char *dll = "USER32.dll") {
  auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
      dos->e_lfanew > 0x100000)
    return nullptr;
  auto nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE ||
      nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
      !game_build::buildWithTimestamp(nt->FileHeader.TimeDateStamp))
    return nullptr;
  size_t size = nt->OptionalHeader.SizeOfImage;
  auto valid = [&](size_t offset, size_t count) {
    return offset < size && count <= size - offset;
  };
  auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!valid(dir.VirtualAddress, dir.Size))
    return nullptr;
  auto entries =
      reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + dir.VirtualAddress);
  for (size_t i = 0; i < dir.Size / sizeof(*entries) && entries[i].Name; ++i) {
    auto &e = entries[i];
    if (!valid(e.Name, strlen(dll) + 1) ||
        _stricmp(reinterpret_cast<const char *>(base + e.Name), dll))
      continue;
    if (!e.OriginalFirstThunk)
      return nullptr;
    for (size_t n = 0; n < 4096; ++n) {
      size_t source = e.OriginalFirstThunk + n * sizeof(IMAGE_THUNK_DATA);
      size_t dest = e.FirstThunk + n * sizeof(void *);
      if (!valid(source, sizeof(IMAGE_THUNK_DATA)) ||
          !valid(dest, sizeof(void *)))
        return nullptr;
      auto thunk = reinterpret_cast<IMAGE_THUNK_DATA *>(base + source);
      if (!thunk->u1.AddressOfData)
        break;
      if (IMAGE_SNAP_BY_ORDINAL(thunk->u1.Ordinal))
        continue;
      size_t text = thunk->u1.AddressOfData + 2, length = strlen(name) + 1;
      if (valid(text, length) &&
          !memcmp(reinterpret_cast<void *>(base + text), name, length))
        return reinterpret_cast<void **>(base + dest);
    }
  }
  return nullptr;
}
static bool replaceImport(void **slot, void *replacement) {
  if (!slot)
    return false;
  DWORD old;
  if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old))
    return false;
  *slot = replacement;
  DWORD unused;
  VirtualProtect(slot, sizeof(void *), old, &unused);
  return true;
}
static BOOL WINAPI launcherEndDialog(HWND window, INT_PTR result) {
  // Verified CDialog::OnOK validates first, then CDialog::EndDialog marks the
  // MFC loop ended BEFORE this import call (return RVA 0x17ed). Both Start and
  // Close use IDOK; Cancel uses IDCANCEL. Do not depend on Win32 EndDialog's
  // result for MFC's independently managed modal loop.
  bool commit = window == launcherWindow && pendingAcceptance &&
                result == IDOK &&
                steamRva(uintptr_t(__builtin_return_address(0))) == 0x17ed;
  BOOL nativeResult = originalEndDialog(window, result);
  if (commit) {
    acceptedSettings = true;
    pendingAcceptance = false;
    modernSettings = launcherDraft;
    bool saved = saveModernSettings(modernSettings);
    applyReplacementFiles(modernSettings, true);
    log("Launcher accepted resolution=%dx%d cap=%d freeCamera=%d vr=%d vrScale=%d costumeLook=%d saved=%d",
        modernSettings.resolution.width, modernSettings.resolution.height,
        modernSettings.frameCap, modernSettings.freeCamera,
        modernSettings.vrEnabled, modernSettings.vrScale,
        modernSettings.costumeLook, saved);
    if (!saved)
      MessageBoxA(nullptr,
                  "The modern settings could not be saved. Check that the game "
                  "folder is writable.",
                  "Gurumin Enhanced Rendering", MB_OK | MB_ICONERROR);
  }
  return nativeResult;
}
static LRESULT CALLBACK modernLauncherProc(HWND window, UINT message,
                                           WPARAM wParam, LPARAM lParam) {
  auto native = launcherProc;
  if (message == WM_COMMAND && (LOWORD(wParam) == 1 || LOWORD(wParam) == 3) &&
      HIWORD(wParam) == BN_CLICKED) {
    int index = int(SendMessageA(resolutionCombo, CB_GETCURSEL, 0, 0));
    int capIndex = int(SendMessageA(capCombo, CB_GETCURSEL, 0, 0));
    if (index < 0 || size_t(index) >= launcherModes.size() || capIndex < 0)
      return 0;
    launcherDraft.resolution = launcherModes[index];
    launcherDraft.frameCap =
        int(SendMessageA(capCombo, CB_GETITEMDATA, capIndex, 0));
    launcherDraft.freeCamera =
        SendMessageA(freeCameraCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    launcherDraft.cameraOutOfTownOnly =
        SendMessageA(outOfTownOnlyCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    launcherDraft.invertX =
        SendMessageA(invertXCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    launcherDraft.invertY =
        SendMessageA(invertYCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    launcherDraft.vrEnabled =
        SendMessageA(vrCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    LRESULT vrScaleIndex = SendMessageA(vrScaleCombo, CB_GETCURSEL, 0, 0);
    launcherDraft.vrScale =
        gurumin::validVrScale(int(vrScaleIndex)) ? int(vrScaleIndex) : gurumin::VrScaleLife;
    pendingAcceptance = true;
    acceptedSettings = false;
    int oldNative = game<int>(0x1213568);
    SendMessageA(resolutionCombo, CB_SETCURSEL, 5, 0);
    game<int>(0x1213568) = 5;
    LRESULT result = CallWindowProcA(native, window, message, wParam, lParam);
    if (!acceptedSettings) {
      pendingAcceptance = false;
      game<int>(0x1213568) = oldNative;
      if (IsWindow(resolutionCombo))
        SendMessageA(resolutionCombo, CB_SETCURSEL, index, 0);
    }
    return result;
  }
  if (message == WM_CLOSE ||
      (message == WM_COMMAND && LOWORD(wParam) == IDCANCEL))
    pendingAcceptance = false;
  LRESULT result = CallWindowProcA(native, window, message, wParam, lParam);
  if (message == WM_COMMAND && LOWORD(wParam) == 1023 &&
      HIWORD(wParam) == BN_CLICKED) {
    // Native Reset remains responsible for its original controls. The added
    // controls are a draft until the original dialog accepts.
    launcherDraft = gurumin::resetLauncherSettings(launcherDraft, steamFrame());
    SendMessageA(capCombo, CB_SETCURSEL, 0, 0);
    SendMessageA(freeCameraCheck, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageA(outOfTownOnlyCheck, BM_SETCHECK, BST_CHECKED, 0);
    EnableWindow(outOfTownOnlyCheck, FALSE);
    SendMessageA(invertXCheck, BM_SETCHECK, BST_CHECKED, 0);
    SendMessageA(invertYCheck, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageA(vrCheck, BM_SETCHECK, launcherDraft.vrEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageA(vrScaleCombo, CB_SETCURSEL, 0, 0);
    EnableWindow(vrScaleCombo, launcherDraft.vrEnabled);
  }
  if (message == WM_NCDESTROY)
    launcherWindow = nullptr;
  return result;
}
static BOOL CALLBACK findGraphicsPage(HWND control, LPARAM) {
  if (GetDlgCtrlID(control) == 1006) {
    HWND parent = GetParent(control);
    if (GetDlgItem(parent, 1068) && GetDlgItem(parent, 1005)) {
      if (graphicsPage && graphicsPage != parent) {
        graphicsPage = resolutionCombo = nullptr;
        return FALSE;
      }
      graphicsPage = parent;
      resolutionCombo = control;
    }
  }
  return TRUE;
}
static RECT dialogRect(HWND page, int x, int y, int width, int height) {
  RECT r{x, y, x + width, y + height};
  MapDialogRect(page, &r);
  return r;
}
static HWND modernControl(const char *cls, const char *text, DWORD style,
                          int id, int x, int y, int width, int height,
                          HFONT font) {
  RECT r = dialogRect(graphicsPage, x, y, width, height);
  HWND c = CreateWindowExA(0, cls, text, WS_CHILD | WS_VISIBLE | style, r.left,
                           r.top, r.right - r.left, r.bottom - r.top,
                           graphicsPage, reinterpret_cast<HMENU>(uintptr_t(id)),
                           GetModuleHandleA(nullptr), nullptr);
  if (c)
    SendMessageA(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
  return c;
}
static void customizeLauncher(HWND window) {
  if (launcherWindow || !GetDlgItem(window, 1000) || !GetDlgItem(window, 3) ||
      !GetDlgItem(window, 1) || !GetDlgItem(window, 2))
    return;
  if (!verifyExecutable())
    return;
  gameBase = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  graphicsPage = resolutionCombo = nullptr;
  EnumChildWindows(window, findGraphicsPage, 0);
  if (!graphicsPage || !resolutionCombo)
    return;
  void **endSlot = importSlot(gameBase, "EndDialog");
  if (!endSlot)
    return;
  if (!originalEndDialog) {
    originalEndDialog = reinterpret_cast<EndDialogFn>(*endSlot);
    if (!replaceImport(endSlot, reinterpret_cast<void *>(launcherEndDialog))) {
      originalEndDialog = nullptr;
      return;
    }
  }
  loadModernSettings();
  launcherDraft = modernSettings;
  int originalIndex = int(SendMessageA(resolutionCombo, CB_GETCURSEL, 0, 0));
  if (SendMessageA(resolutionCombo, CB_GETCOUNT, 0, 0) != 6)
    return;
  std::vector<std::string> originalLabels;
  for (int i = 0; i < 6; ++i) {
    LRESULT length = SendMessageA(resolutionCombo, CB_GETLBTEXTLEN, i, 0);
    if (length < 0 || length > 200)
      return;
    std::vector<char> text(size_t(length) + 1);
    SendMessageA(resolutionCombo, CB_GETLBTEXT, i,
                 reinterpret_cast<LPARAM>(text.data()));
    originalLabels.emplace_back(text.data());
  }
  RECT originalDrop{}, originalAudio{};
  SendMessageA(resolutionCombo, CB_GETDROPPEDCONTROLRECT, 0,
               reinterpret_cast<LPARAM>(&originalDrop));
  GetWindowRect(GetDlgItem(graphicsPage, 1069), &originalAudio);
  MapWindowPoints(nullptr, graphicsPage,
                  reinterpret_cast<POINT *>(&originalAudio), 2);
  auto rollback = [&]() {
    SendMessageA(resolutionCombo, CB_RESETCONTENT, 0, 0);
    for (auto &label : originalLabels)
      SendMessageA(resolutionCombo, CB_ADDSTRING, 0,
                   reinterpret_cast<LPARAM>(label.c_str()));
    SendMessageA(resolutionCombo, CB_SETCURSEL, originalIndex, 0);
    RECT r{};
    GetWindowRect(resolutionCombo, &r);
    SetWindowPos(resolutionCombo, nullptr, 0, 0, r.right - r.left,
                 originalDrop.bottom - originalDrop.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (int id = 6000; id <= 6010; ++id)
      if (HWND control = GetDlgItem(graphicsPage, id))
        DestroyWindow(control);
    MoveWindow(GetDlgItem(graphicsPage, 1069), originalAudio.left,
               originalAudio.top, originalAudio.right - originalAudio.left,
               originalAudio.bottom - originalAudio.top, TRUE);
    capCombo = freeCameraCheck = outOfTownOnlyCheck = invertXCheck = invertYCheck =
        vrCheck = vrScaleCombo = nullptr;
  };
  static const gurumin::Resolution stock[] = {{800, 600},   {1024, 600},
                                              {1280, 720},  {1280, 960},
                                              {1680, 1050}, {1920, 1080}};
  gurumin::Resolution current = stock[std::clamp(originalIndex, 0, 5)];
  if (originalIndex == 5)
    current = {int(codeImmediate(0x20a582)), int(codeImmediate(0x20a58c))};
  if (gurumin::validResolution(modernSettings.resolution))
    current = modernSettings.resolution;
  launcherModes = gurumin::resolutionChoices(
      {GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)}, current);
  SendMessageA(resolutionCombo, CB_RESETCONTENT, 0, 0);
  int selected = 0;
  for (size_t i = 0; i < launcherModes.size(); ++i) {
    char label[48];
    snprintf(label, sizeof(label), "%d x %d", launcherModes[i].width,
             launcherModes[i].height);
    SendMessageA(resolutionCombo, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(label));
    if (launcherModes[i] == current)
      selected = int(i);
  }
  SendMessageA(resolutionCombo, CB_SETCURSEL, selected, 0);
  if (SendMessageA(resolutionCombo, CB_GETCOUNT, 0, 0) !=
      LRESULT(launcherModes.size())) {
    rollback();
    return;
  }
  RECT dropdown = dialogRect(graphicsPage, 0, 0, 175, 180);
  SendMessageA(resolutionCombo, CB_SETDROPPEDWIDTH, dropdown.right, 0);
  RECT existing;
  GetWindowRect(resolutionCombo, &existing);
  MapWindowPoints(nullptr, graphicsPage, reinterpret_cast<POINT *>(&existing),
                  2);
  SetWindowPos(resolutionCombo, nullptr, existing.left, existing.top,
               existing.right - existing.left, dropdown.bottom,
               SWP_NOZORDER | SWP_NOACTIVATE);
  auto font =
      reinterpret_cast<HFONT>(SendMessageA(resolutionCombo, WM_GETFONT, 0, 0));
  RECT audio = dialogRect(graphicsPage, 263, 18, 203, 108);
  MoveWindow(GetDlgItem(graphicsPage, 1069), audio.left, audio.top,
             audio.right - audio.left, audio.bottom - audio.top, TRUE);
  modernControl("BUTTON", "Display / Camera / VR", BS_GROUPBOX, 6000, 263, 132, 203,
                129, font);
  modernControl("STATIC", "Frame cap", 0, 6004, 276, 150, 60, 10, font);
  capCombo =
      modernControl("COMBOBOX", "", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                    6001, 334, 146, 118, 150, font);
  freeCameraCheck = modernControl("BUTTON", "Free camera",
                                  WS_TABSTOP | BS_AUTOCHECKBOX, 6002, 276, 172,
                                  90, 12, font);
  outOfTownOnlyCheck = modernControl("BUTTON", "Out of town only",
      WS_TABSTOP | BS_AUTOCHECKBOX, 6008, 366, 172, 94, 12, font);
  invertXCheck =
      modernControl("BUTTON", "Invert camera X", WS_TABSTOP | BS_AUTOCHECKBOX,
                    6006, 276, 191, 90, 12, font);
  invertYCheck =
      modernControl("BUTTON", "Invert camera Y", WS_TABSTOP | BS_AUTOCHECKBOX,
                    6003, 370, 191, 84, 12, font);
  vrCheck = modernControl("BUTTON", "VR (OpenXR)", WS_TABSTOP | BS_AUTOCHECKBOX,
                          6009, 276, 212, 84, 12, font);
  vrScaleCombo = modernControl("COMBOBOX", "",
      WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 6010, 362, 210, 92, 72, font);
  HWND more = modernControl("BUTTON", "More graphics and VR settings...",
                WS_TABSTOP,6007,276,233,178,18,font);
  if (!capCombo || !freeCameraCheck || !outOfTownOnlyCheck || !invertXCheck ||
      !invertYCheck || !vrCheck || !vrScaleCombo || !more) {
    log("Launcher modern controls could not be created");
    rollback();
    return;
  }
  static const int caps[] = {0,   -1,  30,  60,  90,  120,
                             144, 165, 175, 180, 240, 360};
  std::vector<int> choices;
  choices.reserve(sizeof(caps) / sizeof(caps[0]) + 1);
  for (int cap : caps)
    choices.push_back(cap);
  if (std::find(choices.begin(), choices.end(), modernSettings.frameCap) ==
      choices.end())
    choices.push_back(modernSettings.frameCap);
  for (int cap : choices) {
    char label[48];
    if (cap == 0)
      strcpy(label, "Use VSync setting");
    else if (cap == -1)
      strcpy(label, "Uncapped");
    else
      snprintf(label, sizeof(label), "%d FPS", cap);
    LRESULT i = SendMessageA(capCombo, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(label));
    SendMessageA(capCombo, CB_SETITEMDATA, i, cap);
    if (cap == modernSettings.frameCap)
      SendMessageA(capCombo, CB_SETCURSEL, i, 0);
  }
  SendMessageA(freeCameraCheck, BM_SETCHECK,
               modernSettings.freeCamera ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageA(outOfTownOnlyCheck, BM_SETCHECK,
               modernSettings.cameraOutOfTownOnly ? BST_CHECKED : BST_UNCHECKED, 0);
  EnableWindow(outOfTownOnlyCheck, modernSettings.freeCamera);
  SendMessageA(invertXCheck, BM_SETCHECK,
               modernSettings.invertX ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageA(invertYCheck, BM_SETCHECK,
               modernSettings.invertY ? BST_CHECKED : BST_UNCHECKED, 0);
  SendMessageA(vrScaleCombo, CB_ADDSTRING, 0,
               reinterpret_cast<LPARAM>("Life size scale"));
  SendMessageA(vrScaleCombo, CB_ADDSTRING, 0,
               reinterpret_cast<LPARAM>("Diorama scale"));
  // Index order matches the saved VRScale value.
  SendMessageA(vrScaleCombo, CB_ADDSTRING, 0,
               reinterpret_cast<LPARAM>("First person"));
  SendMessageA(vrScaleCombo, CB_SETCURSEL, modernSettings.vrScale, 0);
  SendMessageA(vrCheck, BM_SETCHECK,
               modernSettings.vrEnabled ? BST_CHECKED : BST_UNCHECKED, 0);
  EnableWindow(vrScaleCombo, modernSettings.vrEnabled);
  launcherProc =
      reinterpret_cast<WNDPROC>(GetWindowLongPtrA(window, GWLP_WNDPROC));
  SetLastError(0);
  if (!SetWindowLongPtrA(window, GWLP_WNDPROC,
                         reinterpret_cast<LONG_PTR>(modernLauncherProc)) &&
      GetLastError()) {
    rollback();
    return;
  }
  launcherWindow = window;
  graphicsProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrA(graphicsPage,GWLP_WNDPROC));
  SetLastError(0);
  if(!SetWindowLongPtrA(graphicsPage,GWLP_WNDPROC,
                        reinterpret_cast<LONG_PTR>(modernGraphicsProc)) && GetLastError()) {
    SetWindowLongPtrA(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(launcherProc));
    launcherWindow=nullptr;
    rollback(); return;
  }
  // Native FILTER stores the combo index. The sampler adapter corrects
  // its subtraction for the new entries to match their displayed anisotropy.
  // Keep the original point/bilinear/1x..4x entries and native persistence.
  HWND filtering = GetDlgItem(graphicsPage, 1062);
  if (filtering && SendMessageW(filtering, CB_GETCOUNT, 0, 0) == 6) {
    for (int level = 5; level <= 16; ++level) {
      wchar_t label[32];
      swprintf(label, sizeof(label) / sizeof(*label), L"anisotropic x%d", level);
      if (SendMessageW(filtering, CB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(label)) != level + 1) {
        // Remove only the appended entries if insertion failed.
        while (SendMessageW(filtering, CB_GETCOUNT, 0, 0) > 6)
          SendMessageW(filtering, CB_DELETESTRING, 6, 0);
        break;
      }
    }
    int selectedFilter = game<int>(0x121357c);
    if (selectedFilter >= 6 && selectedFilter <= 17 &&
        SendMessageW(filtering, CB_GETCOUNT, 0, 0) == 18)
      SendMessageW(filtering, CB_SETCURSEL, selectedFilter, 0);
    RECT r{}, drop{};
    GetWindowRect(filtering, &r);
    SendMessageW(filtering, CB_GETDROPPEDCONTROLRECT, 0,
                 reinterpret_cast<LPARAM>(&drop));
    SetWindowPos(filtering, nullptr, 0, 0, r.right - r.left,
        std::max(int(drop.bottom - drop.top), int(dropdown.bottom)),
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  }
  log("Launcher expanded resolution choices=%u selected=%dx%d",
      unsigned(launcherModes.size()), current.width, current.height);
}
static HWND WINAPI launcherCreateDialog(HINSTANCE module,
                                        LPCDLGTEMPLATEA dialog, HWND parent,
                                        DLGPROC proc, LPARAM param) {
  HWND window = originalCreateDialog(module, dialog, parent, proc, param);
  if (window)
    customizeLauncher(window);
  return window;
}
static void installLauncherBootstrap() {
  uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
  void **slot = importSlot(base, "CreateDialogIndirectParamA");
  if (slot) {
    originalCreateDialog = reinterpret_cast<CreateDialogFn>(*slot);
    replaceImport(slot, reinterpret_cast<void *>(launcherCreateDialog));
  }
}
