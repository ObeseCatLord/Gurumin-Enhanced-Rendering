// Costume look (transmog). Included after launcher.hpp (costumeModelPresent).
// The game builds Parin's model file name with one sprintf call in
// Costume_LoadPlayerModel and one in the field's first frame (the menu
// preview model). Only those two calls are redirected: the costume id global
// stays the equipped costume, so every stat, effect and helmet check that
// reads it is unchanged. Voice lines follow the look: the voice variant byte
// is set from the look each frame, and during the player-voice call the
// costume id reads as the look (the PSP Outfits mod picks its lines there).
namespace costume_look {
constexpr uintptr_t CostumeId = 0xf35398;     // script global 2501 (0x1335398)
constexpr uintptr_t UnlockBits = 0x6207c4;    // costume unlock word (0xa207c4)
constexpr uintptr_t SeasonalEvent = 0x1c0aa0; // 1 Christmas, 2 New Year (0x5c0aa0)
constexpr uintptr_t Sprintf = 0x3e3bbe;       // CRT sprintf (0x7e3bbe)
constexpr uintptr_t VoiceVariant = 0x7c8872;  // player voice variant byte (0xbc8872)
constexpr uintptr_t Helmet = 0xb382ac;        // player's helmet item (0xf382ac)
constexpr uintptr_t PlayerVoice = 0x2e05d0;   // player voice wrapper (0x6e05d0)
// Return RVAs of the model-name calls: Costume_LoadPlayerModel (0x603391)
// and Field_Update's preview model (0x631ee7).
constexpr uintptr_t Calls[] = {0x203391, 0x231ee7};
static int lastLogged = -2;
// The model chosen at the last player model load, for the equipped costume.
static int loadedEquipped = -1, loadedModel = -1;
static bool voiceHookTried, pspVoices;
using VoiceFn = int(__cdecl *)(int, const void *, float);
static VoiceFn originalVoice;
}

// Whether the look is on Parin right now: her model was loaded for the
// costume that is still equipped.
static bool costumeLookWorn() {
  using namespace costume_look;
  return loadedModel >= 0 && loadedModel != loadedEquipped &&
         game<int>(CostumeId) == loadedEquipped;
}
static void applyCostumeLookVoice() {
  using namespace costume_look;
  if (!costumeLookWorn())
    return;
  game<unsigned char>(VoiceVariant) = (unsigned char)gurumin::costumeVoiceVariant(
      loadedModel, game<int>(Helmet), pspVoices);
}
// Called once per presented frame: the game (and the PSP Outfits mod) set the
// voice variant from the equipped costume on model loads and helmet changes.
static void costumeLookFrame() { applyCostumeLookVoice(); }

static int __cdecl costumeLookVoice(int id, const void *position, float volume) {
  using namespace costume_look;
  if (!costumeLookWorn())
    return originalVoice(id, position, volume);
  applyCostumeLookVoice();
  int equipped = game<int>(CostumeId);
  game<int>(CostumeId) = loadedModel;
  int result = originalVoice(id, position, volume);
  game<int>(CostumeId) = equipped;
  return result;
}
// Installed at the first player model load, after the PSP Outfits mod hooked
// the same function when the game created DirectInput, so this runs first.
static void installCostumeLookVoice() {
  using namespace costume_look;
  if (voiceHookTried)
    return;
  voiceHookTried = true;
  auto target = reinterpret_cast<unsigned char *>(gameBase + PlayerVoice);
  static const unsigned char stock[] = {0x55, 0x8b, 0xec, 0x80, 0x3d};
  pspVoices = target[0] == 0xe9;
  if (!pspVoices && memcmp(target, stock, sizeof(stock))) {
    log("Costume look voice hook skipped: unknown code");
    return;
  }
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(target, reinterpret_cast<void *>(costumeLookVoice),
                      reinterpret_cast<void **>(&originalVoice))
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(target) : created;
  log("Costume look voice hook=%d pspOutfitsMod=%d", enabled, pspVoices);
  if (enabled != MH_OK && created == MH_OK)
    MH_RemoveHook(target);
}

// Same arguments as the game's call: sprintf(out, format, base, costume).
static int __cdecl costumeModelName(char *out, const char *format,
                                    const char *base, int costume) {
  using namespace costume_look;
  int model = costume, season = 0;
  int look = modernSettings.costumeLook;
  unsigned unlocked = game<unsigned>(UnlockBits);
  bool present = false;
  if (look != gurumin::CostumeLookEquipped && base) {
    using SeasonFn = int(__cdecl *)();
    if (look == 7 || look == 18)
      season = reinterpret_cast<SeasonFn>(gameBase + SeasonalEvent)();
    present = costumeModelPresent(base, look);
    model = gurumin::costumeModel(costume, look, unlocked, season, present);
  }
  if (model != costume)
    format = gurumin::costumeModelFormat(model);
  loadedEquipped = costume;
  loadedModel = model;
  installCostumeLookVoice();
  if (lastLogged != model * 100 + costume) {
    lastLogged = model * 100 + costume;
    log("Costume look equipped=%d look=%d model=%d unlocked=%x season=%d present=%d",
        costume, look, model, unlocked, season, present);
  }
  return snprintf(out, 0x100, format, base, model);
}

// Swap the rel32 of each verified call. A call that does not hold the stock
// target (another mod patched it) is left alone.
static void installCostumeLook() {
  using namespace costume_look;
  if (!supported || modernSettings.costumeLook == gurumin::CostumeLookEquipped)
    return;
  for (uintptr_t rva : Calls) {
    auto site = reinterpret_cast<unsigned char *>(gameBase + rva);
    int32_t relative;
    memcpy(&relative, site + 1, 4);
    if (site[0] != 0xe8 || gameBase + rva + 5 + relative != gameBase + Sprintf) {
      log("Costume look call RVA=%lx not stock; skipped", (unsigned long)rva);
      continue;
    }
    int32_t replacement = int32_t(reinterpret_cast<uintptr_t>(&costumeModelName) -
                                  (gameBase + rva + 5));
    DWORD old;
    if (!VirtualProtect(site + 1, 4, PAGE_EXECUTE_READWRITE, &old)) {
      log("Costume look call RVA=%lx protect error=%lu", (unsigned long)rva,
          (unsigned long)GetLastError());
      continue;
    }
    memcpy(site + 1, &replacement, 4);
    DWORD unused;
    VirtualProtect(site + 1, 4, old, &unused);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    log("Costume look call RVA=%lx redirected look=%d", (unsigned long)rva,
        modernSettings.costumeLook);
  }
}
