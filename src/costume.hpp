// Costume look (transmog) and costume voices. Included after outfits.hpp
// (the outfit table and model files).
// The game builds Parin's model file name with one sprintf call in
// Costume_LoadPlayerModel and one in the field's first frame (the menu
// preview model). Only those two calls are redirected: the costume id global
// stays the equipped costume, so stats and effects that read it are unchanged.
// Voices and helmet rules follow the costume Parin is drawn in (the look, or
// the equipped costume): costumes 7..18 get their PSP voices, which play
// through the action voice ids 151..165 remapped to SE table rows this file
// adds when the loaded map lacks them.
namespace costume_look {
constexpr uintptr_t CostumeId = 0xf35398;     // script global 2501 (0x1335398)
constexpr uintptr_t UnlockBits = 0x6207c4;    // costume unlock word (0xa207c4)
constexpr uintptr_t Sprintf = 0x3e3bbe;       // CRT sprintf (0x7e3bbe)
constexpr uintptr_t VoiceVariant = 0x7c8872;  // player voice variant byte (0xbc8872)
constexpr uintptr_t Helmet = 0xb382ac;        // player's helmet item (0xf382ac)
constexpr uintptr_t CurrentMap = 0xf32c78;    // map being played (0x1332c78); 0 and 1 at the title
// Closet flags (script globals): ch[2089] Kimono, set by the scene start
// (0x6b16e0) on Jan 1-3 only; ch[437] PSP Santa outfit, set by the PSP mod's
// KaguTest(99993) handler on Dec 24 (from 19:00) and Dec 25 only.
constexpr uintptr_t KimonoFlag = 0xf34d28, SantaFlag = 0xf33358;
constexpr uintptr_t KaguTest = 0x1fd1b0;      // script KaguTest(id, arg) (0x5fd1b0)
constexpr int KaguTestCloset = 99993;         // fills the closet flags ch[420..437]
// SeasonalEvent() (0x5c0aa0): 1 at Christmas, 2 on Jan 1-3. Costume_LoadPlayerModel
// (returning to 0x6032cc) resets costume 7 (Kimono) to 0 unless 2; the PSP
// Outfits mod's reload hook resets costume 18 (Santa) to 0 unless 1.
constexpr uintptr_t SeasonalEvent = 0x1c0aa0, SeasonalEventLoaderReturn = 0x2032cc;
constexpr int SeasonalChristmas = 1, SeasonalNewYear = 2;
constexpr uintptr_t PlayerVoice = 0x2e05d0;   // player voice wrapper (0x6e05d0)
// Return RVAs of the model-name calls: Costume_LoadPlayerModel (0x603391)
// and Field_Update's preview model (0x631ee7).
constexpr uintptr_t Calls[] = {0x203391, 0x231ee7};
// Helmet refusal loads of the costume id: item use (0x5b2cda, `mov ecx,[id]`,
// the item's offset item*0xc0 is in edi) and Costume_LoadPlayerModel's helmet
// removal (0x6035fc, `mov eax,[id]`).
constexpr uintptr_t HelmetItemCheck = 0x1b2cda, HelmetLoadCheck = 0x2035fc;
// The equip script command (in the script interpreter 0x60cb10) reads the
// costume through the script global getter (0x5ec240, thiscall, global 2501)
// at 0x615507 (Popon) and 0x615536 (Nurse, Leopard, Swimsuit); edi holds the
// item offset there too.
constexpr uintptr_t ScriptGlobalGet = 0x1ec240;
// Samurai look: the PSP Outfits mod turns the visual `costume == Popon` checks
// into calls to "Popon or Samurai" (equipped costume). These are re-pointed to
// the costume shown: hand tool model and its scope nodes (Char_SetHandTool
// 0x640602/0x64073e, 0x6408a2/0x64097d, Field_Update 0x631f5b/0x632007), the
// tool glow effects (0x633721) and two script effect sites (0x61762e, whose
// cave then loads the hand item 0xf382b0, and 0x618ecf, whose cave jumps to
// 0x618faa). Popon's drill energy rules (0x5aa859, 0x5aabb3) stay equipped.
constexpr uintptr_t ScopeChecks[] = {0x240602, 0x24073e, 0x2408a2, 0x24097d,
                                     0x231f5b, 0x232007, 0x233721};
constexpr uintptr_t ScopeHandCheck = 0x21762e, ScopeJumpCheck = 0x218ecf;
constexpr uintptr_t HandItem = 0xb382b0, ScopeJumpTarget = 0x218faa;
// Tool model loader hooked by the PSP mod (spscop -> spscop2 for an equipped
// Samurai); callers by return address: the two hand tool loads and Field_Update.
constexpr uintptr_t ResourcePath = 0x3a31f0;
constexpr uintptr_t ScopeLoadReturns[] = {0x24065f, 0x240943, 0x231fb5};
constexpr uintptr_t HelmetEquipCalls[] = {0x215507, 0x215536};
constexpr int ItemStride = 0xc0;
// SE table (0xfabf00): 1100 entries of 64 bytes, name[32] then loop, distance
// and two flags. The PSP Outfits mod's rows are slots 964..1053 named
// pspv1331..pspv1420 (its voiceTableReady); new files take free slots from 1054.
constexpr uintptr_t SeTable = 0xbabf00;
constexpr int SeSlots = 1100, SeEntry = 64, SeName = 32;
constexpr int PspVoiceFirst = 964, PspVoiceNameOffset = 367, ExtraSlotFirst = 1054;
constexpr int PspVoiceRows = 6 * gurumin::CostumeVoiceCount;
// PSP SE rows 1241..1330 (Kimono .. Swimsuit), in voice id order 151..165.
constexpr const char *PspCostumeVoices[6][gurumin::CostumeVoiceCount] = {
    {"vse31_00", "vse31_01", "vse31_02", "vse31_03", "vse31_04", "vse01_18", "vse01_19",
     "vse01_20", "vse01_21", "vse01_22", "vse31_05", "vse31_06", "vse01_41", "vse01_42",
     "vse31_07"},
    {"vse01_01", "vse01_02", "vse01_06", "vse21_00", "vse21_01", "vse01_18", "vse01_20",
     "vse01_21", "vse01_23", "vse01_30", "vse01_38", "vse01_39", "vse01_41", "vse01_42",
     "vse21_02"},
    {"vse22_00", "vse22_01", "vse22_02", "vse22_03", "vse22_04", "vse01_18", "vse01_20",
     "vse01_22", "vse01_24", "vse01_30", "vse22_05", "vse22_06", "vse22_07", "vse22_08",
     "vse22_09"},
    {"vse27_00", "vse27_01", "vse27_02", "vse27_03", "vse27_04", "vse01_18", "vse01_19",
     "vse01_20", "vse01_21", "vse01_22", "vse27_05", "vse27_06", "vse27_07", "vse27_08",
     "vse27_09"},
    {"vse20_00", "vse20_01", "vse20_02", "vse20_03", "vse20_04", "vse02_05", "vse02_06",
     "vse01_18", "vse01_21", "vse02_09", "vse20_05", "vse20_06", "vse20_07", "vse20_08",
     "vse20_09"},
    {"vse01_00", "vse01_01", "vse01_02", "vse01_07", "vse26_00", "vse01_18", "vse01_19",
     "vse01_20", "vse01_21", "vse01_22", "vse01_39", "vse01_40", "vse01_41", "vse01_42",
     "vse26_01"}};
// PSP SE rows 1331..1420 (Vampire .. Santa): the English PSP lines. The Steam
// game ships these files (vag -> wav of the PSP disc) but never plays them;
// the Santa outfit's vse32 files are on neither PSP disc.
constexpr const char *PspOutfitEnglishVoices[6][gurumin::CostumeVoiceCount] = {
    {"vse28_00", "vse28_01", "vse28_02", "vse28_03", "vse28_04", "vse05_08", "vse05_05",
     "vse05_06", "vse05_01", "vse07_05", "vse28_05", "vse28_06", "vse28_07", "vse28_08",
     "vse28_09"},
    {"vse01_00", "vse01_01", "vse01_02", "vse01_07", "vse05_03", "vse01_18", "vse01_22",
     "vse01_19", "vse01_30", "vse01_20", "vse24_00", "vse24_01", "vse24_02", "vse24_03",
     "vse24_04"},
    {"vse01_03", "vse01_06", "vse01_00", "vse25_00", "vse25_01", "vse07_05", "vse01_22",
     "vse01_20", "vse01_23", "vse01_18", "vse25_02", "vse07_10", "vse25_03", "vse07_12",
     "vse25_04"},
    {"vse23_00", "vse23_01", "vse23_02", "vse23_07", "vse23_08", "vse23_18", "vse23_19",
     "vse23_20", "vse23_21", "vse23_22", "vse23_39", "vse23_40", "vse23_41", "vse23_42",
     "vse23_50"},
    {"vse01_00", "vse01_01", "vse01_02", "vse29_00", "vse29_01", "vse01_18", "vse01_19",
     "vse01_20", "vse01_21", "vse01_22", "vse29_02", "vse29_03", "vse29_04", "vse29_05",
     "vse29_06"},
    {"vse06_03", "vse01_03", "vse01_02", "vse32_00", "vse32_01", "vse01_19", "vse01_21",
     "vse01_24", "vse01_29", "vse01_27", "vse32_02", "vse01_38", "vse01_41", "vse01_42",
     "vse32_03"}};
// Text replacement slots (0x7a5ca0, cdecl slot, from, to), set by
// Costume_LoadPlayerModel right after the model name (return 0x6033df); the PSP
// Outfits mod hooks it to name the drill "Samurai Sword" for an equipped Samurai.
constexpr uintptr_t NameMap = 0x3a5ca0, NameMapReturn = 0x2033df;
static int lastLogged = -2;
// The model chosen at the last player model load, for the equipped costume.
static int loadedEquipped = -1, loadedModel = -1;
static bool voiceHookTried, pspOutfitsMod, voicesChecked;
// SE slot of each costume voice and the file name expected there.
static short voiceSlot[gurumin::CostumeMax + 1][gurumin::CostumeVoiceCount];
static char voiceName[gurumin::CostumeMax + 1][gurumin::CostumeVoiceCount][16];
static bool voicesReady[gurumin::CostumeMax + 1];
using VoiceFn = int(__cdecl *)(int, const void *, float);
static VoiceFn originalVoice;
using ResourceFn = int(__cdecl *)(const char *, int);
static ResourceFn originalResourcePath;
static bool resourceHookTried, nameMapHookTried;
using NameMapFn = int(__cdecl *)(int, const char *, const char *);
static NameMapFn originalNameMap;
static unsigned lastUnlocks = ~0u;
using KaguTestFn = int(__cdecl *)(int, int);
static KaguTestFn originalKaguTest;
static bool kaguTestHookTried;
using SeasonalEventFn = int(__cdecl *)();
static SeasonalEventFn originalSeasonalEvent;
// Player 0's last loaded variant: the model loader skips the load when the
// variant asked for equals it (0x1488067).
constexpr uintptr_t LoadedVariant = 0x1088067;
// psp_outfits.hpp does the PSP Outfits mod's work (that mod is not loaded),
// and patched the Popon tool checks itself.
static bool nativePspOutfits, nativePoponTool;
}
extern "C" {
uintptr_t costumeHandItemAddress = 0, costumeScopeJumpTarget = 0;
}

static bool pspOutfitsActive() {
  return costume_look::pspOutfitsMod || outfits::pspOutfitsDll || costume_look::nativePspOutfits;
}
static char *seEntry(int slot) {
  return reinterpret_cast<char *>(gameAddress(costume_look::SeTable) +
                                  slot * costume_look::SeEntry);
}
static bool waveFilePresent(const char *name) {
  if (mod_files::hasReplacement((std::string(name) + ".itm").c_str()))
    return true;
  char path[MAX_PATH];
  DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
  char *slash = n && n < MAX_PATH ? strrchr(path, '\\') : nullptr;
  if (!slash || size_t(slash - path) + 10 + strlen(name) >= MAX_PATH)
    return false;
  snprintf(slash + 1, MAX_PATH - (slash + 1 - path), "wav\\%s.itm", name);
  DWORD attributes = GetFileAttributesA(path);
  return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}
static void writeSeRow(int slot, const char *name) {
  char *entry = seEntry(slot);
  memset(entry, 0, costume_look::SeEntry);
  snprintf(entry, costume_look::SeName, "%s", name);
}
static int findSeRow(const char *name) {
  for (int slot = 0; slot < costume_look::SeSlots; ++slot)
    if (!_stricmp(seEntry(slot), name))
      return slot;
  return -1;
}

// Finds or adds the SE rows of every costume voice. Rows already in the map
// are used as they are; a row is added only in an empty slot and only for a
// wav file that exists, so a map that uses these slots is left alone.
static void prepareCostumeVoices() {
  using namespace costume_look;
  voicesChecked = true;
  int pspRows = 0, emptyPsp = 0, extraAdded = 0;
  for (int i = 0; i < PspVoiceRows; ++i) {
    char *name = voiceName[13 + i / gurumin::CostumeVoiceCount][i % gurumin::CostumeVoiceCount];
    snprintf(name, 16, "pspv%d", PspVoiceFirst + i + PspVoiceNameOffset);
    char *entry = seEntry(PspVoiceFirst + i);
    pspRows += !_stricmp(entry, name);
    emptyPsp += !entry[0];
  }
  bool pspFiles = waveFilePresent("pspv1331") && waveFilePresent("pspv1420");
  bool pspAdded = pspRows != PspVoiceRows && emptyPsp == PspVoiceRows && pspFiles;
  if (pspAdded) {
    for (int i = 0; i < PspVoiceRows; ++i)
      writeSeRow(PspVoiceFirst + i,
                 voiceName[13 + i / gurumin::CostumeVoiceCount][i % gurumin::CostumeVoiceCount]);
    pspRows = PspVoiceRows;
  }
  for (int c = 13; c <= gurumin::CostumeLast; ++c) {
    voicesReady[c] = pspRows == PspVoiceRows;
    for (int k = 0; k < gurumin::CostumeVoiceCount; ++k)
      voiceSlot[c][k] = short(PspVoiceFirst + (c - 13) * gurumin::CostumeVoiceCount + k);
  }
  // Free slots: after the PSP rows first, then the gaps below them.
  int nextFree = ExtraSlotFirst, nextGap = 1;
  auto freeSlot = [&]() {
    while (nextFree < SeSlots && seEntry(nextFree)[0])
      ++nextFree;
    if (nextFree < SeSlots)
      return nextFree;
    while (nextGap < PspVoiceFirst && seEntry(nextGap)[0])
      ++nextGap;
    return nextGap < PspVoiceFirst ? nextGap : -1;
  };
  // A costume's set is used only when every file exists.
  auto prepareSet = [&](int c, const char *const *names) {
    for (int k = 0; k < gurumin::CostumeVoiceCount; ++k)
      if (findSeRow(names[k]) < 0 && !waveFilePresent(names[k]))
        return false;
    for (int k = 0; k < gurumin::CostumeVoiceCount; ++k) {
      int slot = findSeRow(names[k]);
      if (slot < 0 && (slot = freeSlot()) >= 0) {
        writeSeRow(slot, names[k]);
        ++extraAdded;
      }
      if (slot < 0)
        return false;
      voiceSlot[c][k] = short(slot);
      snprintf(voiceName[c][k], 16, "%s", names[k]);
    }
    return true;
  };
  for (int c = 7; c <= 12; ++c)
    voicesReady[c] = prepareSet(c, PspCostumeVoices[c - 7]);
  int customSets = 0;
  for (int c = gurumin::OutfitFirstPsp; c <= gurumin::CostumeMax; ++c) {
    const gurumin::Outfit *outfit = outfits::find(c);
    if (!outfit || !outfit->hasVoices)
      continue;
    const char *names[gurumin::CostumeVoiceCount];
    for (int k = 0; k < gurumin::CostumeVoiceCount; ++k)
      names[k] = outfit->voices[k];
    voicesReady[c] = prepareSet(c, names);
    customSets += voicesReady[c];
    if (!voicesReady[c])
      log("Outfit %d voices not used: a voice file is missing or the sound table is full", c);
  }
  int englishSets = 0;
  if (modernSettings.pspOutfitVoices == gurumin::PspOutfitVoicesGame)
    for (int c = 13; c <= gurumin::CostumeLast; ++c) {
      if (outfits::find(c) && outfits::find(c)->hasVoices)
        continue;
      short slots[gurumin::CostumeVoiceCount];
      char names[gurumin::CostumeVoiceCount][16];
      memcpy(slots, voiceSlot[c], sizeof(slots));
      memcpy(names, voiceName[c], sizeof(names));
      if (prepareSet(c, PspOutfitEnglishVoices[c - 13])) {
        voicesReady[c] = true;
        ++englishSets;
      } else {
        memcpy(voiceSlot[c], slots, sizeof(slots));
        memcpy(voiceName[c], names, sizeof(names));
      }
    }
  log("Costume voices: PSP rows=%d/%d added=%d files=%d, rows added=%d, English PSP outfit "
      "sets=%d, outfit sets=%d, ready 7-12=%d%d%d%d%d%d 13-18=%d%d%d%d%d%d",
      pspRows, PspVoiceRows, pspAdded, pspFiles, extraAdded, englishSets, customSets,
      voicesReady[7], voicesReady[8],
      voicesReady[9], voicesReady[10], voicesReady[11], voicesReady[12], voicesReady[13],
      voicesReady[14], voicesReady[15], voicesReady[16], voicesReady[17], voicesReady[18]);
}

// Whether the look is on Parin right now: her model was loaded for the
// costume that is still equipped.
static bool costumeLookWorn() {
  using namespace costume_look;
  return loadedModel >= 0 && loadedModel != loadedEquipped &&
         game<int>(CostumeId) == loadedEquipped;
}
// The costume Parin is drawn in.
static int costumeShown() {
  using namespace costume_look;
  return costumeLookWorn() ? loadedModel : game<int>(CostumeId);
}
// The costume's voice rows are prepared and still in the table (a map reload
// would clear the added rows).
static bool costumeVoicesReady(int costume) {
  using namespace costume_look;
  if (costume < 7 || costume > gurumin::CostumeMax || !voicesReady[costume])
    return false;
  int last = gurumin::CostumeVoiceCount - 1;
  return !_stricmp(seEntry(voiceSlot[costume][last]), voiceName[costume][last]);
}
// Called once per presented frame: the game (and the PSP Outfits mod) set the
// voice variant from the equipped costume on model loads and helmet changes.
static void setSeasonalOutfitFlags() {
  using namespace costume_look;
  if (!modernSettings.seasonalOutfitsAllYear)
    return;
  game<int>(KimonoFlag) = 1;
  if (pspOutfitsActive())
    game<int>(SantaFlag) = 1;
}
static void costumeLookFrame() {
  using namespace costume_look;
  setSeasonalOutfitFlags();
  if (!voicesChecked)
    return;
  int shown = costumeShown();
  if (!costumeLookWorn() && (shown < 7 || shown > gurumin::CostumeMax))
    return;
  const gurumin::Outfit *outfit = outfits::find(shown);
  game<unsigned char>(VoiceVariant) = (unsigned char)(
      outfit && outfit->hasVoices
          ? gurumin::outfitVoiceVariant(*outfit, game<int>(Helmet), costumeVoicesReady(shown))
          : gurumin::costumeVoiceVariant(shown, game<int>(Helmet), costumeVoicesReady(shown)));
}

static int __cdecl costumeLookVoice(int id, const void *position, float volume) {
  using namespace costume_look;
  int shown = costumeShown();
  int k = id - gurumin::CostumeVoiceFirst;
  if (k >= 0 && k < gurumin::CostumeVoiceCount && game<unsigned char>(VoiceVariant) == 1 &&
      costumeVoicesReady(shown) && voiceSlot[shown][k] >= 0)
    id = voiceSlot[shown][k];
  return originalVoice(id, position, volume);
}
// Installed at the first player model load, after the PSP Outfits mod hooked
// the same function when the game created DirectInput, so this runs first.
static void installCostumeLookVoice() {
  using namespace costume_look;
  if (voiceHookTried)
    return;
  voiceHookTried = true;
  auto target = reinterpret_cast<unsigned char *>(gameAddress(PlayerVoice));
  static const unsigned char stock[] = {0x55, 0x8b, 0xec, 0x80, 0x3d};
  pspOutfitsMod = target[0] == 0xe9;
  if (!pspOutfitsMod && memcmp(target, stock, sizeof(stock))) {
    voicesChecked = false;
    log("Costume voice hook skipped: unknown code");
    return;
  }
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(target, reinterpret_cast<void *>(costumeLookVoice),
                      reinterpret_cast<void **>(&originalVoice))
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(target) : created;
  log("Costume voice hook=%d pspOutfitsMod=%d", enabled, pspOutfitsMod);
  if (enabled != MH_OK) {
    voicesChecked = false;
    if (created == MH_OK)
      MH_RemoveHook(target);
  } else {
    prepareCostumeVoices();
  }
}

static bool installSamuraiLookResource();
static bool installSamuraiLookChecks();
static void installSamuraiLookName();
// A look that holds Popon's tool needs the tool checks to follow the look:
// re-pointed PSP Outfits mod patches, or psp_outfits.hpp's own.
static bool poponToolLookReady() {
  if (costume_look::nativePoponTool)
    return true;
  return outfits::pspOutfitsDll && costume_look::pspOutfitsMod && installSamuraiLookResource() &&
         installSamuraiLookChecks();
}
// After the closet's KaguTest(99993) (whose PSP handler clears the Santa flag
// outside Christmas) the seasonal flags are set again, for closet scripts that
// read them after the call.
static int __cdecl seasonalKaguTest(int id, int arg) {
  int result = costume_look::originalKaguTest(id, arg);
  if (id == costume_look::KaguTestCloset)
    setSeasonalOutfitFlags();
  return result;
}
static bool calledFromPspOutfitsMod(uintptr_t caller) {
  HMODULE module = nullptr;
  return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<const char *>(caller), &module) &&
         module && module == GetModuleHandleA("dinput8.dll");
}
// The model loader keeps an equipped Kimono only on New Year and the PSP
// Outfits mod keeps the Santa outfit only at Christmas; other callers see the
// real date.
__attribute__((noinline)) static int __cdecl seasonalEventForOutfits() {
  using namespace costume_look;
  auto caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
  if (caller == gameAddress(SeasonalEventLoaderReturn))
    return SeasonalNewYear;
  if (calledFromPspOutfitsMod(caller))
    return SeasonalChristmas;
  return originalSeasonalEvent();
}
static MH_STATUS installHook(uintptr_t rva, void *detour, void **original) {
  auto target = reinterpret_cast<unsigned char *>(gameAddress(rva));
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(target, detour, original)
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(target) : created;
  if (enabled != MH_OK && created == MH_OK)
    MH_RemoveHook(target);
  return enabled;
}
// Installed at the first player model load, after the PSP Outfits mod hooked
// the same function, so this runs first and its handler runs inside.
static void installSeasonalOutfits() {
  using namespace costume_look;
  if (kaguTestHookTried || !modernSettings.seasonalOutfitsAllYear)
    return;
  kaguTestHookTried = true;
  // Without the PSP Outfits mod, psp_outfits.hpp's KaguTest hook sets the flags.
  auto closet = nativePspOutfits
      ? MH_OK
      : installHook(KaguTest, reinterpret_cast<void *>(seasonalKaguTest),
                    reinterpret_cast<void **>(&originalKaguTest));
  auto kimono = installHook(SeasonalEvent, reinterpret_cast<void *>(seasonalEventForOutfits),
                            reinterpret_cast<void **>(&originalSeasonalEvent));
  log("Seasonal outfits all year: closet hook=%d date hook=%d pspOutfitsMod=%d",
      closet, kimono, pspOutfitsMod);
}
// Keeps the game's unlock word in the INI so the settings window can mark
// locked costumes before a save is loaded.
static void recordCostumeUnlocks(unsigned unlocked) {
  using namespace costume_look;
  if (unlocked == lastUnlocks || !modernIniPath())
    return;
  lastUnlocks = unlocked;
  char text[16];
  snprintf(text, sizeof(text), "%u", unlocked & 0xffff);
  WritePrivateProfileStringA("GuruminModern", "KnownCostumeUnlocks", text, modernIni);
}

// Same arguments as the game's call: sprintf(out, format, base, costume).
static int __cdecl costumeModelName(char *out, const char *format,
                                    const char *base, int costume) {
  using namespace costume_look;
  int model = costume;
  int look = modernSettings.costumeLook;
  unsigned unlocked = game<unsigned>(UnlockBits);
  bool present = false;
  int map = game<int>(CurrentMap);
  installCostumeLookVoice();
  installSeasonalOutfits();
  bool poponToolLook = look != gurumin::CostumePopon && outfits::holdsPoponTool(look);
  if (look != gurumin::CostumeLookEquipped && base &&
      !(poponToolLook && gurumin::titleMap(map))) {
    present = outfits::modelPresent(base, look);
    model = gurumin::costumeModel(costume, look, unlocked, present);
    if (outfits::holdsPoponTool(costume))
      model = costume;
    if (poponToolLook && model != costume && !poponToolLookReady())
      model = costume;
  }
  loadedEquipped = costume;
  loadedModel = model;
  if (poponToolLook)
    installSamuraiLookName();
  for (int c = 7; voicesChecked && c <= gurumin::CostumeMax; ++c) {
    if (voicesReady[c] && !costumeVoicesReady(c)) {
      prepareCostumeVoices();
      break;
    }
  }
  if (lastLogged != model * 100 + costume) {
    lastLogged = model * 100 + costume;
    log("Costume look equipped=%d (%s) look=%d (%s) model=%d (%s) unlocked=%x present=%d map=%d",
        costume, outfits::displayName(costume), look,
        look == gurumin::CostumeLookEquipped ? "same as equipped" : outfits::displayName(look),
        model, outfits::displayName(model), unlocked, present, map);
  }
  recordCostumeUnlocks(unlocked);
  if (outfits::find(model))
    return snprintf(out, 0x100, "%s", outfits::modelFile(base, model).c_str());
  if (model != costume)
    format = gurumin::costumeModelFormat(model);
  return snprintf(out, 0x100, format, base, model);
}

// The tool Parin holds is the Popon/Samurai scope.
extern "C" int __cdecl costumeScopeShown() {
  return outfits::holdsPoponTool(costumeShown());
}
// The PSP Outfits mod's hook (a jmp) when it is loaded, else the game's own
// prologue (push ebp; mov ebp,esp).
static bool stockOrPspHook(const unsigned char *target) {
  if (outfits::pspOutfitsDll)
    return target[0] == 0xe9;
  return target[0] == 0x55 && target[1] == 0x8b && target[2] == 0xec;
}
static int __cdecl costumeResourcePath(const char *name, int flags) {
  using namespace costume_look;
  uintptr_t caller = steamRva(uintptr_t(__builtin_return_address(0)));
  const gurumin::Outfit *outfit = outfits::find(costumeShown());
  if (name && outfit && outfit->poponTool && outfit->toolModel[0] && !strcmp(name, "spscop.it3"))
    for (uintptr_t rva : ScopeLoadReturns)
      if (caller == rva)
        name = outfit->toolModel;
  return originalResourcePath(name, flags);
}
static bool installSamuraiLookResource() {
  using namespace costume_look;
  static bool ready;
  if (resourceHookTried)
    return ready;
  resourceHookTried = true;
  auto target = reinterpret_cast<unsigned char *>(gameAddress(ResourcePath));
  if (!stockOrPspHook(target)) {
    log("Samurai look resource hook skipped: unknown code");
    return false;
  }
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(target, reinterpret_cast<void *>(costumeResourcePath),
                      reinterpret_cast<void **>(&originalResourcePath))
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(target) : created;
  log("Samurai look resource hook=%d", enabled);
  if (enabled != MH_OK && created == MH_OK)
    MH_RemoveHook(target);
  ready = enabled == MH_OK;
  return ready;
}
// Does what the PSP mod's name map does, for the model loaded instead of the
// equipped costume. Calls from here pass through the PSP hook unchanged.
static int __cdecl costumeNameMap(int slot, const char *from, const char *to) {
  using namespace costume_look;
  uintptr_t caller = steamRva(uintptr_t(__builtin_return_address(0)));
  if (caller != NameMapReturn || slot != 1)
    return originalNameMap(slot, from, to);
  const gurumin::Outfit *outfit = outfits::find(loadedModel);
  if (outfit && outfit->poponTool && outfit->toolName[0]) {
    std::string name = gurumin::outfitGameText(outfit->toolName, false);
    std::string lower = gurumin::outfitGameText(outfit->toolName, true);
    originalNameMap(2, "Drill", name.c_str());
    originalNameMap(3, from, name.c_str());
    return originalNameMap(1, "drill", lower.c_str());
  }
  originalNameMap(2, "", "");
  originalNameMap(3, "", "");
  return originalNameMap(1, from, to);
}
static void installSamuraiLookName() {
  using namespace costume_look;
  if (nameMapHookTried)
    return;
  nameMapHookTried = true;
  auto target = reinterpret_cast<unsigned char *>(gameAddress(NameMap));
  if (!stockOrPspHook(target)) {
    log("Samurai look name hook skipped: unknown code");
    return;
  }
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(target, reinterpret_cast<void *>(costumeNameMap),
                      reinterpret_cast<void **>(&originalNameMap))
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(target) : created;
  log("Samurai look name hook=%d", enabled);
  if (enabled != MH_OK && created == MH_OK)
    MH_RemoveHook(target);
}

// An outfit that refuses helmets is read as the Swimsuit (12), which does.
static int helmetRuleFor(int helmet) {
  int shown = costumeShown();
  return outfits::refusesHelmets(shown) ? 12 : gurumin::helmetRuleCostume(shown, helmet);
}
extern "C" int __cdecl costumeHelmetRuleForItem(int itemOffset) {
  return helmetRuleFor(itemOffset / costume_look::ItemStride);
}
extern "C" int __cdecl costumeHelmetRuleForLoad() {
  return helmetRuleFor(game<int>(costume_look::Helmet));
}
extern "C" void costumeHelmetItemStub();
extern "C" void costumeHelmetLoadStub();
extern "C" void costumeHelmetEquipStub();
extern "C" void costumeScopeCheckStub();
extern "C" void costumeScopeHandStub();
extern "C" void costumeScopeJumpStub();
// The replaced instructions load the costume id into ecx (item use) or eax
// (model load); every other register is kept.
asm(R"(
.text
.globl _costumeHelmetItemStub
_costumeHelmetItemStub:
  pushf
  push %eax
  push %edx
  push %edi
  call _costumeHelmetRuleForItem
  add $4, %esp
  mov %eax, %ecx
  pop %edx
  pop %eax
  popf
  ret
.globl _costumeScopeCheckStub
_costumeScopeCheckStub:
  push %eax
  push %ecx
  push %edx
  call _costumeScopeShown
  cmp $1, %eax
  pop %edx
  pop %ecx
  pop %eax
  ret
.globl _costumeScopeHandStub
_costumeScopeHandStub:
  push %ecx
  push %edx
  call _costumeScopeShown
  pop %edx
  pop %ecx
  cmp $1, %eax
  mov _costumeHandItemAddress, %eax
  mov (%eax), %eax
  ret
.globl _costumeScopeJumpStub
_costumeScopeJumpStub:
  push %eax
  push %ecx
  push %edx
  call _costumeScopeShown
  cmp $1, %eax
  pop %edx
  pop %ecx
  pop %eax
  jne 1f
  push %eax
  mov _costumeScopeJumpTarget, %eax
  mov %eax, 4(%esp)
  pop %eax
1:
  ret
.globl _costumeHelmetEquipStub
_costumeHelmetEquipStub:
  push %ecx
  push %edx
  push %edi
  call _costumeHelmetRuleForItem
  add $4, %esp
  pop %edx
  pop %ecx
  ret $4
.globl _costumeHelmetLoadStub
_costumeHelmetLoadStub:
  pushf
  push %ecx
  push %edx
  call _costumeHelmetRuleForLoad
  pop %edx
  pop %ecx
  popf
  ret
)");

static bool patchCode(uintptr_t rva, const unsigned char *code, size_t size) {
  auto site = reinterpret_cast<unsigned char *>(gameAddress(rva));
  DWORD old;
  if (!VirtualProtect(site, size, PAGE_EXECUTE_READWRITE, &old))
    return false;
  memcpy(site, code, size);
  DWORD unused;
  VirtualProtect(site, size, old, &unused);
  FlushInstructionCache(GetCurrentProcess(), site, size);
  return true;
}
// Replaces a `mov reg,[costume id]` (opcode bytes then the absolute address)
// with a call to `stub`, padded with nops.
static void installHelmetCheck(uintptr_t rva, const unsigned char *opcode, size_t opcodeSize,
                               void (*stub)()) {
  using namespace costume_look;
  auto site = reinterpret_cast<unsigned char *>(gameAddress(rva));
  uint32_t address = uint32_t(gameAddress(CostumeId));
  if (memcmp(site, opcode, opcodeSize) || memcmp(site + opcodeSize, &address, 4)) {
    log("Costume helmet check RVA=%lx not stock; skipped", (unsigned long)rva);
    return;
  }
  unsigned char code[8] = {0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
  int32_t relative = int32_t(reinterpret_cast<uintptr_t>(stub) - (gameAddress(rva) + 5));
  memcpy(code + 1, &relative, 4);
  log("Costume helmet check RVA=%lx patched=%d", (unsigned long)rva,
      patchCode(rva, code, opcodeSize + 4));
}

// Re-points the PSP Outfits mod's scope check calls (a call where the game
// had `cmp [costume],6`) to stubs that test the costume shown.
static bool installSamuraiLookChecks() {
  using namespace costume_look;
  static bool tried, ready;
  if (tried)
    return ready;
  tried = true;
  auto compatible = [](uintptr_t rva) {
    auto site = reinterpret_cast<const unsigned char *>(gameAddress(rva));
    return site[0] == 0xe8 && site[5] == 0x90;
  };
  if (!std::all_of(std::begin(ScopeChecks), std::end(ScopeChecks), compatible) ||
      !compatible(ScopeHandCheck) || !compatible(ScopeJumpCheck)) {
    log("Samurai look scope checks skipped: PSP Outfits patches not found");
    return false;
  }
  costumeHandItemAddress = gameAddress(HandItem);
  costumeScopeJumpTarget = gameAddress(ScopeJumpTarget);
  int patched = 0, total = 0;
  auto repoint = [&](uintptr_t rva, void (*stub)()) {
    ++total;
    unsigned char code[5] = {0xe8};
    int32_t relative = int32_t(reinterpret_cast<uintptr_t>(stub) - (gameAddress(rva) + 5));
    memcpy(code + 1, &relative, 4);
    patched += patchCode(rva, code, sizeof(code));
  };
  for (uintptr_t rva : ScopeChecks)
    repoint(rva, costumeScopeCheckStub);
  repoint(ScopeHandCheck, costumeScopeHandStub);
  repoint(ScopeJumpCheck, costumeScopeJumpStub);
  log("Samurai look scope checks patched=%d/%d", patched, total);
  ready = patched == total;
  return ready;
}

// Swap the rel32 of each verified call. A call that does not hold the stock
// target (another mod patched it) is left alone. The calls are redirected even
// without a look: the first model load prepares the costume voices.
static void installPspOutfits();
static void installCostumeLook() {
  using namespace costume_look;
  if (!supported)
    return;
  outfits::load();
  installPspOutfits();
  for (uintptr_t rva : Calls) {
    auto site = reinterpret_cast<unsigned char *>(gameAddress(rva));
    int32_t relative;
    memcpy(&relative, site + 1, 4);
    if (site[0] != 0xe8 || gameAddress(rva) + 5 + relative != gameAddress(Sprintf)) {
      log("Costume look call RVA=%lx not stock; skipped", (unsigned long)rva);
      continue;
    }
    unsigned char code[5] = {0xe8};
    int32_t replacement = int32_t(reinterpret_cast<uintptr_t>(&costumeModelName) -
                                  (gameAddress(rva) + 5));
    memcpy(code + 1, &replacement, 4);
    log("Costume look call RVA=%lx redirected=%d look=%d", (unsigned long)rva,
        patchCode(rva, code, sizeof(code)), modernSettings.costumeLook);
  }
  static const unsigned char movEcx[] = {0x8b, 0x0d}, movEax[] = {0xa1};
  installHelmetCheck(HelmetItemCheck, movEcx, sizeof(movEcx), costumeHelmetItemStub);
  installHelmetCheck(HelmetLoadCheck, movEax, sizeof(movEax), costumeHelmetLoadStub);
  for (uintptr_t rva : HelmetEquipCalls) {
    auto site = reinterpret_cast<unsigned char *>(gameAddress(rva));
    int32_t relative;
    memcpy(&relative, site + 1, 4);
    static const unsigned char pushGlobal[] = {0x68, 0xc5, 0x09, 0x00, 0x00};
    if (site[0] != 0xe8 || gameAddress(rva) + 5 + relative != gameAddress(ScriptGlobalGet) ||
        memcmp(site - 10, pushGlobal, sizeof(pushGlobal))) {
      log("Costume helmet equip call RVA=%lx not stock; skipped", (unsigned long)rva);
      continue;
    }
    unsigned char code[5] = {0xe8};
    int32_t replacement = int32_t(reinterpret_cast<uintptr_t>(&costumeHelmetEquipStub) -
                                  (gameAddress(rva) + 5));
    memcpy(code + 1, &replacement, 4);
    log("Costume helmet equip call RVA=%lx patched=%d", (unsigned long)rva,
        patchCode(rva, code, sizeof(code)));
  }
}
