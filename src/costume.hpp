// Costume look (transmog). Included after launcher.hpp (costumeModelPresent).
// The game builds Parin's model file name with one sprintf call in
// Costume_LoadPlayerModel and one in the field's first frame (the menu
// preview model). Only those two calls are redirected: the costume id global
// stays the equipped costume, so every stat, effect, helmet and voice check
// that reads it is unchanged.
namespace costume_look {
constexpr uintptr_t CostumeId = 0xf35398;     // script global 2501 (0x1335398)
constexpr uintptr_t UnlockBits = 0x6207c4;    // costume unlock word (0xa207c4)
constexpr uintptr_t SeasonalEvent = 0x1c0aa0; // 2 on January 1-3 (0x5c0aa0)
constexpr uintptr_t Sprintf = 0x3e3bbe;       // CRT sprintf (0x7e3bbe)
// Return RVAs of the model-name calls: Costume_LoadPlayerModel (0x603391)
// and Field_Update's preview model (0x631ee7).
constexpr uintptr_t Calls[] = {0x203391, 0x231ee7};
static int lastLogged = -2;
}

// Same arguments as the game's call: sprintf(out, format, base, costume).
static int __cdecl costumeModelName(char *out, const char *format,
                                    const char *base, int costume) {
  using namespace costume_look;
  int model = costume;
  int look = modernSettings.costumeLook;
  if (look != gurumin::CostumeLookEquipped && base) {
    using SeasonFn = int(__cdecl *)();
    bool newYear = look == 7 &&
        reinterpret_cast<SeasonFn>(gameBase + SeasonalEvent)() == 2;
    model = gurumin::costumeModel(costume, look, game<unsigned>(UnlockBits),
                                  newYear, costumeModelPresent(base, look));
  }
  if (model != costume)
    format = gurumin::costumeModelFormat(model);
  if (lastLogged != model * 100 + costume) {
    lastLogged = model * 100 + costume;
    log("Costume look equipped=%d look=%d model=%d", costume, look, model);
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
