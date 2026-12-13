// Giga (Rocky) in the developer room (map 6) can be talked to. The game offers
// a talk when a point 40 units ahead of Parin is within 100 units of the
// character's centre; Giga's body keeps Parin farther away than that. Each
// frame the field picks what Parin faces (talk target 0x00a1d914: slot + 10000
// for a character, 100 + slot for a map talk point), then the HUD (0x5d55a0)
// draws the bubble and button from it, and the next frame's talk key starts
// the character's talk events. Before the HUD runs, this picks Giga when Parin
// stands close to him and nothing else is picked (or the Script Fix's
// stand-in talk point for Giga is picked, which reaches farther), so the game
// shows "Talk" and runs his normal talk event.
namespace giga_talk {
constexpr uintptr_t HudRva = 0x1d55a0;           // field HUD: bubble and action button (0x5d55a0)
constexpr uintptr_t TalkTarget = 0x61d914;       // 0xa1d914
constexpr uintptr_t CurrentMap = 0xf32c78;       // 0x1332c78
constexpr uintptr_t Actors = 0x1087ff0;          // actor[0] = Parin (0x1487ff0)
constexpr uintptr_t ActorStride = 0x249c;
constexpr uintptr_t ActorRoot = 0x22ec;          // node tree, 0 = empty slot
constexpr uintptr_t ActorPosition = 0x2358;      // world translation x, y, z
constexpr int ActorCount = 0x7b;
constexpr uintptr_t TalkPoints = 0x11b9688;      // map talk point slots (0x15b9688), 0xfc apart
constexpr uintptr_t TalkPointStride = 0xfc;
constexpr int TalkPointCount = 0x40;
constexpr int CharacterTarget = 10000, TalkPointTarget = 100;
constexpr int DeveloperRoom = 6;
constexpr float GigaX = -250.0f, GigaY = -700.0f; // his spawn row in map.itm
constexpr float TalkReach = 260.0f;               // from his centre, on the floor plane
constexpr int GigaTalkEvent = 20062;

using HudFn = int(__cdecl *)();
static HudFn drawHud;

static char *actor(int slot) {
  return reinterpret_cast<char *>(gameAddress(Actors) + slot * ActorStride);
}
static const float *actorPosition(int slot) {
  return reinterpret_cast<const float *>(actor(slot) + ActorPosition);
}
static bool actorPresent(int slot) {
  return *reinterpret_cast<void **>(actor(slot) + ActorRoot) != nullptr;
}
static bool closeTo(float value, float expected) {
  return value > expected - 2.0f && value < expected + 2.0f;
}
static int findGiga() {
  for (int slot = 1; slot < ActorCount; slot++) {
    const float *at = actorPosition(slot);
    if (actorPresent(slot) && closeTo(at[0], GigaX) && closeTo(at[1], GigaY))
      return slot;
  }
  return -1;
}
static bool isGigaTalkPoint(int target) {
  int slot = target - TalkPointTarget;
  if (slot < 0 || slot >= TalkPointCount)
    return false;
  int event = game<int>(TalkPoints, slot * TalkPointStride);
  return event == GigaTalkEvent;
}
static bool parinNear(int giga) {
  const float *parin = actorPosition(0);
  const float *at = actorPosition(giga);
  float dx = parin[0] - at[0], dy = parin[1] - at[1];
  return dx * dx + dy * dy < TalkReach * TalkReach;
}
static int __cdecl drawHudHook() {
  int &target = game<int>(TalkTarget);
  if (game<int>(CurrentMap) == DeveloperRoom && (target == 0 || isGigaTalkPoint(target)) && actorPresent(0)) {
    int giga = findGiga();
    if (giga > 0 && (isGigaTalkPoint(target) || parinNear(giga))) {
      static bool logged;
      if (!logged) {
        logged = true;
        log("Giga talk: actor slot %d picked in the developer room", giga);
      }
      target = giga + CharacterTarget;
    }
  }
  return drawHud();
}
static void install() {
  static bool installed;
  if (installed || !supported)
    return;
  auto target = reinterpret_cast<void *>(gameAddress(HudRva));
  installed = MH_CreateHook(target, reinterpret_cast<void *>(drawHudHook),
                            reinterpret_cast<void **>(&drawHud)) == MH_OK &&
              MH_EnableHook(target) == MH_OK;
  log("Giga talk in the developer room: %s", installed ? "on" : "hook failed");
}
} // namespace giga_talk
