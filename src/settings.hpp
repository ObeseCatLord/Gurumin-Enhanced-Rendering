#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>
#include "speedrun_rules.hpp"
#include "mutator_rules.hpp"
#include "ghost_rules.hpp"
#include "collection_rules.hpp"
#include "randomizer_rules.hpp"
#include "outfit_colour_rules.hpp"
#include "rank_meter_rules.hpp"

namespace gurumin {
struct Resolution {
  int width, height;
  bool operator==(const Resolution &other) const {
    return width == other.width && height == other.height;
  }
};
inline bool validResolution(Resolution r) {
  return r.width >= 640 && r.width <= 7680 && r.height >= 480 &&
         r.height <= 4320;
}
inline void addResolution(std::vector<Resolution> &list, Resolution r) {
  if (validResolution(r) &&
      std::find(list.begin(), list.end(), r) == list.end())
    list.push_back(r);
}
inline std::vector<Resolution> resolutionChoices(Resolution desktop,
                                                 Resolution current) {
  std::vector<Resolution> result;
  for (Resolution r : {Resolution{800, 600},
                       {1024, 600},
                       {1280, 720},
                       {1280, 960},
                       {1680, 1050},
                       {1920, 1080},
                       {1920, 1200},
                       {2560, 1080},
                       {2560, 1440},
                       {2560, 1600},
                       {3440, 1440},
                       {3840, 1600},
                       {3840, 2160},
                       {5120, 1440},
                       {5120, 2160}})
    addResolution(result, r);
  addResolution(result, desktop);
  addResolution(result, current);
  return result;
}
struct ModernSettings {
  Resolution resolution{0, 0}; // Absent keys preserve native/installed choice.
  int frameCap = 0; // 0: native VSync; -1: uncapped; 30..1000: numeric.
  bool freeCamera = false, cameraOutOfTownOnly = true;
  bool invertX = true, invertY = false;
  int cameraYawSpeed = 120, cameraPitchSpeed = 90, cameraDeadzone = 8689;
  // Free camera distance in percent of the authored distance, set in game.
  int cameraDistance = 100;
  bool cameraStickZoom = false; // Right stick up/down zooms instead of tilting.
  // Mouse wheel zoom: 0 never, 1 when the game's own wheel rotation is off
  // (Ctrl+wheel always), 2 always.
  int cameraWheelZoom = 1;
  int cameraZoomInKey = 0x21, cameraZoomOutKey = 0x22; // PageUp / PageDown.
  int shadowResolution = 256;
  // Shadow edges: 0 as drawn (sharp), 1 soft, 2 softer.
  int shadowSoftness = 0;
  int antiAliasing = 0; // Native, FXAA Low, FXAA High.
  // Supersampling: the game renders at this percent of the window size and
  // is scaled down to it (100 off, 150, 200). Windowed and borderless only.
  int renderScale = 100;
  bool uiFiltering = true, worldFiltering = true;
  bool vrEnabled = false;
  int vrScale = 0; // 0 life size, 1 diorama, 2 first person (Parin's eyes).
  // First person: the right stick turns in 30 degree steps (or smoothly).
  bool vrSnapTurn = true;
  // First person: the map and money ride on a palm: 0 off, 1 left, 2 right.
  int vrPalmHud = 1;
  // First person smooth turning, degrees per second.
  int vrTurnSpeed = 120;
  // Costume look (transmog): the costume model Parin wears; -1 = the equipped
  // costume. Stats and effects always follow the equipped costume.
  int costumeLook = -1;
  // Voices of the PSP outfits (13..18): 0 the PSP Outfits mod's pspv files,
  // 1 the English PSP lines that ship with the Steam game (vse23..vse32).
  int pspOutfitVoices = 0;
  // The Kimono (Jan 1-3) and the PSP Santa outfit (Dec 24-25) in the closet
  // all year.
  bool seasonalOutfitsAllYear = false;
  // Dialogue, menu and subtitle text drawn with a TrueType font at output
  // resolution instead of the game's 17-pixel bitmap font.
  bool sharpText = false, sharpTextBold = false;
  char sharpTextFont[32] = "MS PGothic";
  // Sharp text letter size in percent of the bitmap font's cell, and a dark
  // edge behind the letters (SharpTextPlain, SharpTextOutline, SharpTextShadow).
  int sharpTextSize = 100;
  int sharpTextEdge = 0;
  // HD texture packs (textures\<pack>\*.png): 0 off, 1 on, 2 on and export the
  // game's textures to textures\_export\.
  int textures = 1;
  char texturePacks[128] = "*"; // pack folders by priority; * = all, alphabetical
  // Replacement files: files in these folders (next to the game, or full
  // paths; the first listed wins) are opened instead of the game's files of
  // the same name. 0 off, 1 on, 2 on and log every file the game opens.
  int modFiles = 1;
  char modFolders[128] = "mod";
  // Mod manager: sub-folders of the mod folders, first wins / switched off
  // ('|'-separated names, mod_file_rules.hpp). Unlisted mods follow alphabetically.
  char modOrder[8192] = "", modsOff[8192] = "";
  // Language packs in languages\<name>\ (mod_file_rules.hpp); "English" is the
  // game's own text and voices.
  char textLanguage[32] = "English", voiceLanguage[32] = "English";
  // Speedrun timer (speedrun_rules.hpp): off, on screen, or hidden (LiveSplit
  // only); splits at stage clear points or at every area change.
  int speedrunTimer = SpeedrunTimerOff, speedrunSplits = SpeedrunSplitsClears;
  int ghostParin = GhostOff;
  char ghostFile[64] = ""; // another player's ghost in speedrun\\ghosts; empty: your own runs
  // Collection tracker panel (collection_rules.hpp) and play statistics in stats\\.
  int collectionTracker = CollectionOff, playStatistics = 0;
  // Seeded randomizer (randomizer_rules.hpp); seed 0 = the day's seed.
  int randomizer = RandomizerOff, randomizerSeed = 0;
  // Outfit colours (outfit_colour_rules.hpp): a preset, or 10 = the custom values.
  int outfitColours = OutfitColoursOriginal, outfitHue = 0, outfitSaturation = 100, outfitBrightness = 100;
  // Live rank meter in dungeon time runs (rank_meter_rules.hpp).
  int rankMeter = RankMeterOff;
  // Mutators (mutator_rules.hpp); oneHitKills is 0 or 1.
  int parinSize = ParinSizeNormal, gravity = GravityNormal, oneHitKills = 0,
      damageTaken = DamageTakenNormal;
};
// Costume ids as the game numbers them (script global 2501). 13..18 are the
// PSP outfits, present when their files are installed; 19..63 are custom
// outfits from outfit.ini files (outfit_rules.hpp).
constexpr int CostumeLookEquipped = -1, CostumePopon = 6, CostumeSamurai = 14,
              CostumeLast = 18, CostumeMax = 63;
struct CostumeName { int id; const char *name; };
// PSP outfit voices: the PSP files as installed (or, without them, a voice
// folder), the game's English files, or one language's voice folder.
constexpr int PspOutfitVoicesMod = 0, PspOutfitVoicesGame = 1, PspOutfitVoicesEnglishFolder = 2,
              PspOutfitVoicesJapaneseFolder = 3;
inline bool validPspOutfitVoices(int v) {
  return v >= PspOutfitVoicesMod && v <= PspOutfitVoicesJapaneseFolder;
}
constexpr CostumeName CostumeNames[] = {
    {0, "Normal Clothes"}, {1, "Monkey Suit"}, {2, "Pajamas"},
    {3, "Chinese Dress"}, {4, "Gothic Lolita Maid"}, {5, "School Uniform"},
    {7, "Kimono"}, {8, "Nurse Outfit"}, {9, "Work Uniform"},
    {10, "Workout Gear"}, {11, "Leopard Suit"}, {12, "Swimsuit"},
    {13, "Vampire Outfit"}, {14, "Samurai Outfit"}, {15, "Princess Dress"}, {16, "Armor"},
    {17, "Witch Outfit"}, {18, "Santa Outfit"}};
// Popon (6) carries extra scope nodes that code for the equipped costume looks
// up by id; the PSP Outfits mod sends the Samurai outfit (14) down the same
// path (its sword). An equipped Popon or Samurai is never replaced; the
// Samurai can be a look (the mod sends the visual scope checks to the look).
inline const char *costumeDisplayName(int costume) {
  if (costume == CostumePopon)
    return "Popon";
  for (const CostumeName &c : CostumeNames)
    if (c.id == costume)
      return c.name;
  return "?";
}
inline bool costumeStructural(int costume) {
  return costume == CostumePopon || costume == CostumeSamurai;
}
inline bool validCostumeLook(int look) {
  return look == CostumeLookEquipped ||
         (look >= 0 && look <= CostumeMax && look != CostumePopon);
}
// The unlock bits of a costume: Costume_LoadPlayerModel's table for 1..12 and
// the PSP Outfits mod's bits 10..14 for 13..17 (0 = no bit: costume 0 and the
// seasonal kimono 7 and Santa outfit 18, which are offered as looks all year).
inline unsigned costumeUnlockBit(int costume) {
  static const unsigned bits[] = {0, 0x1, 0x2, 0x4, 0x8, 0x10, 0x17, 0,
                                  0x40, 0x80, 0x20, 0x100, 0x200};
  if (costume >= 13 && costume <= 17)
    return 1u << (costume - 3);
  return costume >= 0 && costume <= 12 ? bits[costume] : 0;
}
// Whether the last unlock word the game reported (-1 = none yet) lacks the
// costume's unlock bits.
inline bool costumeKnownLocked(int costume, long long knownUnlocks) {
  unsigned bit = costumeUnlockBit(costume);
  return knownUnlocks >= 0 && (unsigned(knownUnlocks) & bit) != bit;
}
// The title screen's maps. The game's unpacker crashes on the PSP Samurai
// model there (it loads in play), so the Samurai look waits for a save.
inline bool titleMap(int map) { return map == 0 || map == 1; }
// The file name format the game uses for a costume model (<base>...).
inline const char *costumeModelFormat(int costume) {
  return costume == 11 ? "%sa1.it3" : costume == 12 ? "%sa2.it3" : "%s%d.it3";
}
// The costume whose model is loaded: the look when it applies, else the
// equipped costume. `unlocked` is the game's unlock word, `fileExists`
// whether the look's model exists.
inline int costumeModel(int equipped, int look, unsigned unlocked, bool fileExists) {
  if (look == CostumeLookEquipped || !validCostumeLook(look) || look == equipped ||
      equipped < 0 || equipped > CostumeMax || costumeStructural(equipped) ||
      !fileExists)
    return equipped;
  unsigned bit = costumeUnlockBit(look);
  if ((unlocked & bit) != bit)
    return equipped;
  return look;
}
// The player's voice variant (the byte Costume_LoadPlayerModel and
// Char_WearHelmet set). The PC game: Popon 6, costumes 1..5 with their
// helmet 1..5. The PSP game adds 7..18 (PSP Char_WearHelmet, BOOT.BIN
// 0x49a1c): Nurse, Swimsuit and Santa always, the others with their helmet.
// For those the mod uses variant 1 and remaps its voices (ids 151..165) to the
// costume's PSP voices; `costumeVoices` says those are loaded.
constexpr int CostumeVoiceFirst = 151, CostumeVoiceCount = 15;
inline int costumeVoiceHelmet(int costume) {
  static const int helmets[] = {0x2f, -1, 0x2b, 0x2c, 0x30, -1,
                                0x15, 0x2e, 0x3e, 0x2a, 0x2d, -1};
  return costume >= 7 && costume <= CostumeLast ? helmets[costume - 7] : 0;
}
inline int costumeVoiceVariant(int costume, int helmet, bool costumeVoices) {
  struct Pair { int costume, helmet, variant; };
  static const Pair pairs[] = {{1, 0x38, 1}, {5, 0x28, 2}, {2, 0x39, 3},
                               {4, 0x25, 4}, {3, 0x3d, 5}};
  if (costume == CostumePopon)
    return 6;
  for (const Pair &pair : pairs)
    if (costume == pair.costume)
      return helmet == pair.helmet ? pair.variant : 0;
  if (!costumeVoices || costume < 7 || costume > CostumeLast)
    return 0;
  int needed = costumeVoiceHelmet(costume);
  return needed < 0 || (helmet > 0 && helmet == needed) ? 1 : 0;
}
// The costume whose helmet rules apply (Popon, Nurse, Leopard and Swimsuit
// refuse helmets; the PSP Santa outfit too, read as Swimsuit). Leopard takes
// its Headdress (0x30), which its PSP voices need; 0 means no refusal.
constexpr int HelmetHeaddress = 0x30;
inline int helmetRuleCostume(int costume, int helmet) {
  if (costume == 11 && helmet == HelmetHeaddress)
    return 0;
  return costume == 18 ? 12 : costume;
}
constexpr int VrScaleLife = 0, VrScaleDiorama = 1, VrScaleFirstPerson = 2;
inline bool validVrScale(int scale) { return scale >= VrScaleLife && scale <= VrScaleFirstPerson; }
constexpr int VrPalmOff = 0, VrPalmLeft = 1, VrPalmRight = 2;
inline bool validVrPalmHud(int hand) { return hand >= VrPalmOff && hand <= VrPalmRight; }
constexpr int VrTurnSpeeds[] = {45, 90, 120, 180, 270};
inline bool validVrTurnSpeed(int speed) {
  for (int choice : VrTurnSpeeds)
    if (speed == choice)
      return true;
  return false;
}
// The launcher's Reset: the launcher's own choices go back to their defaults.
// What it does not show (INI keys such as the camera speeds, the mod order)
// stays, and VR returns to this device's default.
inline ModernSettings resetLauncherSettings(const ModernSettings &current, bool steamFrame) {
  ModernSettings reset;
  reset.cameraYawSpeed = current.cameraYawSpeed;
  reset.cameraPitchSpeed = current.cameraPitchSpeed;
  reset.cameraDeadzone = current.cameraDeadzone;
  reset.cameraDistance = current.cameraDistance;
  reset.cameraStickZoom = current.cameraStickZoom;
  reset.cameraWheelZoom = current.cameraWheelZoom;
  reset.cameraZoomInKey = current.cameraZoomInKey;
  reset.cameraZoomOutKey = current.cameraZoomOutKey;
  reset.sharpTextBold = current.sharpTextBold;
  auto keep = [](auto &to, const auto &from) { std::copy(std::begin(from), std::end(from), to); };
  keep(reset.texturePacks, current.texturePacks);
  keep(reset.modFolders, current.modFolders);
  keep(reset.modOrder, current.modOrder);
  keep(reset.modsOff, current.modsOff);
  reset.vrEnabled = steamFrame;
  return reset;
}
// Whether a whole command-line token (quote-aware, case-insensitive) is one
// of `words` (a null-terminated list of lowercase spellings).
inline bool commandLineHasFlag(const char *line, const char *const *words) {
  if (!line)
    return false;
  bool quoted = false;
  const char *token = nullptr;
  for (const char *p = line;; ++p) {
    char c = *p;
    bool separator = c == 0 || ((c == ' ' || c == '\t') && !quoted);
    if (c == '"')
      quoted = !quoted;
    if (separator) {
      if (token) {
        std::size_t length = std::size_t(p - token);
        auto lower = [](char x) { return x >= 'A' && x <= 'Z' ? char(x - 'A' + 'a') : x; };
        auto is = [&](const char *word) {
          std::size_t n = 0;
          while (word[n]) ++n;
          if (n != length) return false;
          for (std::size_t i = 0; i < n; ++i)
            if (lower(token[i]) != word[i]) return false;
          return true;
        };
        for (const char *const *w = words; *w; ++w)
          if (is(*w))
            return true;
        token = nullptr;
      }
      if (!c)
        return false;
    } else if (!token)
      token = p;
  }
}
// "-vr" on the command line enables VR for one launch without saving it.
inline bool commandLineRequestsVr(const char *line) {
  static const char *const words[] = {"-vr", "--vr", "/vr", nullptr};
  return commandLineHasFlag(line, words);
}
// "-novr" / "-flat" plays flat for one launch, even where VR is the default.
inline bool commandLineRequestsFlat(const char *line) {
  static const char *const words[] = {"-novr", "--novr", "/novr", "-flat", "--flat", nullptr};
  return commandLineHasFlag(line, words);
}
inline bool vrRequested(bool enabled, const char *line) {
  return !commandLineRequestsFlat(line) && (enabled || commandLineRequestsVr(line));
}
// VR default: an explicit saved choice wins (saved 0/1; -1 when absent);
// otherwise VR is on only on a Steam Frame.
inline bool vrEnabledByDefault(int saved, bool steamFrame) {
  return saved < 0 ? steamFrame : saved != 0;
}
// Room/shop identity remains useful for indoor collision, independently of
// the town-only freecam exclusion. Native camera mode is not an indoor flag.
inline bool cameraInterior(int scene, const char *asset, std::size_t capacity) {
  if (scene < 2 || scene > 5 || !asset) return false;
  std::size_t length=0;
  while(length<capacity && asset[length]) ++length;
  if(length==capacity || (length!=6 && length!=10)) return false;
  auto lower=[](char c) { return c>='A' && c<='Z' ? char(c-'A'+'a') : c; };
  const char *stems[]={"mp_020","mp_030","mp_040","mp_050"};
  for(std::size_t i=0;i<6;++i)
    if(lower(asset[i])!=stems[scene-2][i]) return false;
  if(length==10) {
    const char *extension=".it3";
    for(std::size_t i=0;i<4;++i)
      if(lower(asset[6+i])!=extension[i]) return false;
  }
  return true;
}
// The decoded town record is scene 0x0c, not every outdoor/fixed camera.
inline bool cameraTown(int scene, const char *asset, std::size_t capacity) {
  if(scene!=12 || !asset) return false;
  std::size_t length=0;
  while(length<capacity && asset[length]) ++length;
  if(length==capacity || (length!=6 && length!=10)) return false;
  const char *name="mp_0c0.it3";
  for(std::size_t i=0;i<length;++i) {
    char c=asset[i];
    if(c>='A' && c<='Z') c=char(c-'A'+'a');
    if(c!=name[i]) return false;
  }
  return true;
}
inline bool validShadowResolution(int edge) {
  return edge == 256 || edge == 512 || edge == 1024 || edge == 2048;
}
constexpr int SharpTextSizes[] = {90, 100, 110, 120};
inline bool validSharpTextSize(int percent) {
  for (int size : SharpTextSizes)
    if (size == percent)
      return true;
  return false;
}
inline bool useDesktopSupersampling(int percent, bool vrSession) {
  return !vrSession && percent > 100;
}
inline bool validRenderScale(int percent) {
  return percent == 100 || percent == 150 || percent == 200;
}
inline bool validAntiAliasing(int quality) {
  return quality >= 0 && quality <= 2;
}
inline bool validFrameCap(int cap) {
  return cap == -1 || cap == 0 || (cap >= 30 && cap <= 1000);
}

// An absolute presentation schedule. A slow frame never causes catch-up bursts.
struct FramePacer {
  double deadline = 0;
  int activeCap = 0;
  void reset() {
    deadline = 0;
    activeCap = 0;
  }
  double next(double now, int cap) {
    if (cap <= 0 || !std::isfinite(now)) {
      reset();
      return now;
    }
    double interval = 1. / cap;
    if (activeCap != cap || deadline == 0 || now < deadline - interval)
      deadline = now;
    activeCap = cap;
    deadline += interval;
    if (deadline < now)
      // Rendering already missed the cap's budget: don't impose another full
      // interval on a GPU-bound frame. Rebase here; the next frame gets one
      // interval, so no catch-up burst occurs.
      deadline = now;
    return deadline;
  }
};
struct Stick {
  float x = 0, y = 0;
};
inline Stick radialStick(int x, int y, int deadzone) {
  float fx = std::clamp(x / 32767.f, -1.f, 1.f);
  float fy = std::clamp(y / 32767.f, -1.f, 1.f);
  float length = std::sqrt(fx * fx + fy * fy);
  float dz = std::clamp(deadzone / 32767.f, 0.f, .9f);
  if (length <= dz)
    return {};
  float gain = (std::min(length, 1.f) - dz) / ((1.f - dz) * length);
  return {fx * gain, fy * gain};
}
// Native movement converter uses X/Y as the ground plane. The visible
// horizontal forward vector defines direction, independent of camera pitch.
inline bool cameraRelativeMovement(const float *eye, const float *target,
                                   float x, float y, float &outX, float &outY) {
  if(!eye || !target || !std::isfinite(x) || !std::isfinite(y)) return false;
  for(int i=0;i<3;++i)
    if(!std::isfinite(eye[i]) || !std::isfinite(target[i])) return false;
  double fx=double(target[0])-eye[0], fy=double(target[1])-eye[1];
  double length=std::hypot(fx,fy);
  if(length<.001) return false;
  fx/=length; fy/=length;
  float nx=float(fy*x+fx*y), ny=float(-fx*x+fy*y);
  if(!std::isfinite(nx) || !std::isfinite(ny)) return false;
  outX=nx; outY=ny;
  return true;
}
// Native yaw rotates X/Y, with Z untouched. Keep the target and radius intact.
inline bool orbitYaw(float *eye, const float *target, float radians) {
  for (int i = 0; i < 3; ++i)
    if (!std::isfinite(eye[i]) || !std::isfinite(target[i]))
      return false;
  if (!std::isfinite(radians))
    return false;
  float x = eye[0] - target[0], y = eye[1] - target[1];
  float c = std::cos(radians), s = std::sin(radians);
  eye[0] = target[0] + x * c - y * s;
  eye[1] = target[1] + x * s + y * c;
  return true;
}
// Orbit the returned authored anchor, without feeding user offsets back into
// native camera tracking/carry state. Zero offsets retain the native bits.
inline bool orbitFromAnchor(float *eye, const float *target, float yaw,
                            float pitch, float *acceptedPitch = nullptr) {
  if(!eye || !target || !std::isfinite(yaw) || !std::isfinite(pitch)) return false;
  for(int i=0;i<4;++i)
    if(!std::isfinite(eye[i]) || !std::isfinite(target[i])) return false;
  if(yaw==0 && pitch==0) { if(acceptedPitch) *acceptedPitch=0; return true; }
  double dx=double(eye[0])-target[0], dy=double(eye[1])-target[1];
  double dz=double(eye[2])-target[2];
  double horizontal=std::hypot(dx,dy), radius=std::hypot(horizontal,dz);
  if(radius<.001 || horizontal<.001) return false;
  double baseElevation=std::atan2(dz,horizontal);
  constexpr double limit=1.3962634015954636; // 80 degrees.
  double elevation=std::clamp(baseElevation+pitch,-limit,limit);
  double azimuth=std::atan2(dy,dx)+yaw;
  double groundRadius=radius*std::cos(elevation);
  float next[3]={float(target[0]+groundRadius*std::cos(azimuth)),
      float(target[1]+groundRadius*std::sin(azimuth)),
      float(target[2]+radius*std::sin(elevation))};
  for(float value:next) if(!std::isfinite(value)) return false;
  for(int i=0;i<3;++i) eye[i]=next[i];
  if(acceptedPitch) *acceptedPitch=float(elevation-baseElevation);
  return true;
}
constexpr int MinCameraDistance = 60, MaxCameraDistance = 250;
inline int clampCameraDistance(int percent) {
  return std::clamp(percent, MinCameraDistance, MaxCameraDistance);
}
// Move the eye along the target->eye line; the view direction is unchanged.
inline bool zoomCamera(float *eye, const float *target, float scale) {
  if (!eye || !target || !std::isfinite(scale) || scale <= 0)
    return false;
  float next[3];
  for (int i = 0; i < 3; ++i) {
    if (!std::isfinite(eye[i]) || !std::isfinite(target[i]))
      return false;
    next[i] = target[i] + (eye[i] - target[i]) * scale;
    if (!std::isfinite(next[i]))
      return false;
  }
  for (int i = 0; i < 3; ++i)
    eye[i] = next[i];
  return true;
}
// Zoom requests: wheel notches and held keys change a target distance that
// the rendered distance eases toward each camera tick.
struct CameraZoom {
  float target = 100, current = 100;
  void reset(int percent) { target = current = float(clampCameraDistance(percent)); }
  void step(float percent) {
    if (std::isfinite(percent))
      target = std::clamp(target + percent, float(MinCameraDistance),
                          float(MaxCameraDistance));
  }
  // `ticks` elapsed 30 Hz camera ticks; returns true while still easing.
  bool ease(unsigned ticks) {
    for (unsigned i = 0; i < std::min(ticks, 30u); ++i)
      current += (target - current) * .25f;
    if (std::abs(target - current) < .05f)
      current = target;
    return current != target;
  }
  float scale() const { return current / 100.f; }
};
// Whether a wheel message zooms instead of reaching the game.
inline bool wheelZooms(int mode, bool gameRotatesWithWheel, bool control) {
  return mode == 2 || (mode == 1 && (!gameRotatesWithWheel || control));
}
inline bool loweringOrbit(Stick stick, const ModernSettings &settings) {
  if (settings.cameraStickZoom)
    return false;
  return (settings.invertY ? stick.y : -stick.y)<0;
}
inline bool cameraPitchCall(uintptr_t returnRva) {
  return returnRva == 0x314164 || returnRva == 0x3141e7 ||
         returnRva == 0x3145bb || returnRva == 0x3149d1 ||
         returnRva == 0x314b80;
}
// Bound geometric elevation while keeping native collision correction separate.
inline float cameraPitchAngle(float y, float z, float correction,
                              float &userPitch, bool primary) {
  if (!std::isfinite(y) || !std::isfinite(z) ||
      !std::isfinite(correction) || !std::isfinite(userPitch) ||
      y*y + z*z < .001f)
    return correction + userPitch;
  constexpr float limit = 1.3962634016f; // 80 degrees, avoids either pole.
  float base = std::atan2(-z, y);
  float angle = std::clamp(correction + userPitch, -limit - base, limit - base);
  if (primary)
    userPitch = angle - correction; // No stored input beyond the visible limit.
  return angle;
}
inline bool contractCamera(float *eye, const float *target, const float *hit,
                           float margin) {
  float delta[3], length2 = 0, hitProjection = 0;
  for (unsigned i=0;i<3;++i) {
    if (!std::isfinite(eye[i]) || !std::isfinite(target[i]) ||
        !std::isfinite(hit[i])) return false;
    delta[i] = eye[i]-target[i]; length2 += delta[i]*delta[i];
    hitProjection += (hit[i]-target[i])*delta[i];
  }
  if (length2 < .001f || hitProjection < 0 || hitProjection > length2)
    return false;
  float length = std::sqrt(length2);
  float hitDistance = hitProjection/length;
  if (hitDistance <= .0001f) return false;
  float distance = std::max(std::min(.01f, hitDistance*.5f), hitDistance - margin);
  if (distance >= length) return false;
  for (unsigned i=0;i<3;++i) eye[i] = target[i] + delta[i]*distance/length;
  return true;
}
// Only controller integration uses the tick; native camera/collision can still
// run as often as the engine needs. Suspensions rebase instead of accumulating.
struct OrbitControls {
  unsigned tick = ~0u;
  float pitch = 0;
  bool engaged = false;
  void suspend(bool discardPitch) {
    engaged = false;
    tick = ~0u;
    if (discardPitch)
      pitch = 0;
  }
  float advance(unsigned currentTick, Stick stick,
                const ModernSettings &settings) {
    if (engaged && tick == currentTick)
      return 0;
    unsigned elapsed = currentTick - tick;
    bool consecutive = engaged && elapsed >= 1 && elapsed <= 3;
    tick = currentTick;
    engaged = true;
    if (!consecutive)
      return 0;
    constexpr float radiansPerDegree = 0.017453292519943295f;
    // With stick zoom, up/down belongs to distance and the height stays put.
    float pitchStep = settings.cameraStickZoom ? 0.f :
        stick.y * settings.cameraPitchSpeed * radiansPerDegree * elapsed / 30;
    pitch += settings.invertY ? pitchStep : -pitchStep;
    pitch = std::clamp(pitch, -2.8f, 2.8f);
    float yaw = stick.x * settings.cameraYawSpeed * radiansPerDegree * elapsed / 30;
    return settings.invertX ? -yaw : yaw;
  }
};
} // namespace gurumin
