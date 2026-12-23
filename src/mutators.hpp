// Mutators (ParinSize, Gravity, OneHitKills, DamageTaken). The hooks go in the
// first time any mutator is on and then follow the settings live (F9 menu).
// - Size: the rotation rows of Parin's world matrix (+0x2328) are scaled when
//   her update rebuilds them; her position and collisions stay.
// - Gravity: after her update (actor_update.hpp) part of the frame's gravity is
//   given back to her rising (+0x236c) and falling (+0x237c) speeds.
// - One-hit kills: the hit callback's enemy health store (0x5c5f62) writes 0
//   instead of health - damage.
// - Damage taken: the final damage inside Player_TakeDamage, after the game's
//   own rules (the Swimsuit takes 1, a guard item two thirds), just before it
//   is shown and taken from her health; where the code differs, the argument.
#include "actor_update.hpp"
#include "mutator_rules.hpp"

namespace mutators {
constexpr uintptr_t PlayerActorRva = 0x1087ff0;      // g_characterModels[0]
constexpr uintptr_t SetRotationRva = 0x37a1a0;       // Matrix4::SetRotationZ, thiscall
constexpr uintptr_t TakeDamageRva = 0x1c9c50;        // Player_TakeDamage(int), cdecl
constexpr uintptr_t PlayerHealthRva = 0xb381e4;      // g_charRecords[0].stats[0]
constexpr uintptr_t EnemyHealthSubtractRva = 0x1c5f6a; // sub edx,esi before the store
constexpr size_t WorldMatrix = 0x2328, RisingSpeed = 0x236c, FallingSpeed = 0x237c,
                 Grounded = 0x238c;
constexpr unsigned char SubtractDamage[2] = {0x2b, 0xd6}, ZeroHealth[2] = {0x31, 0xd2};

using SetRotationFn = void(__thiscall *)(float *, float);
using TakeDamageFn = int(__cdecl *)(int);
static SetRotationFn nativeSetRotation;
static TakeDamageFn nativeTakeDamage;
static bool hooksTried, sizeHooked, damageHooked, updateHooked, killPatchUsable;
static bool killPatchApplied;

static char *playerActor() { return reinterpret_cast<char *>(gameAddress(PlayerActorRva)); }
static bool anyOn(const gurumin::ModernSettings &s) {
  return s.parinSize != gurumin::ParinSizeNormal || s.gravity != gurumin::GravityNormal ||
         s.oneHitKills || s.damageTaken != gurumin::DamageTakenNormal;
}

// Matrix4::SetRotationZ (thiscall, angle), called only by the actor update,
// rebuilds the rotation rows of a model's matrix before its bones are placed.
// Parin's rows are scaled right after, so her bones follow.
static void __fastcall setRotationHook(float *matrix, void *, float angle) {
  nativeSetRotation(matrix, angle);
  float scale = gurumin::parinSizeScale(modernSettings.parinSize);
  if (scale == 1.f || matrix != reinterpret_cast<float *>(playerActor() + WorldMatrix))
    return;
  for (int i = 0; i < 12; ++i) // rows 0-2; row 3 is her position
    matrix[i] *= scale;
}

static void giveBackGravity(char *actor) {
  float scale = gurumin::gravityScale(modernSettings.gravity);
  if (scale == 1.f || *reinterpret_cast<int *>(actor + Grounded) == 1)
    return;
  float &rising = *reinterpret_cast<float *>(actor + RisingSpeed);
  float &falling = *reinterpret_cast<float *>(actor + FallingSpeed);
  static int logged;
  if (diagnostics && logged < 60 && (rising > 0 || falling > gurumin::GroundReachAtRest)) {
    ++logged;
    log("Mutators: airborne rising=%.2f falling=%.2f height=%.1f", rising, falling,
        *reinterpret_cast<float *>(actor + WorldMatrix + 0x38));
  }
  rising = gurumin::risingSpeedWithGravity(rising, scale);
  falling = gurumin::fallingSpeedWithGravity(falling, scale);
}

static void afterActorUpdate(char *actor) {
  if (actor != playerActor())
    return;
  giveBackGravity(actor);
}

// Play statistics (collection.hpp) hear about each hit: health before and after.
static void (*damageListener)(int healthBefore, int healthAfter);

// Where every path of Player_TakeDamage meets with the damage in esi
// (0x5c9d90: push 2; push esi; push 0; call), as an offset so it also holds for
// GOG, whose copy of the function is checked before it is hooked.
constexpr size_t FinalDamageOffset = 0x140;
constexpr unsigned char FinalDamageCode[] = {0x6a, 0x02, 0x56, 0x6a, 0x00, 0xe8};
static bool finalDamageHooked;
extern "C" {
void *guruminFinalDamageNext __asm__("guruminFinalDamageNext");
int __cdecl guruminFinalDamage(int damage) __asm__("guruminFinalDamage");
__attribute__((used)) int __cdecl guruminFinalDamage(int damage) {
  return gurumin::damageTaken(damage, modernSettings.damageTaken, game<int>(PlayerHealthRva));
}
}
// The code after the join calls a function at once, so only esi is in use.
__attribute__((naked)) static void finalDamageStub() {
  __asm__("pushl %esi\n\t"
          "call guruminFinalDamage\n\t"
          "addl $4, %esp\n\t"
          "movl %eax, %esi\n\t"
          "jmp *guruminFinalDamageNext");
}
static bool hookFinalDamage() {
  auto target = reinterpret_cast<unsigned char *>(gameAddress(TakeDamageRva)) + FinalDamageOffset;
  return !memcmp(target, FinalDamageCode, sizeof(FinalDamageCode)) &&
         MH_CreateHook(target, reinterpret_cast<void *>(finalDamageStub), &guruminFinalDamageNext) ==
             MH_OK &&
         MH_EnableHook(target) == MH_OK;
}

static int __cdecl takeDamageHook(int damage) {
  int healthBefore = game<int>(PlayerHealthRva);
  int result = nativeTakeDamage(
      finalDamageHooked ? damage
                        : gurumin::damageTaken(damage, modernSettings.damageTaken, healthBefore));
  if (damageListener)
    damageListener(healthBefore, game<int>(PlayerHealthRva));
  return result;
}

static bool writeCode(uintptr_t rva, const unsigned char (&bytes)[2]) {
  auto target = reinterpret_cast<void *>(gameAddress(rva));
  DWORD old;
  if (!VirtualProtect(target, sizeof(bytes), PAGE_EXECUTE_READWRITE, &old))
    return false;
  memcpy(target, bytes, sizeof(bytes));
  DWORD unused;
  VirtualProtect(target, sizeof(bytes), old, &unused);
  FlushInstructionCache(GetCurrentProcess(), target, sizeof(bytes));
  return true;
}

static bool hookFunction(uintptr_t rva, void *hook, void **native) {
  auto target = reinterpret_cast<void *>(gameAddress(rva));
  return MH_CreateHook(target, hook, native) == MH_OK && MH_EnableHook(target) == MH_OK;
}

// Shared with the play statistics, which can need it with every mutator off.
static bool installDamageHook() {
  static bool tried;
  if (!tried) {
    tried = true;
    damageHooked = hookFunction(TakeDamageRva, reinterpret_cast<void *>(takeDamageHook),
                                reinterpret_cast<void **>(&nativeTakeDamage));
    finalDamageHooked = damageHooked && hookFinalDamage();
  }
  return damageHooked;
}

static void install() {
  hooksTried = true;
  sizeHooked = hookFunction(SetRotationRva, reinterpret_cast<void *>(setRotationHook),
                            reinterpret_cast<void **>(&nativeSetRotation));
  installDamageHook();
  actor_update::afterUpdate = afterActorUpdate;
  updateHooked = actor_update::install();
  // Only patch the expected instruction (both builds have it; anything else
  // means another program changed it).
  killPatchUsable = !memcmp(reinterpret_cast<const void *>(gameAddress(EnemyHealthSubtractRva)),
                            SubtractDamage, sizeof(SubtractDamage));
  log("Mutators: size hook=%d gravity hook=%d damage hook=%d (final=%d) one-hit patch site=%d", sizeHooked,
      updateHooked, damageHooked, finalDamageHooked, killPatchUsable);
}

// Every frame, from Present.
static void frame() {
  if (!supported)
    return;
  if (!hooksTried) {
    if (!anyOn(modernSettings))
      return;
    install();
  }
  bool wantKillPatch = killPatchUsable && modernSettings.oneHitKills;
  if (wantKillPatch != killPatchApplied &&
      writeCode(EnemyHealthSubtractRva, wantKillPatch ? ZeroHealth : SubtractDamage)) {
    killPatchApplied = wantKillPatch;
    log("Mutators: one-hit kills %s", killPatchApplied ? "on" : "off");
  }
}
} // namespace mutators
