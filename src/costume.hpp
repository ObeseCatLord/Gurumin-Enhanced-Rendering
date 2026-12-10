// Costume look (transmog) and costume voices. Included after launcher.hpp
// (costumeModelPresent).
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
static int lastLogged = -2;
// The model chosen at the last player model load, for the equipped costume.
static int loadedEquipped = -1, loadedModel = -1;
static bool voiceHookTried, pspOutfitsMod, voicesChecked;
// SE slot of each costume voice and the file name expected there.
static short voiceSlot[gurumin::CostumeLast + 1][gurumin::CostumeVoiceCount];
static char voiceName[gurumin::CostumeLast + 1][gurumin::CostumeVoiceCount][16];
static bool voicesReady[gurumin::CostumeLast + 1];
using VoiceFn = int(__cdecl *)(int, const void *, float);
static VoiceFn originalVoice;
using ResourceFn = int(__cdecl *)(const char *, int);
static ResourceFn originalResourcePath;
static bool resourceHookTried;
}
extern "C" uintptr_t costumeHandItemAddress = 0, costumeScopeJumpTarget = 0;

static char *seEntry(int slot) {
  return reinterpret_cast<char *>(gameBase + costume_look::SeTable +
                                  slot * costume_look::SeEntry);
}
static bool waveFilePresent(const char *name) {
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
  int nextFree = ExtraSlotFirst;
  for (int c = 7; c <= 12; ++c) {
    voicesReady[c] = true;
    for (int k = 0; k < gurumin::CostumeVoiceCount; ++k) {
      const char *name = PspCostumeVoices[c - 7][k];
      snprintf(voiceName[c][k], 16, "%s", name);
      int slot = findSeRow(name);
      if (slot < 0 && waveFilePresent(name)) {
        while (nextFree < SeSlots && seEntry(nextFree)[0])
          ++nextFree;
        if (nextFree < SeSlots) {
          writeSeRow(nextFree, name);
          slot = nextFree;
          ++extraAdded;
        }
      }
      voiceSlot[c][k] = short(slot);
      voicesReady[c] = voicesReady[c] && slot >= 0;
    }
  }
  log("Costume voices: PSP rows=%d/%d added=%d files=%d, Kimono..Swimsuit rows added=%d, "
      "ready 7-12=%d%d%d%d%d%d 13-18=%d%d%d%d%d%d",
      pspRows, PspVoiceRows, pspAdded, pspFiles, extraAdded, voicesReady[7], voicesReady[8],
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
  if (costume < 7 || costume > gurumin::CostumeLast || !voicesReady[costume])
    return false;
  int last = gurumin::CostumeVoiceCount - 1;
  return !_stricmp(seEntry(voiceSlot[costume][last]), voiceName[costume][last]);
}
// Called once per presented frame: the game (and the PSP Outfits mod) set the
// voice variant from the equipped costume on model loads and helmet changes.
static void costumeLookFrame() {
  using namespace costume_look;
  if (!voicesChecked)
    return;
  int shown = costumeShown();
  if (!costumeLookWorn() && (shown < 7 || shown > gurumin::CostumeLast))
    return;
  game<unsigned char>(VoiceVariant) = (unsigned char)gurumin::costumeVoiceVariant(
      shown, game<int>(Helmet), costumeVoicesReady(shown));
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
  prepareCostumeVoices();
  auto target = reinterpret_cast<unsigned char *>(gameBase + PlayerVoice);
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
  }
}

static void installSamuraiLookResource();

// Same arguments as the game's call: sprintf(out, format, base, costume).
static int __cdecl costumeModelName(char *out, const char *format,
                                    const char *base, int costume) {
  using namespace costume_look;
  int model = costume;
  int look = modernSettings.costumeLook;
  unsigned unlocked = game<unsigned>(UnlockBits);
  bool present = false;
  if (look != gurumin::CostumeLookEquipped && base) {
    present = costumeModelPresent(base, look);
    model = gurumin::costumeModel(costume, look, unlocked, present);
  }
  if (model != costume)
    format = gurumin::costumeModelFormat(model);
  loadedEquipped = costume;
  loadedModel = model;
  installCostumeLookVoice();
  if (look == gurumin::CostumeSamurai)
    installSamuraiLookResource();
  if (lastLogged != model * 100 + costume) {
    lastLogged = model * 100 + costume;
    log("Costume look equipped=%d look=%d model=%d unlocked=%x present=%d",
        costume, look, model, unlocked, present);
  }
  return snprintf(out, 0x100, format, base, model);
}

// The tool Parin holds is the Popon/Samurai scope.
extern "C" int __cdecl costumeScopeShown() {
  int shown = costumeShown();
  return shown == gurumin::CostumePopon || shown == gurumin::CostumeSamurai;
}
static int __cdecl costumeResourcePath(const char *name, int flags) {
  using namespace costume_look;
  uintptr_t caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0)) - gameBase;
  if (name && costumeShown() == gurumin::CostumeSamurai && !strcmp(name, "spscop.it3"))
    for (uintptr_t rva : ScopeLoadReturns)
      if (caller == rva)
        name = "spscop2.it3";
  return originalResourcePath(name, flags);
}
static void installSamuraiLookResource() {
  using namespace costume_look;
  if (resourceHookTried)
    return;
  resourceHookTried = true;
  auto target = reinterpret_cast<unsigned char *>(gameBase + ResourcePath);
  if (target[0] != 0xe9) {
    log("Samurai look resource hook skipped: PSP Outfits mod hook not found");
    return;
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
}

extern "C" int __cdecl costumeHelmetRuleForItem(int itemOffset) {
  return gurumin::helmetRuleCostume(costumeShown(), itemOffset / costume_look::ItemStride);
}
extern "C" int __cdecl costumeHelmetRuleForLoad() {
  return gurumin::helmetRuleCostume(costumeShown(), game<int>(costume_look::Helmet));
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
  push %eax
  push %edx
  push %edi
  call _costumeHelmetRuleForItem
  add $4, %esp
  mov %eax, %ecx
  pop %edx
  pop %eax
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
  push %ecx
  push %edx
  call _costumeHelmetRuleForLoad
  pop %edx
  pop %ecx
  ret
)");

static bool patchCode(uintptr_t rva, const unsigned char *code, size_t size) {
  auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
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
  auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
  uint32_t address = uint32_t(gameBase + CostumeId);
  if (memcmp(site, opcode, opcodeSize) || memcmp(site + opcodeSize, &address, 4)) {
    log("Costume helmet check RVA=%lx not stock; skipped", (unsigned long)rva);
    return;
  }
  unsigned char code[8] = {0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
  int32_t relative = int32_t(reinterpret_cast<uintptr_t>(stub) - (gameBase + rva + 5));
  memcpy(code + 1, &relative, 4);
  log("Costume helmet check RVA=%lx patched=%d", (unsigned long)rva,
      patchCode(rva, code, opcodeSize + 4));
}

// Re-points the PSP Outfits mod's scope check calls (a call where the game
// had `cmp [costume],6`) to stubs that test the costume shown.
static void installSamuraiLookChecks() {
  using namespace costume_look;
  costumeHandItemAddress = gameBase + HandItem;
  costumeScopeJumpTarget = gameBase + ScopeJumpTarget;
  int patched = 0, total = 0;
  auto repoint = [&](uintptr_t rva, void (*stub)()) {
    ++total;
    auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
    if (site[0] != 0xe8 || site[5] != 0x90)
      return;
    unsigned char code[5] = {0xe8};
    int32_t relative = int32_t(reinterpret_cast<uintptr_t>(stub) - (gameBase + rva + 5));
    memcpy(code + 1, &relative, 4);
    patched += patchCode(rva, code, sizeof(code));
  };
  for (uintptr_t rva : ScopeChecks)
    repoint(rva, costumeScopeCheckStub);
  repoint(ScopeHandCheck, costumeScopeHandStub);
  repoint(ScopeJumpCheck, costumeScopeJumpStub);
  log("Samurai look scope checks patched=%d/%d", patched, total);
}

// Swap the rel32 of each verified call. A call that does not hold the stock
// target (another mod patched it) is left alone. The calls are redirected even
// without a look: the first model load prepares the costume voices.
static void installCostumeLook() {
  using namespace costume_look;
  if (!supported)
    return;
  for (uintptr_t rva : Calls) {
    auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
    int32_t relative;
    memcpy(&relative, site + 1, 4);
    if (site[0] != 0xe8 || gameBase + rva + 5 + relative != gameBase + Sprintf) {
      log("Costume look call RVA=%lx not stock; skipped", (unsigned long)rva);
      continue;
    }
    unsigned char code[5] = {0xe8};
    int32_t replacement = int32_t(reinterpret_cast<uintptr_t>(&costumeModelName) -
                                  (gameBase + rva + 5));
    memcpy(code + 1, &replacement, 4);
    log("Costume look call RVA=%lx redirected=%d look=%d", (unsigned long)rva,
        patchCode(rva, code, sizeof(code)), modernSettings.costumeLook);
  }
  static const unsigned char movEcx[] = {0x8b, 0x0d}, movEax[] = {0xa1};
  installHelmetCheck(HelmetItemCheck, movEcx, sizeof(movEcx), costumeHelmetItemStub);
  installHelmetCheck(HelmetLoadCheck, movEax, sizeof(movEax), costumeHelmetLoadStub);
  if (modernSettings.costumeLook == gurumin::CostumeSamurai)
    installSamuraiLookChecks();
  for (uintptr_t rva : HelmetEquipCalls) {
    auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
    int32_t relative;
    memcpy(&relative, site + 1, 4);
    static const unsigned char pushGlobal[] = {0x68, 0xc5, 0x09, 0x00, 0x00};
    if (site[0] != 0xe8 || gameBase + rva + 5 + relative != gameBase + ScriptGlobalGet ||
        memcmp(site - 10, pushGlobal, sizeof(pushGlobal))) {
      log("Costume helmet equip call RVA=%lx not stock; skipped", (unsigned long)rva);
      continue;
    }
    unsigned char code[5] = {0xe8};
    int32_t replacement = int32_t(reinterpret_cast<uintptr_t>(&costumeHelmetEquipStub) -
                                  (gameBase + rva + 5));
    memcpy(code + 1, &replacement, 4);
    log("Costume helmet equip call RVA=%lx patched=%d", (unsigned long)rva,
        patchCode(rva, code, sizeof(code)));
  }
}
