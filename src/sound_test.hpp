// Sound test: a "Music" row under Sound Settings opens a list of the game's
// tracks drawn by the game's own menu code; picking one plays it, and going
// back restores the music that played before.
//
// The list holds every track of #BGMTable whose bgm\<name>.de2 exists or that
// a music pack replaces (music.hpp). bgm16 and bgm37 have table rows but no
// .de2 on PC; bgm19 (the scrapped Potato Ruins boss) lost its row to Rocky 2.
// With a music file for them (tools/psp_music.py makes them from the PSP
// game) they are listed too. Bgm_Play only checks a .de2 header when the file
// opens, so a missing .de2 is harmless.
//
// What the game does (EN addresses, image base 0x400000):
// - Menu_Main (0x62e480, cdecl, no arguments) runs the title menus once a
//   frame. Its window methods are thiscall on the menu object 0xa15298:
//   OpenWindow 0x5c9560 (id, x, y, width, height), AddFlagEntry 0x5a2840 (id,
//   label, int *picked; the label is copied), CloseWindow 0x5ca0e0 (id),
//   SetWindowResult 0x6433e0 (id, int *cancelled).
// - Setting 0xa1dce0 opens Sound Settings in window 0x218 (height 0x58 for
//   two rows of 0x18); 0xa1dd00 is set when the page is left.
// - The debug map list is the model for the track list: window 0x230,
//   rows 0x18 high, 0xe rows visible, the picked row is the window's cursor.
// - Bgm_Play (0x5a5500, cdecl track) plays a #BGMTable row (0xfab100 + row *
//   0x30: name, play-once flag 'o' at +0x10, loop start +0x20, loop end
//   +0x24, start +0x28) unless it is the current track (0x908784); Bgm_Update
//   plays the requested track (0x9e33f4) when it differs from the current one.
#include <algorithm>
#include <cctype>

namespace sound_test {
constexpr uintptr_t MenuMainRva = 0x22e480, MenuObjectRva = 0x615298;
constexpr uintptr_t OpenWindowRva = 0x1c9560, AddFlagEntryRva = 0x1a2840, CloseWindowRva = 0x1ca0e0,
                    SetWindowResultRva = 0x2433e0, SetTitleRva = 0x1b96a0, SetCaptionRva = 0x1b9650,
                    BgmPlayRva = 0x1a5500;
constexpr uintptr_t SoundSettingsOpenRva = 0x61dce0, PlayVoiceChoiceRva = 0x61dcf0, PlayVoiceRva = 0x7c87a7,
                    SavedSoundRva = 0x61dcec, SoundRva = 0x615160;
constexpr uintptr_t RequestedTrackRva = 0x5e33f4, CurrentTrackRva = 0x508784, BgmTableRva = 0xbab100;
constexpr size_t BgmRowBytes = 0x30, BgmNameBytes = 0x10;
constexpr int LastBgmRow = 0x40;
constexpr int SoundWindow = 0x218, ListWindow = 0x230;
constexpr int RowHeight = 0x18, ListX = 0x20, ListY = 0x20, ListWidth = 0x150, ListHeight = 0x19c,
              ListVisibleRows = 0xe;
// Menu object fields, per window slot (3 slots).
constexpr uintptr_t ActiveSlotField = 0x88, WindowIdField = 0xa4, WindowHeightField = 0xd4,
                    VisibleRowsField = 0x11c, WindowOpenField = 0x110, RowHeightField = 0x128,
                    CursorField = 0x140;
constexpr int WindowSlots = 3;

using MenuMainFn = int(__cdecl *)();
using OpenWindowFn = int(__thiscall *)(void *menu, int id, int x, int y, int width, int height);
using AddFlagEntryFn = int(__thiscall *)(void *menu, int id, const char *label, int *picked);
using CloseWindowFn = int(__thiscall *)(void *menu, int id);
using SetWindowResultFn = int(__thiscall *)(void *menu, int id, int *cancelled);
using SetTextFn = int(__cdecl *)(const char *text);
using BgmPlayFn = int(__cdecl *)(int track, int unused);
static MenuMainFn originalMenuMain;

// bgm19's row before it was given to Rocky 2 (commented out in bin\map.txt).
struct ScrappedTrack {
  int row;
  const char *name;
  int loopStart, loopEnd, start;
};
constexpr ScrappedTrack PotatoRuinsBoss = {19, "BGM19", 1080386, 8489386, 22050};

struct ListedTrack {
  int row;
  bool scrapped; // played through PotatoRuinsBoss
  std::string label;
};
static std::vector<ListedTrack> listed;
static int musicRowPicked, trackPicked, listCancelled;
static bool listOpen, musicChanged;
static int musicBeforeList, requestBeforeList;

template <class T> static T &gameValue(uintptr_t rva, uintptr_t byteOffset = 0) {
  return *reinterpret_cast<T *>(gameAddress(rva) + byteOffset);
}
template <class F> static F gameFunction(uintptr_t rva) { return reinterpret_cast<F>(gameAddress(rva)); }
static void *menuObject() { return reinterpret_cast<void *>(gameAddress(MenuObjectRva)); }
static int &menuField(uintptr_t field, int slot) {
  return gameValue<int>(MenuObjectRva, field + static_cast<uintptr_t>(slot) * 4);
}
static int openSlotOf(int window) {
  for (int slot = 0; slot < WindowSlots; ++slot)
    if (menuField(WindowOpenField, slot) && menuField(WindowIdField, slot) == window)
      return slot;
  return -1;
}

// English names from the notes in #BGMTable; "(PSP)" marks tracks only the
// PSP game ships.
static const char *trackDescription(int number) {
  switch (number) {
  case 1: return "Opening";
  case 2: return "Ending";
  case 3: return "Name Entry";
  case 4: return "Minigame Grounds";
  case 5: return "Tees Town";
  case 6: return "Shop";
  case 7: return "World Map";
  case 8: return "Ghost Scenes";
  case 9: return "Phantom Scenes";
  case 10: return "Minigames";
  case 11: return "Poco's Dance";
  case 12: return "Unease";
  case 14: return "Crisis";
  case 15: return "Drill Jingle";
  case 16: return "Unused (PSP)";
  case 17: return "Potato Ruins";
  case 18: return "Potato Ruins B";
  case 19: return "Potato Boss (PSP)";
  case 20: return "Pimento Mountain";
  case 21: return "Radis Forest";
  case 22: return "Radis Forest Boss";
  case 23: return "Spina Cave";
  case 24: return "Spina Cave B";
  case 25: return "Spina Cave Boss";
  case 26: return "Pimento Mountain B";
  case 27: return "Radis Forest B";
  case 28: return "Pimento Boss";
  case 29: return "Eggplant";
  case 30: return "Eggplant B";
  case 31: return "Prince Battle";
  case 32: return "Tokalon Battle 1";
  case 33: return "God of Destruction";
  case 35: return "Farewell";
  case 36: return "Stage Clear";
  case 37: return "Grave Scenes (PSP)";
  case 38: return "Tokalon Battle 2";
  case 39: return "Flashback";
  case 40: return "Epilogue";
  case 42: return "Making Up";
  case 43: return "Eggplant Boss 2";
  case 44: return "Shop (Vocal)";
  case 45: return "Rocky Battle";
  case 46: return "Seal Breaking";
  default: return "";
  }
}
static int trackNumber(const std::string &name) {
  size_t digits = name.find_first_of("0123456789");
  return digits == std::string::npos ? -1 : atoi(name.c_str() + digits);
}
static std::string lowerCase(std::string text) {
  for (char &c : text)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}
static std::string rowName(int row) {
  const char *name = &gameValue<char>(BgmTableRva, static_cast<uintptr_t>(row) * BgmRowBytes);
  return std::string(name, strnlen(name, BgmNameBytes));
}
static bool trackPlayable(const std::string &name) {
  std::string de2 = mod_files::gameFolderA() + "bgm\\" + name + ".de2";
  return GetFileAttributesA(de2.c_str()) != INVALID_FILE_ATTRIBUTES ||
         !mod_files::musicReplacement(lowerCase(name)).empty();
}
static std::string trackLabel(int number) {
  char label[48];
  const char *description = trackDescription(number);
  snprintf(label, sizeof(label), *description ? "%02d  %s" : "%02d", number, description);
  return label;
}
static void collectTracks() {
  listed.clear();
  std::vector<std::string> seen;
  for (int row = 1; row <= LastBgmRow; ++row) {
    std::string name = lowerCase(rowName(row));
    int number = trackNumber(name);
    if (number <= 0 || number == 99 || std::find(seen.begin(), seen.end(), name) != seen.end() ||
        !trackPlayable(name))
      continue;
    seen.push_back(name);
    listed.push_back({row, false, trackLabel(number)});
  }
  if (!mod_files::musicReplacement(lowerCase(PotatoRuinsBoss.name)).empty())
    listed.push_back({PotatoRuinsBoss.row, true, trackLabel(trackNumber(PotatoRuinsBoss.name))});
  std::stable_sort(listed.begin(), listed.end(), [](const ListedTrack &a, const ListedTrack &b) {
    return a.label < b.label;
  });
}

// Bgm_Play reads the row when it is called, so the scrapped row is put in
// place only for the call.
static void playScrappedTrack(const ScrappedTrack &track) {
  char *row = &gameValue<char>(BgmTableRva, static_cast<uintptr_t>(track.row) * BgmRowBytes);
  char saved[BgmRowBytes];
  memcpy(saved, row, BgmRowBytes);
  memset(row, 0, BgmNameBytes);
  memcpy(row, track.name, strlen(track.name));
  memcpy(row + 0x20, &track.loopStart, 4);
  memcpy(row + 0x24, &track.loopEnd, 4);
  memcpy(row + 0x28, &track.start, 4);
  gameFunction<BgmPlayFn>(BgmPlayRva)(track.row, 0);
  memcpy(row, saved, BgmRowBytes);
}
static void playListedTrack(const ListedTrack &track) {
  gameValue<int>(CurrentTrackRva) = -1;
  gameValue<int>(RequestedTrackRva) = track.row;
  if (track.scrapped)
    playScrappedTrack(PotatoRuinsBoss);
  else
    gameFunction<BgmPlayFn>(BgmPlayRva)(track.row, 0);
  musicChanged = true;
  log("Sound test: %s (row %d)", track.label.c_str(), track.row);
  static std::string caption;
  caption = track.label;
  gameFunction<SetTextFn>(SetCaptionRva)(caption.c_str());
}

static void addMusicRow() {
  int slot = openSlotOf(SoundWindow);
  if (slot < 0)
    return;
  gameFunction<AddFlagEntryFn>(AddFlagEntryRva)(menuObject(), SoundWindow, "Music", &musicRowPicked);
  menuField(WindowHeightField, slot) += RowHeight;
}
// Keeps what was chosen on the Sound Settings page, as leaving it does.
static void applySoundSettings() {
  gameValue<char>(PlayVoiceRva) = gameValue<int>(PlayVoiceChoiceRva) == 0;
  gameValue<int>(SoundRva) = gameValue<int>(SavedSoundRva);
}
static void openTrackList() {
  applySoundSettings();
  collectTracks();
  gameFunction<CloseWindowFn>(CloseWindowRva)(menuObject(), SoundWindow);
  gameFunction<SetTextFn>(SetTitleRva)("Music");
  gameFunction<OpenWindowFn>(OpenWindowRva)(menuObject(), ListWindow, ListX, ListY, ListWidth, ListHeight);
  int slot = openSlotOf(ListWindow);
  if (slot >= 0) {
    menuField(RowHeightField, slot) = RowHeight;
    menuField(VisibleRowsField, slot) = ListVisibleRows;
  }
  gameFunction<SetWindowResultFn>(SetWindowResultRva)(menuObject(), ListWindow, &listCancelled);
  for (const ListedTrack &track : listed)
    gameFunction<AddFlagEntryFn>(AddFlagEntryRva)(menuObject(), ListWindow, track.label.c_str(), &trackPicked);
  musicBeforeList = gameValue<int>(CurrentTrackRva);
  requestBeforeList = gameValue<int>(RequestedTrackRva);
  musicChanged = false;
  listOpen = true;
  log("Sound test: %u tracks listed", unsigned(listed.size()));
}
static void closeTrackList(bool backToSoundSettings) {
  gameFunction<CloseWindowFn>(CloseWindowRva)(menuObject(), ListWindow);
  listOpen = false;
  static const char noCaption[] = "";
  gameFunction<SetTextFn>(SetCaptionRva)(noCaption);
  if (musicChanged) {
    gameValue<int>(CurrentTrackRva) = -1;
    gameValue<int>(RequestedTrackRva) = requestBeforeList;
    gameFunction<BgmPlayFn>(BgmPlayRva)(musicBeforeList, 0);
  }
  if (backToSoundSettings)
    gameValue<int>(SoundSettingsOpenRva) = 1;
}

static int __cdecl menuMainHook() {
  bool soundPageOpening = gameValue<int>(SoundSettingsOpenRva) != 0;
  int result = originalMenuMain();
  if (soundPageOpening && gameValue<int>(SoundSettingsOpenRva) == 0)
    addMusicRow();
  if (musicRowPicked) {
    musicRowPicked = 0;
    openTrackList();
  }
  if (listOpen && trackPicked) {
    trackPicked = 0;
    int slot = menuField(ActiveSlotField, 0);
    int picked = slot >= 0 && slot < WindowSlots ? menuField(CursorField, slot) : -1;
    if (picked >= 0 && picked < static_cast<int>(listed.size()))
      playListedTrack(listed[picked]);
  }
  if (listOpen && listCancelled) {
    listCancelled = 0;
    closeTrackList(true);
  } else if (listOpen && openSlotOf(ListWindow) < 0) {
    closeTrackList(false); // closed by the game, e.g. when the title screen restarts
  }
  return result;
}

// Steam: push ebp; mov ebp, esp; sub esp, 0x1fc. GOG builds the same function
// with an exception frame: push ebp; mov ebp, esp; mov eax, fs:[0]; push -1; push <handler>.
static bool codeMatches() {
  auto code = reinterpret_cast<const unsigned char *>(gameAddress(MenuMainRva));
  if (game_build::gog())
    return !memcmp(code, "\x55\x8b\xec\x64\xa1\x00\x00\x00\x00\x6a\xff\x68", 12);
  return !memcmp(code, "\x55\x8b\xec\x81\xec\xfc\x01\x00\x00", 9);
}
static void install() {
  if (!codeMatches()) {
    log("Sound test: game code differs, sound test off");
    return;
  }
  auto target = reinterpret_cast<void *>(gameAddress(MenuMainRva));
  auto created = MH_CreateHook(target, reinterpret_cast<void *>(menuMainHook),
                               reinterpret_cast<void **>(&originalMenuMain));
  auto status = created == MH_OK ? MH_EnableHook(target) : created;
  log("Sound test: %s (status %d)", status == MH_OK ? "on" : "off", status);
}
} // namespace sound_test
