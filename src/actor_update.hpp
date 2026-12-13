#pragma once
// The actor update (AnimModel::UpdateFrame, RVA 0x33fbd0, thiscall, 5
// arguments) moves a model, runs its collisions and builds its matrix. MinHook
// allows one hook per function, so VR first person (before the update) and the
// mutators (after it) share this one.
namespace actor_update {
constexpr uintptr_t UpdateRva = 0x33fbd0;
using UpdateFn = uintptr_t(__thiscall *)(char *, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                         uintptr_t);
static UpdateFn nativeUpdate;
static void (*beforeUpdate)(char *actor);
static void (*afterUpdate)(char *actor);

static uintptr_t __fastcall updateHook(char *actor, void *, uintptr_t a, uintptr_t b, uintptr_t c,
                                       uintptr_t d, uintptr_t e) {
  if (beforeUpdate)
    beforeUpdate(actor);
  uintptr_t result = nativeUpdate(actor, a, b, c, d, e);
  if (afterUpdate)
    afterUpdate(actor);
  return result;
}

static bool install() {
  static bool tried;
  static MH_STATUS status = MH_UNKNOWN;
  if (!tried) {
    tried = true;
    auto target = reinterpret_cast<void *>(gameAddress(UpdateRva));
    status = MH_CreateHook(target, reinterpret_cast<void *>(updateHook),
                           reinterpret_cast<void **>(&nativeUpdate));
    if (status == MH_OK)
      status = MH_EnableHook(target);
    log("Actor update hook status=%d", status);
  }
  return status == MH_OK;
}
} // namespace actor_update
