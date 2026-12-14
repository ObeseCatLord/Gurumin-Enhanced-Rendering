// PSP outfits without the separate PSP Outfits mod: what its dinput8.dll does
// (closet unlocks and flags, the outfit check at model loads, the Samurai's
// sword), done here when that DLL is not loaded. Custom outfits (outfits.hpp)
// use the same paths. Included after costume.hpp.
// The map script (the Script Fixes map.itm with the PSP closet) awards the
// outfits with KaguTest(99022, 0..4), fills the closet flags with
// KaguTest(99993) and equips with KaguTest(20070, costume).
namespace psp_outfits {
constexpr uintptr_t PlayerModelLoad = 0x203180;  // Costume_LoadPlayerModel(player, variant) (0x603180)
constexpr uintptr_t SyncTamperCopies = 0x1f4650; // refreshes the anti-tamper copies (0x5f4650)
constexpr uintptr_t ScriptGlobals = 0xf32c84;    // ch[0] (0x1332c84), 4 bytes each
constexpr int KaguTestAward = 99022, KaguTestSetUnlock = 99992;
constexpr int ClosetFlagFirst = 419;             // ch[419 + costume]: 432..437 for 13..18
constexpr int NewClothesFlag = 440;              // "new clothes in the dresser" text
constexpr int AwardFirstBit = 10, AwardCount = 5;
// Visual `cmp dword [costume],6` (7 bytes) where Popon's scope tool is drawn,
// the two script sites that compare ch[2501] (`cmp eax,6`, then a mov or a
// far je), and Popon's drill energy rules, which follow the equipped costume.
constexpr uintptr_t PoponEnergyChecks[] = {0x1aa859, 0x1aabb3};
const unsigned char ScopeJumpStock[] = {0x83, 0xf8, 0x06, 0x0f, 0x84, 0xd2, 0x00, 0x00, 0x00};

using ModelLoadFn = int(__cdecl *)(int, unsigned);
using SyncFn = void(__cdecl *)();
static ModelLoadFn originalModelLoad;
static costume_look::KaguTestFn originalKaguTest;
static bool installed;
}
extern "C" void costumeScopeEquippedStub();

static int &scriptGlobal(int index) {
  return game<int>(psp_outfits::ScriptGlobals, 4 * uintptr_t(index));
}
static int currentSeason() {
  return reinterpret_cast<int(__cdecl *)()>(gameAddress(costume_look::SeasonalEvent))();
}
// Whether the outfit may be worn: its model exists and it is unlocked (or in
// season; all year with the seasonal option).
static bool outfitWearable(int costume) {
  const gurumin::Outfit *outfit = outfits::find(costume);
  if (!outfit || !outfits::modelPresent("char02b", costume))
    return false;
  int season = currentSeason();
  if (modernSettings.seasonalOutfitsAllYear && outfit->unlock == gurumin::OutfitUnlockChristmas)
    season = costume_look::SeasonalChristmas;
  if (modernSettings.seasonalOutfitsAllYear && outfit->unlock == gurumin::OutfitUnlockNewYear)
    season = costume_look::SeasonalNewYear;
  return gurumin::outfitAvailable(*outfit, game<unsigned short>(costume_look::UnlockBits), season);
}

// A costume above 12 that cannot be worn (locked, out of season, or its files
// are missing) is taken off before the model loads, as the PSP mod does.
static int __cdecl outfitCheckedModelLoad(int player, unsigned variant) {
  using namespace psp_outfits;
  int costume = game<int>(costume_look::CostumeId);
  if (player == 0 && costume >= gurumin::OutfitFirstPsp && !outfitWearable(costume)) {
    log("Outfit %d cannot be worn (locked, out of season or files missing): normal clothes",
        costume);
    game<int>(costume_look::CostumeId) = 0;
    reinterpret_cast<SyncFn>(gameAddress(SyncTamperCopies))();
    game<unsigned char>(costume_look::LoadedVariant) = (unsigned char)~variant;
  }
  return originalModelLoad(player, variant);
}

// KaguTest(99022, n): award PSP outfit 13 + n once; ch[440] says it is new.
// KaguTest(99993): the game fills the closet flags of its costumes; the PSP
// outfits' flags follow (Santa on its dates, or all year with the option).
static int __cdecl outfitKaguTest(int id, int arg) {
  using namespace psp_outfits;
  if (id == KaguTestAward) {
    scriptGlobal(NewClothesFlag) = 0;
    if (arg >= 0 && arg < AwardCount &&
        !((game<unsigned short>(costume_look::UnlockBits) >> (AwardFirstBit + arg)) & 1)) {
      originalKaguTest(KaguTestSetUnlock, AwardFirstBit + arg);
      scriptGlobal(NewClothesFlag) = 1;
    }
    return 0;
  }
  int result = originalKaguTest(id, arg);
  if (id == costume_look::KaguTestCloset) {
    unsigned unlocked = game<unsigned short>(costume_look::UnlockBits);
    int season = currentSeason();
    for (int costume = gurumin::OutfitFirstPsp; costume <= gurumin::OutfitLastPsp; ++costume) {
      const gurumin::Outfit *outfit = outfits::find(costume);
      scriptGlobal(ClosetFlagFirst + costume) =
          outfit && gurumin::outfitAvailable(*outfit, unlocked, season) ? 1 : 0;
    }
    setSeasonalOutfitFlags();
  }
  return result;
}

static bool codeMatches(uintptr_t rva, const unsigned char *bytes, size_t size) {
  return !memcmp(reinterpret_cast<const void *>(gameAddress(rva)), bytes, size);
}
// `cmp dword [costume id],6` with the costume id's absolute address.
static bool poponCheckAt(uintptr_t rva) {
  unsigned char stock[7] = {0x83, 0x3d, 0, 0, 0, 0, 0x06};
  uint32_t address = uint32_t(gameAddress(costume_look::CostumeId));
  memcpy(stock + 2, &address, 4);
  return codeMatches(rva, stock, sizeof(stock));
}
static bool callWithNops(uintptr_t rva, void (*stub)(), size_t size) {
  unsigned char code[16];
  memset(code, 0x90, sizeof(code));
  code[0] = 0xe8;
  int32_t relative = int32_t(reinterpret_cast<uintptr_t>(stub) - (gameAddress(rva) + 5));
  memcpy(code + 1, &relative, 4);
  return patchCode(rva, code, size);
}
// Every Popon check where the PSP mod also lets the Samurai through: the
// tool Parin is drawn with follows the costume shown (so a look works), the
// drill energy rules follow the equipped costume.
static bool installPoponToolChecks() {
  using namespace costume_look;
  using namespace psp_outfits;
  // cmp eax,6; mov eax,[hand item]
  unsigned char handStock[8] = {0x83, 0xf8, 0x06, 0xa1};
  uint32_t handItem = uint32_t(gameAddress(HandItem));
  memcpy(handStock + 4, &handItem, 4);
  bool stock = std::all_of(std::begin(ScopeChecks), std::end(ScopeChecks), poponCheckAt) &&
               std::all_of(std::begin(PoponEnergyChecks), std::end(PoponEnergyChecks),
                           poponCheckAt) &&
               codeMatches(ScopeHandCheck, handStock, sizeof(handStock)) &&
               codeMatches(ScopeJumpCheck, ScopeJumpStock, sizeof(ScopeJumpStock));
  if (!stock) {
    log("PSP outfits: Popon tool checks not stock; skipped");
    return false;
  }
  costumeHandItemAddress = gameAddress(HandItem);
  costumeScopeJumpTarget = gameAddress(ScopeJumpTarget);
  int patched = 0, total = 0;
  auto patch = [&](uintptr_t rva, void (*stub)(), size_t size) {
    ++total;
    patched += callWithNops(rva, stub, size);
  };
  for (uintptr_t rva : ScopeChecks)
    patch(rva, costumeScopeCheckStub, 7);
  for (uintptr_t rva : PoponEnergyChecks)
    patch(rva, costumeScopeEquippedStub, 7);
  patch(ScopeHandCheck, costumeScopeHandStub, sizeof(handStock));
  patch(ScopeJumpCheck, costumeScopeJumpStub, sizeof(ScopeJumpStock));
  log("PSP outfits: Popon tool checks patched=%d/%d", patched, total);
  return patched == total;
}

// Installed at start-up (Direct3DCreate9), before the first script runs and
// the first model loads, when the PSP Outfits mod is not there.
static void installPspOutfits() {
  using namespace psp_outfits;
  if (!supported || outfits::pspOutfitsDll || installed)
    return;
  installed = true;
  costume_look::nativePspOutfits = true;
  auto model = installHook(PlayerModelLoad, reinterpret_cast<void *>(outfitCheckedModelLoad),
                           reinterpret_cast<void **>(&originalModelLoad));
  auto kagu = installHook(costume_look::KaguTest, reinterpret_cast<void *>(outfitKaguTest),
                          reinterpret_cast<void **>(&originalKaguTest));
  bool tool = installPoponToolChecks();
  bool resource = installSamuraiLookResource();
  installSamuraiLookName();
  costume_look::nativePoponTool = tool && resource;
  log("PSP outfits without the PSP Outfits mod: model check=%d closet=%d Popon tool=%d", model,
      kagu, costume_look::nativePoponTool);
}

extern "C" int __cdecl costumeScopeEquipped() {
  return outfits::holdsPoponTool(game<int>(costume_look::CostumeId));
}
// Sets the flags like `cmp [costume],6`: ZF when the equipped costume holds
// Popon's tool.
asm(R"(
.text
.globl _costumeScopeEquippedStub
_costumeScopeEquippedStub:
  push %eax
  push %ecx
  push %edx
  call _costumeScopeEquipped
  cmp $1, %eax
  pop %edx
  pop %ecx
  pop %eax
  ret
)");
