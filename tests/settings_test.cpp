#include <cstring>
#include "../src/settings.hpp"
#include "../src/sharp_text_layout.hpp"
#include "../src/texture_pack.hpp"
#include "../src/autotest_script.hpp"
#include "../src/unicode_text_map.hpp"
#include "../src/settings_overlay_menu.hpp"
#include "../src/mod_file_rules.hpp"
#include "../src/menu_text_rules.hpp"
#include "../src/item_caption_layout.hpp"
#include "../src/text_script_rules.hpp"
#include <cassert>
#include <string>
#include <limits>
using namespace gurumin;
// Literal-only ExecUnpack stream, emitting bytes in the order the reader takes them.
static std::vector<uint8_t> gpackLiterals(const std::vector<uint8_t> &data) {
  std::vector<uint8_t> out(8, 0);
  uint32_t n = uint32_t(data.size());
  memcpy(&out[0], &n, 4);
  out.push_back(0); out.push_back(0); // block length
  out.push_back(0);                   // ignored
  size_t flags = out.size();
  out.push_back(0);
  int count = 8, used = 0, width = 8;
  auto bit = [&](int b) {
    if (used == count) {
      flags = out.size();
      out.push_back(0); out.push_back(0);
      used = 0; count = width = 16;
    }
    if (b) out[flags + used / 8] |= uint8_t(1 << (used % 8));
    ++used;
  };
  (void)width;
  for (uint8_t c : data) { bit(0); out.push_back(c); }
  bit(1); bit(1); for (int i = 0; i < 5; ++i) bit(0);
  out.push_back(0); // offset low byte: 0 = end of block
  out.push_back(0); // no more blocks
  return out;
}
// Replacement files (mod\ folder): names, folder lists, open modes and the
// .itm / .de2 checks that decide whether a replacement is handed to the game.
static void testModFiles() {
  ModernSettings defaults;
  assert(defaults.modFiles == ModFilesOn && !strcmp(defaults.modFolders, "mod"));
  assert(validModFiles(0) && validModFiles(2) && !validModFiles(3) && !validModFiles(-1));
  assert(modFileKey("C:\\Game\\bin\\Map.ITM") == "map.itm");
  assert(modFileKey("3ddata/char02b0.it3") == "char02b0.it3" && modFileKey("x") == "x");
  auto folders = modFolderList(" mod , extra;D:\\Mods\\ ,, ");
  assert(folders.size() == 3 && folders[0] == "mod" && folders[1] == "extra" &&
         folders[2] == "D:\\Mods");
  assert(modFolderList("").empty() && modFolderList(nullptr).empty());
  assert(!strcmp(defaults.textLanguage, "English") && !strcmp(defaults.voiceLanguage, "English"));
  assert(validLanguageName("Japanese") && validLanguageName("Portugues (BR)") &&
         !validLanguageName("") && !validLanguageName("..\\x") && !validLanguageName("a,b") &&
         !validLanguageName(" x") && !validLanguageName(nullptr));
  assert(isGameLanguage("english") && isGameLanguage("bad/name") && !isGameLanguage("Japanese"));
  assert(languageFolders("English", "ENGLISH").empty());
  assert(languageFolders("Japanese", "English") == "languages\\Japanese\\text");
  assert(languageFolders("English", "Japanese") == "languages\\Japanese\\voices");
  auto both = modFolderList(languageFolders("Japanese", "Japanese").c_str());
  assert(both.size() == 2 && both[0] == "languages\\Japanese\\text" &&
         both[1] == "languages\\Japanese\\voices");
  assert(!defaults.modOrder[0] && !defaults.modsOff[0]);
  auto names = modNameList(" Script Fix |PSP Music||Outfits, extra ");
  assert(names.size() == 3 && names[0] == "Script Fix" && names[1] == "PSP Music" &&
         names[2] == "Outfits, extra");
  assert(modNameList(nullptr).empty() && joinModNames(names) == "Script Fix|PSP Music|Outfits, extra");
  assert(modNameListed("script fix", names) && !modNameListed("Script", names));
  assert(fitModNames("one|two|three", 64) == "one|two|three");
  assert(fitModNames("one|two|three", 13) == "one|two" && fitModNames("one|two|three", 14) == "one|two|three");
  assert(fitModNames("one|two|three", 8) == "one|two" && fitModNames("one|two", 7) == "one");
  assert(fitModNames("averylongname", 5).empty());
  assert(wholeUtf8Length("abc", 3) == 3 && wholeUtf8Length("", 0) == 0);
  assert(wholeUtf8Length("a\xc3\xa9", 3) == 3 && wholeUtf8Length("a\xc3", 2) == 1);
  assert(wholeUtf8Length("a\xe3\x81\x82", 4) == 4 && wholeUtf8Length("a\xe3\x81", 3) == 1);
  assert(wholeUtf8Length("\x81\x82\x83\x84\x85", 5) == 5); // not UTF-8: left alone
  auto ordered = orderMods({"zeta", "Beta", "alpha", "Gamma"}, {"gamma", "Missing", "ZETA"});
  assert(ordered.size() == 4 && ordered[0] == "Gamma" && ordered[1] == "zeta" &&
         ordered[2] == "alpha" && ordered[3] == "Beta");
  assert(orderMods({}, {"x"}).empty());
  assert(modFolderAbsolute("D:\\Mods") && modFolderAbsolute("\\\\server\\x") &&
         !modFolderAbsolute("mod"));
  for (const char *ignored : {"readme.txt", "NOTES.MD", "x.ini", ".cache", "char02b2.png", "a.JPG",
                              "d3d9.dll", "game.exe", "x.log", "Gurumin01.sav", "menus.tsv", "best.ghost"})
    assert(modFileIgnored(ignored));
  for (const char *used : {"map.itm", "bgm01.de2", "char02b0.it3", "char02b2.iti", "op.mmv"})
    assert(!modFileIgnored(used));
  assert(crtModeReadsOnly("rb") && crtModeReadsOnly("rt") && crtModeReadsOnly("r"));
  assert(!crtModeReadsOnly("wb") && !crtModeReadsOnly("r+b") && !crtModeReadsOnly("ab") &&
         !crtModeReadsOnly("rbD") && !crtModeReadsOnly(nullptr));
  assert(mmioFlagsReadOnly(0) && mmioFlagsReadOnly(0x10000)); // MMIO_ALLOCBUF
  assert(!mmioFlagsReadOnly(1) && !mmioFlagsReadOnly(2) && !mmioFlagsReadOnly(0x100) &&
         !mmioFlagsReadOnly(0x1001) && !mmioFlagsReadOnly(0x4000));
  assert(modFileCheckFor("map.itm") == ModFileCheck::Itm);
  assert(modFileCheckFor("sound.itm") == ModFileCheck::None);
  assert(modFileCheckFor("bgm01.de2") == ModFileCheck::De2);
  assert(modFileCheckFor("char02b0.it3") == ModFileCheck::None);
  uint8_t name[8];
  nameKey8("char02b0.it3", name);
  assert(!memcmp(name, "CHAR02B0", 8));
  nameKey8("map.itm", name);
  assert(!memcmp(name, "MAP\0\0\0\0\0", 8));

  // .de2: values from de2_header.py expect (all 41 Steam tracks pass it).
  uint32_t sum, xorWord;
  de2ExpectedHeader("bgm01.de2", sum, xorWord);
  assert(sum == 0x5c0 && xorWord == 0xb);
  de2ExpectedHeader("BGM23.de2", sum, xorWord);
  assert(sum == 0x5c4 && xorWord == 0xb);
  uint8_t header[16] = {0xc0, 0x05, 0, 0, 0x0b, 0, 0, 0};
  assert(de2HeaderMatches(header, 16, "bgm01.de2") && !de2HeaderMatches(header, 16, "bgm23.de2"));
  assert(!de2HeaderMatches(header, 8, "bgm01.de2"));

  // .itm: a made-up key and table (the game's are read from its memory).
  ItmCipher cipher;
  for (int i = 0; i < 15; ++i)
    cipher.key[i] = uint8_t('A' + i);
  for (int i = 0; i < 64; ++i)
    cipher.table[i] = uint8_t(i * 7 + 3);
  std::string text = "#VERSION 1\nint main() { return 0; }\n";
  for (int i = 0; i < 40; ++i)
    text += "line of script text that runs past the 960 byte keystream period\n";
  std::vector<uint8_t> file(text.begin(), text.end());
  uint32_t plainSum = 0, plainXor = 0xDE2F;
  for (uint8_t b : file) {
    plainSum += b;
    plainXor ^= b;
  }
  itmScramble(file.data(), file.size(), "map.itm", cipher);
  assert(memcmp(file.data(), text.data(), text.size()) != 0);
  for (uint32_t word : {1u, plainSum, plainXor})
    for (int i = 0; i < 4; ++i)
      file.push_back(uint8_t(word >> (8 * i)));
  assert(itmChecksumsMatch(file.data(), file.size(), "map.itm", cipher));
  assert(itmChecksumsMatch(file.data(), file.size(), "MAP.ITM", cipher));
  assert(!itmChecksumsMatch(file.data(), file.size(), "map2.itm", cipher)); // keyed by name
  std::vector<uint8_t> edited = file;
  edited[100] ^= 0x20;
  assert(!itmChecksumsMatch(edited.data(), edited.size(), "map.itm", cipher));
  std::vector<uint8_t> round(file.begin(), file.end() - 12);
  itmScramble(round.data(), round.size(), "map.itm", cipher);
  assert(std::string(round.begin(), round.end()) == text);
  assert(!itmChecksumsMatch(file.data(), 11, "map.itm", cipher));
}
static void testMenuTranslation() {
  std::string error;
  auto table = parseMenuTable("\xef\xbb\xbf# comment\r\nNew Game\tNueva partida\r\n\nQuit Game\t\nno tab here\n", error);
  assert(table.size() == 1 && table[0].english == "New Game" && table[0].translation == "Nueva partida");
  assert(error == "line 5: no tab here");
  auto code = [](wchar_t c) -> unsigned {
    if (c == 0xe1) return 0x8540;   // á from characters.tsv
    if (c == 0xff0c) return 0x8143; // full-width comma
    return 0;
  };
  std::wstring missing;
  assert(menuGameText("Atr\xc3\xa1s, Esc_[01", code, missing) == "Atr\x85\x40s\x81\x43 Esc_[01");
  assert(missing.empty());
  assert(menuGameText("a\xc3\xb1", code, missing) == "a" && missing == L"\xf1");
}
static void testMenuTextShown() {
  for (const char *shown : {"New Game", "Quit Game", "Difficulty", "Sorry!", "Return to the title screen?",
                            "<Not set>", "A Button"})
    assert(menuTextShown(shown) || !strcmp(shown, "A Button"));
  for (const char *internal : {"", "rb", "wb", "r", "USEVOICE", "BGM_01", "map.itm", "%s\\%s.itm", "%d",
                               "char02b", "int Foo(int a)", "Bip01 Head", "Settings", "@name", "#Script",
                               "wav\\x", "file not found", "mp_0c0", "Exception raised", "kernel"})
    assert(!menuTextShown(internal));
  // Every line of the Japanese table that comes with the mod is a menu text.
  FILE *file = fopen("tools/menus_japanese.tsv", "rb");
  assert(file);
  std::string contents, error;
  char buffer[4096];
  for (size_t n; (n = fread(buffer, 1, sizeof(buffer), file)) > 0;)
    contents.append(buffer, n);
  fclose(file);
  auto table = parseMenuTable(contents, error);
  assert(table.size() > 100);
  for (const auto &line : table)
    if (!menuTextShown(line.english)) {
      printf("not a menu text: %s\n", line.english.c_str());
      assert(false);
    }
}
static void testFontRecord() {
  uint16_t record[72] = {};
  record[3] = uint16_t((12 << 9) | 0x8000); // the width shares row 0's fourth word
  for (int row = 0; row < 17; ++row)
    for (int column = 0; column < 16; ++column)
      setFontRecordPixel(record, column, row, (column + row) & 7);
  for (int row = 0; row < 17; ++row)
    for (int column = 0; column < 16; ++column)
      assert(fontRecordPixel(record, column, row) == ((column + row) & 7));
  assert(((record[3] >> 9) & 0x1f) == 12 && (record[3] & 0x8000));
  assert(record[0] == (1 << 3 | 2 << 6 | 3 << 9 | 4 << 12)); // leftmost pixel lowest
}
static void testLauncherReset() {
  ModernSettings current;
  current.cameraYawSpeed = 200;
  current.cameraDistance = 150;
  current.cameraZoomInKey = 0x41;
  current.sharpTextBold = true;
  current.frameCap = 60;
  current.antiAliasing = 2;
  strcpy(current.texturePacks, "Mine");
  strcpy(current.modFolders, "mod,extra");
  strcpy(current.modOrder, "B|A");
  strcpy(current.modsOff, "A");
  auto reset = resetLauncherSettings(current, false);
  assert(reset.cameraYawSpeed == 200 && reset.cameraDistance == 150 && reset.cameraZoomInKey == 0x41);
  assert(reset.sharpTextBold && !strcmp(reset.texturePacks, "Mine") && !strcmp(reset.modFolders, "mod,extra"));
  assert(!strcmp(reset.modOrder, "B|A") && !strcmp(reset.modsOff, "A"));
  assert(reset.frameCap == 0 && reset.antiAliasing == 0 && !reset.vrEnabled);
  assert(resetLauncherSettings(current, true).vrEnabled);
}
static void testItemCaption() {
  auto abilities = splitAbilities("Immune\x81\x45Money x3\x81\x45\x82\x60" "B");
  assert(abilities.size() == 3 && abilities[1] == "Money x3" && abilities[2] == "\x82\x60" "B");
  assert(splitAbilities("One").size() == 1);
  assert(prefixUpToTab("\x82k\x82\x96\x81" "D2s042Effect:") == "\x82k\x82\x96\x81" "D2s042");
  assert(prefixUpToTab("Effect:").empty());
  // Every byte is 10 px at scale 1; the box leaves 200 px after the line's start.
  auto width = [](const std::string &text, float scale) { return int(text.size() * 10 * scale); };
  CaptionBox box{389, 444, 200, 17, 0.8f, 0.6f, 0.05f};
  auto one = layoutCaption("Lv:", {"AAAA", "BBBB"}, box, 396, 418, width);
  assert(one.fits && one.scale == 0.8f && one.effectLines.size() == 1 &&
         one.effectLines[0] == "Lv:AAAA\x81\x45" "BBBB" && one.descriptionY == 396 && one.firstEffectY == 418);
  auto two = layoutCaption("Lv:", {"AAAAAAAAAAAA", "BBBBBBBBBBBB"}, box, 396, 418, width);
  assert(two.fits && two.scale == 0.8f && two.effectLines.size() == 2 &&
         two.effectLines[1] == "BBBBBBBBBBBB" && two.descriptionY < 396 &&
         two.firstEffectY > two.descriptionY);
  auto many = layoutCaption("Lv:", {std::string(40, 'A'), "B"}, box, 396, 418, width);
  assert(!many.fits && many.scale < 0.61f);
}
static void testTextScripts() {
  assert(textScriptGameName("map.itm.txt") == "map.itm");
  assert(textScriptGameName("MAP.txt") == "map.itm");
  assert(textScriptGameName("ev_01.ITM.TXT") == "ev_01.itm");
  assert(textScriptGameName("sound.itm.txt").empty()); // another format
  assert(textScriptGameName("readme.md").empty() && textScriptGameName(".txt").empty());
  assert(languageTextFolder("C:\\Game\\languages\\Spanish\\text"));
  assert(languageTextFolder("C:/Game/Languages/Spanish/Text"));
  assert(!languageTextFolder("C:\\Game\\languages\\Spanish\\voices"));
  assert(!languageTextFolder("C:\\Game\\mod\\text"));
  assert(!languageTextFolder("C:\\Game\\otherlanguages\\Spanish\\text"));

  assert(validUtf8("plain") && validUtf8("\xc3\xb1") && validUtf8("\xf0\x9f\x98\x80"));
  assert(!validUtf8("\x82\xa0") && !validUtf8("\xc3") && !validUtf8("\xc0\x80"));

  // Characters Shift-JIS has keep their codes; others get spare ones.
  auto gameBytes = [](wchar_t c) -> std::string {
    if (c == 0x3042) return "\x82\xa0";     // hiragana a
    if (c == 0x00f1) return "\x85\x40";     // n with tilde: a spare code
    return {};
  };
  ScriptText utf8 = scriptTextToGame("\xef\xbb\xbf" "a\xc3\xb1\xe3\x81\x82\r\nb", gameBytes);
  assert(utf8.fromUtf8 && utf8.bytes == "a\x85\x40\x82\xa0\r\nb" && utf8.missing.empty());
  ScriptText noBom = scriptTextToGame("\xc3\xb1", gameBytes);
  assert(noBom.fromUtf8 && noBom.bytes == "\x85\x40");
  ScriptText shiftJis = scriptTextToGame("\x82\xa0\x82\xa2", gameBytes); // not UTF-8
  assert(!shiftJis.fromUtf8 && shiftJis.bytes == "\x82\xa0\x82\xa2");
  ScriptText ascii = scriptTextToGame("hello", gameBytes);
  assert(!ascii.fromUtf8 && ascii.bytes == "hello");
  ScriptText missing = scriptTextToGame("\xef\xbb\xbf" "x\xc3\xa9\xf0\x9f\x98\x80y", gameBytes);
  assert(missing.bytes == "xy" && missing.missing == L"\x00e9?");

  ItmCipher cipher;
  for (int i = 0; i < 15; ++i)
    cipher.key[i] = uint8_t(i * 11 + 1);
  for (int i = 0; i < 64; ++i)
    cipher.table[i] = uint8_t(i * 5 + 9);
  std::string plain = "#VERSION 1\r\n" "\x82\xa0 hola\r\n";
  std::vector<uint8_t> file = itmEncode(plain, "map.itm", cipher);
  assert(file.size() == plain.size() + 12 && readU32(&file[plain.size()]) == 1);
  assert(itmChecksumsMatch(file.data(), file.size(), "map.itm", cipher));
  file.resize(plain.size());
  itmScramble(file.data(), file.size(), "map.itm", cipher);
  assert(std::string(file.begin(), file.end()) == plain);

  std::vector<unsigned> spare = placeholderCodesInOrder();
  assert(spare.size() == 628 && spare[0] == 0x8540 && spare.back() == 0x889e);
  assert(spare[188] == 0x8640 && spare[376] == 0x84bf);
}

static void testSpeedrun();
static void testMutators();
int main() {
  auto modes = resolutionChoices({3440, 1440}, {3440, 1440});
  assert(modes.size() == 15);
  for (Resolution r : {Resolution{2560, 1080},
                       {3440, 1440},
                       {3840, 1600},
                       {3840, 2160},
                       {5120, 1440}})
    assert(std::count(modes.begin(), modes.end(), r) == 1);
  assert(resolutionChoices({3000, 2000}, {3000, 2000}).size() == 16);
  assert(!validResolution({999999, 1440}) && !validResolution({3440, 0}));
  assert(validFrameCap(-1) && validFrameCap(0) && validFrameCap(175));
  assert(!validFrameCap(1) && !validFrameCap(-2) && !validFrameCap(1001));
  FramePacer pacer;
  double time = 1;
  for (int i = 0; i < 1750; ++i) {
    time = pacer.next(time, 175);
    assert(std::abs(time - (1. + (i + 1) / 175.)) < 1e-10);
  }
  assert(std::abs(pacer.next(time + 10., 60) - (time + 10. + 1. / 60.)) <
         1e-10);
  assert(pacer.next(100., 0) == 100. && pacer.deadline == 0);
  assert(pacer.next(100., -1) == 100.);
  pacer.reset();
  time = pacer.next(1., 175);
  time += .010; // Rendering slower than the target period.
  assert(pacer.next(time, 175) == time);
  time += .010;
  assert(pacer.next(time, 175) == time);
  assert(std::abs(pacer.next(time + .001, 175) - (time + 1. / 175.)) < 1e-10);
  float anchorEye[4]={10,0,5,7}, anchorTarget[4]={0,0,0,8};
  float nativeAnchor[4]; std::copy(anchorEye,anchorEye+4,nativeAnchor);
  assert(orbitFromAnchor(anchorEye,anchorTarget,0,0));
  assert(std::equal(anchorEye,anchorEye+4,nativeAnchor));
  float nativeRadius=std::hypot(10.f,5.f);
  assert(orbitFromAnchor(anchorEye,anchorTarget,float(acos(-1.)/2),.2f));
  assert(std::abs(anchorEye[0])<1e-5 && anchorEye[1]>0 && anchorEye[2]>5);
  assert(std::abs(std::hypot(std::hypot(anchorEye[0],anchorEye[1]),anchorEye[2])-nativeRadius)<1e-5);
  assert(anchorEye[3]==7 && anchorTarget[3]==8);
  float limitedEye[4]={10,0,5,1}, limitedPitch=3;
  assert(orbitFromAnchor(limitedEye,anchorTarget,0,3,&limitedPitch));
  assert(std::abs(std::atan2(limitedEye[2],std::hypot(limitedEye[0],limitedEye[1]))-1.3962634f)<1e-5);
  assert(limitedPitch<3);
  float invalidEye[4]={0,0,0,1};
  assert(!orbitFromAnchor(invalidEye,anchorTarget,1,.1f));
  ModernSettings direction; direction.invertY=false;
  assert(loweringOrbit({0,1},direction) && !loweringOrbit({0,-1},direction));
  assert(!loweringOrbit({1,0},direction)); direction.invertY=true;
  assert(loweringOrbit({0,-1},direction) && !loweringOrbit({0,1},direction));
  assert(radialStick(100, -100, 8689).x == 0);
  assert(radialStick(32767, 0, 8689).x == 1);
  assert(radialStick(-32768, 0, 8689).x == -1);
  auto diagonal = radialStick(32767, 32767, 8689);
  assert(std::abs(std::hypot(diagonal.x, diagonal.y) - 1.f) < 1e-6);
  assert(radialStick(0, 32767, 8689).y == 1);
  float eye[4] = {11, 2, 30, 1}, target[4] = {1, 2, 3, 1};
  assert(orbitYaw(eye, target, float(acos(-1.) / 2)));
  assert(std::abs(eye[0] - 1) < 1e-5 && std::abs(eye[1] - 12) < 1e-5);
  assert(eye[2] == 30 && eye[3] == 1 && target[0] == 1);
  assert(!orbitYaw(eye, target, std::numeric_limits<float>::quiet_NaN()));
  assert(cameraInterior(2,"mp_020",7));
  assert(cameraInterior(3,"MP_030.IT3",11));
  assert(cameraInterior(4,"mp_040",7));
  assert(cameraInterior(5,"mp_050",7));
  assert(!cameraInterior(2,"mp_030",7));
  assert(!cameraInterior(12,"mp_0C0",7));
  assert(!cameraInterior(102,"mp_102",7));
  assert(!cameraInterior(2,"mp_020x",8));
  assert(!cameraInterior(2,"mp_020",6));
  assert(!cameraInterior(2,nullptr,0));
  assert(cameraTown(12,"mp_0C0",7));
  assert(cameraTown(12,"MP_0c0.IT3",11));
  assert(!cameraTown(2,"mp_020",7));
  assert(!cameraTown(102,"mp_102",7));
  assert(!cameraTown(12,"mp_0C0b",8));
  assert(!cameraTown(12,"mp_0C0",6));
  assert(!cameraTown(12,nullptr,0));
  assert(!cameraTown(13,"mp_0C0",7));
  ModernSettings settings;
  assert(!settings.freeCamera && settings.cameraOutOfTownOnly && settings.invertX);
  // Ground movement follows the displayed view, with unchanged stick length.
  for(float yaw:{0.f,.3f,1.570796327f,3.141592654f,-1.570796327f}) {
    float eye[]={0,-100,40,1}, target[]={0,0,0,1};
    assert(orbitFromAnchor(eye,target,yaw,0));
    for(Stick input:{Stick{0,1},Stick{1,0},Stick{.6f,.8f},Stick{0,0}}) {
      float x=99,y=99;
      assert(cameraRelativeMovement(eye,target,input.x,input.y,x,y));
      assert(std::abs(std::hypot(x,y)-std::hypot(input.x,input.y))<1e-5f);
      assert(std::abs(x-(input.x*std::cos(yaw)-input.y*std::sin(yaw)))<1e-5f);
      assert(std::abs(y-(input.x*std::sin(yaw)+input.y*std::cos(yaw)))<1e-5f);
    }
  }
  float highEye[]={0,-1,10000,1}, origin[]={0,0,0,1}, moveX=9,moveY=8;
  assert(cameraRelativeMovement(highEye,origin,.6f,.8f,moveX,moveY));
  assert(moveX==.6f && moveY==.8f); // High pitch never slows horizontal input.
  assert(!cameraRelativeMovement(origin,origin,1,0,moveX,moveY));
  assert(moveX==.6f && moveY==.8f);
  assert(!cameraRelativeMovement(highEye,origin,NAN,0,moveX,moveY));
  settings.invertX=false; // Baseline rotation math is independent of defaults.
  OrbitControls orbit;
  assert(orbit.advance(10, {1, 1}, settings) == 0);
  float yaw = orbit.advance(11, {1, 1}, settings), pitch = orbit.pitch;
  for (int i = 0; i < 20; ++i) {
    assert(orbit.advance(11, {1, 1}, settings) == 0);
    assert(orbit.pitch == pitch);
  }
  assert(std::abs(yaw - float(acos(-1.) / 45.)) < 1e-6); // 120 deg/s at 30 Hz.
  assert(pitch < 0);
  assert(std::abs(orbit.advance(13, {1, 0}, settings) - 2 * yaw) < 1e-6);
  assert(orbit.advance(10000, {1, 1}, settings) == 0);
  orbit.suspend(false);
  assert(orbit.advance(10001, {1, 1}, settings) == 0 && orbit.pitch == pitch);
  orbit.suspend(true);
  assert(orbit.pitch == 0);
  settings.invertY = true;
  orbit.advance(1, {0, 1}, settings);
  orbit.advance(2, {0, 1}, settings);
  assert(orbit.pitch > 0);
  for (unsigned tick = 3; tick < 1000; ++tick)
    orbit.advance(tick, {0, 1}, settings);
  assert(orbit.pitch == 2.8f);
  // Identical stick input rotates by the same total at every presentation rate.
  for (int fps : {30, 60, 75, 120, 175, 360}) {
    OrbitControls run;
    float totalYaw = 0;
    for (int frame = 0; frame <= fps * 3; ++frame) {
      unsigned tick = unsigned(std::floor(frame * 30. / fps + 1e-9));
      totalYaw += run.advance(tick, {1, 0}, settings);
    }
    assert(std::abs(totalYaw - float(2 * acos(-1.))) < 1e-4);
  }
  // Wider geometric range, consistent collision probes and immediate reversal.
  float user = -3.f;
  float angle = cameraPitchAngle(1050, -650, .1f, user, true);
  float base = std::atan2(650.f,1050.f);
  assert(std::abs(base + angle + 1.3962634f) < 1e-5);
  assert(std::abs(cameraPitchAngle(1050,-650,.07f,user,false) + base) <= 1.396264f);
  float limitUser = user;
  user += .05f;
  assert(cameraPitchAngle(1050,-650,.1f,user,true) > angle && user > limitUser);
  // The final eye contracts towards an unchanged target; no minimum distance
  // forces it through the floor. Homogeneous coordinates remain untouched.
  float cameraEye[4]={100,0,-100,1}, cameraTarget[4]={0,0,100,1};
  float floorHit[4]={50,0,0,1};
  assert(contractCamera(cameraEye,cameraTarget,floorHit,30));
  assert(cameraEye[2] > 0 && cameraEye[0] < 50 && cameraEye[3] == 1);
  assert(cameraTarget[2] == 100);
  float behind[4]={-10,0,120,1};
  assert(!contractCamera(cameraEye,cameraTarget,behind,30));
  settings.invertX = true;
  OrbitControls inverted;
  inverted.advance(1, {1, 0}, settings);
  assert(std::abs(inverted.advance(2, {1, 0}, settings) + yaw) < 1e-6);
  for (uintptr_t caller :
       {0x314164u, 0x3141e7u, 0x3145bbu, 0x3149d1u, 0x314b80u})
    assert(cameraPitchCall(caller));
  assert(!cameraPitchCall(0x1a22fdu) && !cameraPitchCall(0x314163u));
  for(int edge : {256,512,1024,2048}) assert(validShadowResolution(edge));
  assert(!validShadowResolution(0) && !validShadowResolution(777));
  assert(validAntiAliasing(0) && validAntiAliasing(2) && !validAntiAliasing(3));
  ModernSettings defaults;
  assert(!defaults.vrEnabled && defaults.vrScale == 0);
  assert(validVrScale(0) && validVrScale(1) && validVrScale(VrScaleFirstPerson) &&
         !validVrScale(3) && !validVrScale(-1));
  assert(defaults.vrSnapTurn && defaults.vrPalmHud == VrPalmLeft);
  assert(defaults.vrTurnSpeed == 120 && validVrTurnSpeed(120) && validVrTurnSpeed(45) &&
         !validVrTurnSpeed(100) && !validVrTurnSpeed(0));
  assert(validVrPalmHud(VrPalmOff) && validVrPalmHud(VrPalmLeft) &&
         validVrPalmHud(VrPalmRight) && !validVrPalmHud(3) && !validVrPalmHud(-1));
  assert(commandLineRequestsVr("game.exe -vr"));
  assert(commandLineRequestsVr("\"C:\\Games\\Gurumin A\\game.exe\" -VR -foo"));
  assert(commandLineRequestsVr("game.exe\t--vr"));
  assert(!commandLineRequestsVr("\"C:\\x -vr\\game.exe\" -foo"));
  assert(!commandLineRequestsVr("game.exe -vrx"));
  assert(!commandLineRequestsVr(nullptr) && !commandLineRequestsVr(""));
  // -novr / -flat play flat for one launch; -vr does not count as flat.
  assert(commandLineRequestsFlat("game.exe -novr") && commandLineRequestsFlat("game.exe /SKIP -Flat"));
  assert(!commandLineRequestsFlat("game.exe -vr") && !commandLineRequestsFlat("game.exe -flatter"));
  assert(!commandLineRequestsFlat("\"C:\\x -novr\\game.exe\"") && !commandLineRequestsFlat(nullptr));
  for (int scale : {100, 150, 200}) {
    assert(!useDesktopSupersampling(scale, vrRequested(true, "game.exe")));
    assert(!useDesktopSupersampling(scale, vrRequested(false, "game.exe -vr")));
    assert(useDesktopSupersampling(scale, vrRequested(true, "game.exe -novr")) == (scale > 100));
    assert(useDesktopSupersampling(scale, vrRequested(false, "game.exe")) == (scale > 100));
  }
  // VR default: explicit choice wins; absent, only a Steam Frame defaults on.
  assert(vrEnabledByDefault(-1, true) && !vrEnabledByDefault(-1, false));
  assert(!vrEnabledByDefault(0, true) && vrEnabledByDefault(1, false));
  // Camera distance: defaults, bounds and eye scaling along target->eye.
  assert(defaults.cameraDistance == 100 && !defaults.cameraStickZoom &&
         defaults.cameraWheelZoom == 1 && defaults.cameraZoomInKey == 0x21 &&
         defaults.cameraZoomOutKey == 0x22);
  assert(clampCameraDistance(10) == MinCameraDistance &&
         clampCameraDistance(999) == MaxCameraDistance && clampCameraDistance(150) == 150);
  float zEye[4] = {10, 0, 5, 1}, zTarget[4] = {0, 0, 1, 1};
  assert(zoomCamera(zEye, zTarget, 2));
  assert(zEye[0] == 20 && zEye[1] == 0 && zEye[2] == 9 && zEye[3] == 1);
  assert(!zoomCamera(zEye, zTarget, 0) && !zoomCamera(zEye, zTarget, NAN));
  float badEye[4] = {NAN, 0, 0, 1};
  assert(!zoomCamera(badEye, zTarget, 1.5f) && std::isnan(badEye[0]));
  CameraZoom zoomer;
  zoomer.reset(40);
  assert(zoomer.current == MinCameraDistance && zoomer.target == MinCameraDistance);
  zoomer.reset(100);
  zoomer.step(-10.f * 3); // three wheel notches closer
  assert(zoomer.target == 70.f && zoomer.current == 100.f);
  bool easing = zoomer.ease(1);
  assert(easing && zoomer.current < 100.f && zoomer.current > 70.f);
  for (int i = 0; i < 60 && zoomer.ease(1); ++i) {}
  assert(zoomer.current == 70.f && !zoomer.ease(1));
  zoomer.step(1000);
  assert(zoomer.target == MaxCameraDistance);
  zoomer.step(NAN);
  assert(zoomer.target == MaxCameraDistance);
  assert(std::abs(CameraZoom{}.scale() - 1.f) < 1e-6f);
  // Wheel: auto mode leaves the game's own wheel rotation alone unless Ctrl.
  assert(!wheelZooms(0, false, true));
  assert(wheelZooms(1, false, false) && !wheelZooms(1, true, false) && wheelZooms(1, true, true));
  assert(wheelZooms(2, true, false));
  // Stick zoom: up/down no longer tilts the camera, left/right still orbits.
  ModernSettings stickZoom;
  stickZoom.cameraStickZoom = true;
  OrbitControls level;
  level.advance(1, {1, 1}, stickZoom);
  float levelYaw = level.advance(2, {1, 1}, stickZoom);
  assert(level.pitch == 0 && levelYaw != 0);
  assert(!loweringOrbit({0, 1}, stickZoom) && !loweringOrbit({0, -1}, stickZoom));
  // Costume look: only an unlocked, present, non-structural look replaces the model.
  assert(validCostumeLook(-1) && validCostumeLook(0) && validCostumeLook(18));
  assert(validCostumeLook(14) && costumeModel(0, 14, 0x800, true) == 14);
  assert(validCostumeLook(19) && validCostumeLook(63) && costumeModel(0, 19, 0, true) == 19);
  assert(!validCostumeLook(6) && !validCostumeLook(64) &&
         !validCostumeLook(-2));
  assert(costumeModel(0, -1, ~0u, true) == 0);
  assert(costumeModel(0, 12, 0x200, true) == 12);
  assert(costumeModel(0, 12, 0x100, true) == 0);    // locked
  assert(costumeModel(0, 12, 0x200, false) == 0);   // model missing
  assert(costumeModel(6, 3, ~0u, true) == 6);       // Popon equipped
  assert(costumeModel(14, 3, ~0u, true) == 14);     // Samurai equipped
  assert(costumeModel(3, 6, ~0u, true) == 3);       // Popon look
  assert(costumeModel(3, 0, 0, true) == 0);
  assert(costumeModel(0, 7, 0, true) == 7 && costumeModel(0, 18, 0, true) == 18);  // all year
  assert(costumeModel(0, 13, 0x400, true) == 13 && costumeModel(0, 13, 0x800, true) == 0);
  assert(costumeModel(0, 17, 0x4000, true) == 17);
  assert(std::string(costumeModelFormat(11)) == "%sa1.it3" &&
         std::string(costumeModelFormat(12)) == "%sa2.it3" &&
         std::string(costumeModelFormat(3)) == "%s%d.it3");
  assert(costumeUnlockBit(10) == 0x20 && costumeUnlockBit(8) == 0x40 &&
         costumeUnlockBit(0) == 0 && costumeUnlockBit(15) == 0x1000);
  // Voice variant: the game's costume + helmet pairs and the PSP rules.
  assert(costumeVoiceVariant(1, 0x38, false) == 1 && costumeVoiceVariant(1, 0x39, false) == 0);
  assert(costumeVoiceVariant(3, 0x3d, false) == 5 && costumeVoiceVariant(0, 0x38, false) == 0);
  assert(costumeVoiceVariant(6, 0, false) == 6);
  assert(costumeVoiceVariant(13, 0x15, true) == 1 && costumeVoiceVariant(13, 0x15, false) == 0);
  assert(costumeVoiceVariant(13, 0x16, true) == 0 && costumeVoiceVariant(18, 0, true) == 1);
  assert(costumeVoiceVariant(8, 0, true) == 1 && costumeVoiceVariant(12, 0x30, true) == 1);
  assert(costumeVoiceVariant(11, 0x30, true) == 1 && costumeVoiceVariant(11, 0, true) == 0);
  assert(costumeVoiceVariant(7, 0x2f, true) == 1 && costumeVoiceVariant(15, 0x3e, true) == 1);
  assert(helmetRuleCostume(11, 0x30) == 0 && helmetRuleCostume(11, 0x3e) == 11 &&
         helmetRuleCostume(12, 0x30) == 12 && helmetRuleCostume(18, 0x3e) == 12 &&
         helmetRuleCostume(15, 0x3e) == 15);
  assert(!strcmp(costumeDisplayName(6), "Popon") && !strcmp(costumeDisplayName(17), "Witch Outfit") &&
         !strcmp(costumeDisplayName(99), "?"));
  assert(!costumeKnownLocked(15, -1) && costumeKnownLocked(13, 0x51ff) && !costumeKnownLocked(15, 0x51ff) &&
         !costumeKnownLocked(17, 0x51ff) && !costumeKnownLocked(7, 0) && !costumeKnownLocked(18, 0) &&
         costumeKnownLocked(1, 0) && !costumeKnownLocked(1, 1));
  assert(titleMap(0) && titleMap(1) && !titleMap(12));
  assert(validPspOutfitVoices(0) && validPspOutfitVoices(1) && validPspOutfitVoices(3) &&
         !validPspOutfitVoices(4) && !validPspOutfitVoices(-1));
  assert(pspVoiceFolder("psp voices english") == PspVoiceFolder::English &&
         pspVoiceFolder("PSP Voices Japanese") == PspVoiceFolder::Japanese &&
         pspVoiceFolder("PSP Voices") == PspVoiceFolder::None &&
         pspVoiceFolder("wav") == PspVoiceFolder::None);
  // Sharp text replays the rasterizer's layout (0x7a2790 / 0x7a3720).
  auto stored = [](unsigned code) { return code == 0x8261 ? 7 : 10; };
  auto ab = layoutGameText("\x82\x60\x82\x61", 0x0fff, 9, stored);
  assert(ab.width == 19 && ab.glyphs.size() == 2 && ab.glyphs[0].code == 0x8260 &&
         ab.glyphs[1].x == 11 && ab.glyphs[1].width == 7);
  auto ascii = layoutGameText("Ab", 0x0fff, 9, stored);
  assert(ascii.glyphs[0].code == 0x8260 && ascii.glyphs[1].code == 0x8282 && ascii.width == 22);
  auto digits = layoutGameText("12", 0x0fff, 9, stored);
  assert(digits.width == 18 && digits.glyphs[1].x == 9 && digits.glyphs[1].code == 0x8251 &&
         digits.glyphs[1].width == 9);
  auto gaps = layoutGameText("A_ A", 0x0fff, 9, stored);
  assert(gaps.glyphs.size() == 2 && gaps.glyphs[1].x == 11 + 1 + 6 && gaps.width == 29);
  bool cleared = false;
  for (auto &span : gaps.spans) cleared |= span.clear && span.x0 == 12 && span.x1 == 18;
  assert(cleared);
  auto tab = layoutGameText("As080A", 0x0fff, 9, stored);
  assert(tab.glyphs[1].x == 90 && tab.width == 101);
  auto colored = layoutGameText("A[15A!", 0x0fff, 9, stored);
  assert(colored.glyphs[0].color == 0x0fff && colored.glyphs[1].color == 15 &&
         colored.glyphs[2].code == 0x8149 && colored.glyphs[2].width == 10 && colored.width == 33);
  assert(layoutGameText("s", 0, 9, stored).glyphs[0].code == 0x8293);
  assert(textGlyphRecord(0x8141) == 0 && textGlyphRecord(0x8142) == 0x48 &&
         textGlyphRecord(0x8000) == 0x1c0 && textGlyphRecord(0x889f) == (0x889f - 0x8141) * 0x48 &&
         textGlyphRecord(0xe040) == 0x1c0);
  assert(argb4444To8888(0x0f80) == 0x00ff8800 && argb4444To8888(0xf000) == 0xff000000);
  assert(sharpTextCharacter(0xff21) == L'A' && sharpTextCharacter(0x3000) == L' ' &&
         sharpTextCharacter(0x2019) == L'\'' && sharpTextCharacter(0x3042) == 0x3042);
  {
    // One letter texel at (2,2) of a 5x5 line.
    std::vector<uint8_t> letter(25, 0);
    letter[2 * 5 + 2] = 255;
    auto outline = sharpTextEdgeAlpha(letter, 5, 5, SharpTextOutline, 1);
    assert(outline[1 * 5 + 1] == 255 && outline[3 * 5 + 3] == 255 && outline[0] == 0);
    auto shadow = sharpTextEdgeAlpha(letter, 5, 5, SharpTextShadow, 2);
    assert(shadow[4 * 5 + 4] == 255 && shadow[2 * 5 + 2] == 0);
    auto plain = sharpTextEdgeAlpha(letter, 5, 5, SharpTextPlain, 1);
    assert(std::count(plain.begin(), plain.end(), 0) == 25);
    assert(sharpTextOverEdge(0xffffff, 255, 255) == 0xffffffffu);
    assert(sharpTextOverEdge(0xffffff, 0, 255) == 0xff000000u);
    assert(sharpTextLineHasEdge(0xffffff) && sharpTextLineHasEdge(0xeeddbb) &&
           !sharpTextLineHasEdge(0xaa6622));
    assert(sharpTextOverEdge(0x123456, 0, 0) == 0x123456u);
    assert(validSharpTextEdge(2) && !validSharpTextEdge(3) && validSharpTextSize(110) &&
           !validSharpTextSize(105));
  }
  {
    int placeholders = 0;
    for (unsigned code = 0x8100; code < 0x8a00; ++code)
      placeholders += unicodePlaceholderCode(code);
    assert(placeholders == 628 && unicodePlaceholderCode(0x8540) && !unicodePlaceholderCode(0x857f) &&
           !unicodePlaceholderCode(0x84be) && !unicodePlaceholderCode(0x889f));
    assert(languageCharacterCode(0x8540) && languageCharacterCode(0x889f) &&
           languageCharacterCode(0x9ffc) && !languageCharacterCode(0x84be) &&
           !languageCharacterCode(0xe040) && !languageCharacterCode(0x8260));
    std::string error;
    auto map = parseUnicodeCharacters("\xef\xbb\xbf# test\r\n8540\t\xc3\xb1\r\n\n86A0\t\xe1\xba\xa1\n"
                                      "8260\tA\n8541\tab\n", error);
    assert(map.size() == 2 && map[0].code == 0x8540 && map[0].character == 0xf1 &&
           map[1].code == 0x86a0 && map[1].character == 0x1ea1 && error == "line 5: 8260\tA");
    size_t used = 0;
    assert(!decodeUtf8Character("\xc0\x80", 0, used) && !used);
  }
  {
    std::vector<OverlayChoice> choices{{1, "on"}, {0, "off"}, {7, "seven"}};
    assert(overlayChoiceIndex(choices, 7) == 2 && overlayChoiceIndex(choices, 99) == 0);
    assert(overlayNextValue(choices, 7, 1) == 1 && overlayNextValue(choices, 1, -1) == 7 &&
           overlayNextValue(choices, 0, 1) == 7);
    assert(overlayNextRow(0, -1, 5) == 4 && overlayNextRow(4, 1, 5) == 0 && overlayNextRow(2, 1, 0) == 0);
    HeldKey key;
    assert(overlayKeyFires(key, true, 1.0) && !overlayKeyFires(key, true, 1.2) &&
           overlayKeyFires(key, true, 1.41) && !overlayKeyFires(key, true, 1.5) &&
           overlayKeyFires(key, true, 1.54) && !overlayKeyFires(key, false, 1.6) &&
           overlayKeyFires(key, true, 1.61));
  }
  assert(sharpTextScale(1080, 16384) == 3 && sharpTextScale(2160, 16384) == 5 &&
         sharpTextScale(480, 16384) == 1 && sharpTextScale(4320, 4096) == 6 &&
         sharpTextScale(100, 0) == 1);
  assert(validSharpTextFont("MS PGothic") && !validSharpTextFont("") && !validSharpTextFont(nullptr) &&
         !validSharpTextFont("a\nb") && !validSharpTextFont("0123456789012345678901234567890123"));
  assert(sharpTextFontFile(L"MyFont.ttf") && sharpTextFontFile(L"A.OTF") &&
         sharpTextFontFile(L"set.TtC") && !sharpTextFontFile(L"readme.txt") &&
         !sharpTextFontFile(L".ttf") && !sharpTextFontFile(L"font.ttf.bak") &&
         !sharpTextFontFile(L"font.tt") && !sharpTextFontFile(nullptr));
  {
    auto fonts = orderSharpTextFonts(
        {"Zed", "@MS PGothic", "arial", "Localized Gothic", "Bitter", "Zed",
         "A Very Long Family Name That Will Not Fit"},
        {"MS PGothic", "Arial"}, "Custom Saved", {"Localized Gothic", "arial"});
    std::vector<std::string> expected{"MS PGothic", "Arial", "Bitter", "Zed", "Custom Saved"};
    assert(fonts == expected);
    assert(orderSharpTextFonts({"Bitter"}, {}, "bitter").size() == 1);
    assert(orderSharpTextFonts({}, {"MS PGothic"}, "MS PGothic").size() == 1);
  }
  assert(sharpTextCharacter(0xff21, true) == 0xff21);
  // Two touching boxes of 10+1 texels at scale 2 (span 44 px): natural
  // advances 20+20 stay as they are; a separate word starts at its own box.
  std::vector<TextGlyph> runGlyphs = {{0, 10, 0x8260, 0}, {11, 10, 0x8261, 0}, {40, 10, 0x8262, 0}};
  auto placed = placeSharpGlyphs(runGlyphs, {20, 20, 22}, 2);
  assert(placed[0] == 0 && placed[1] == 20 && placed[2] == 80);
  auto tight = placeSharpGlyphs({{4, 10, 0x8260, 0}}, {60}, 2); // too wide: k 0.8 from the box
  assert(tight[0] == 2);
  auto narrowStart = placeSharpGlyphs({{0, 10, 0x8260, 0}}, {10}, 2); // narrow: not spread
  assert(narrowStart[0] == 0);
  // Across a 6-texel space (12 px natural): boxes 0..10, 11..21, 28..38 span
  // 78 px; natural 20+20+12+20 = 72 keeps its spacing.
  std::vector<TextGlyph> spaced = {{0, 10, 0x8260, 0}, {11, 10, 0x8261, 0}, {28, 10, 0x8262, 0}};
  auto merged = placeSharpGlyphs(spaced, {20, 20, 20}, 2, 12);
  assert(merged[0] == 0 && merged[1] == 20 && merged[2] == 52);
  auto separate = placeSharpGlyphs(spaced, {20, 20, 20}, 2);
  assert(separate[2] == 56 && separate[1] == 20);
  ModernSettings textDefaults;
  assert(!textDefaults.sharpText && !strcmp(textDefaults.sharpTextFont, "MS PGothic"));
  {
    std::vector<uint8_t> plain{'A', 'B'};
    std::vector<uint8_t> manual{2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x0c, 'A', 'B', 0, 0, 0, 0};
    assert(gpackUnpack(manual.data(), manual.size()) == plain);
    std::vector<uint8_t> big(5000);
    for (size_t i = 0; i < big.size(); ++i) big[i] = uint8_t(i * 7);
    auto packed = gpackLiterals(big);
    assert(gpackUnpack(packed.data(), packed.size()) == big);
    assert(gpackUnpack(packed.data(), packed.size() - 3).empty());
    // A back-reference past the start of the block is refused.
    std::vector<uint8_t> badRef{4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x06, 9, 0, 0};
    assert(gpackUnpack(badRef.data(), badRef.size()).empty());
    // Model with one MAT4 chunk: two materials, a texture and a second (light map).
    std::vector<uint8_t> records(2 * 0x180, 0);
    strcpy(reinterpret_cast<char *>(&records[0x40]), "3DDATA\\Char02B2.iti");
    strcpy(reinterpret_cast<char *>(&records[0x180 + 0x40]), "mp_0101");
    strcpy(reinterpret_cast<char *>(&records[0x180 + 0x100]), "mp_0101L");
    auto mat = gpackLiterals(records);
    std::vector<uint8_t> model{'I', 'N', 'F', 'O', 4, 0, 0, 0, 1, 2, 3, 4, 'M', 'A', 'T', '4'};
    uint32_t size = uint32_t(8 + mat.size()), count = 2, packedSize = uint32_t(mat.size());
    model.insert(model.end(), reinterpret_cast<uint8_t *>(&size), reinterpret_cast<uint8_t *>(&size) + 4);
    model.insert(model.end(), reinterpret_cast<uint8_t *>(&count), reinterpret_cast<uint8_t *>(&count) + 4);
    model.insert(model.end(), reinterpret_cast<uint8_t *>(&packedSize), reinterpret_cast<uint8_t *>(&packedSize) + 4);
    model.insert(model.end(), mat.begin(), mat.end());
    std::vector<std::string> textureNames{"char02b2", "mp_0101", "mp_0101l"};
    assert(it3TextureNames(model) == textureNames);
    model.resize(model.size() - 10); // truncated chunk: no names, no crash
    assert(it3TextureNames(model).empty());
  }
  assert(textureKey("3ddata\\Char02B2.iti") == "char02b2" && textureKey("x/char02b2.iti.png") == "char02b2" &&
         textureKey("MP_0101.PNG") == "mp_0101" && textureKey("plain") == "plain");
  assert(replacementImageFile("a.PNG") && replacementImageFile("b.jpeg") && !replacementImageFile("c.txt") &&
         !replacementImageFile(".png.bak"));
  {
    std::vector<uint8_t> iti(12 + 4 + 3 + 2 * 2 * 3 * 2);
    uint32_t header[4] = {889, 2, 2, 3};
    memcpy(iti.data(), header, 16);
    uint32_t n2 = 0;
    memcpy(&iti[19], &n2, 4); // no second JPEG
    iti.resize(23 + 2 * 2 * 3 * 2);
    for (int i = 0; i < 12; ++i) { iti[23 + i] = uint8_t(10 + i); iti[35 + i] = 200; }
    auto img = decodeIti(iti);
    assert(img.ok() && img.width == 2 && img.height == 2 && img.rgb[0] == 10 && img.alpha.size() == 12 &&
           img.alpha[11] == 200);
    iti.resize(iti.size() - 1);
    assert(!decodeIti(iti).ok());
    std::vector<uint8_t> raw(12 + 3, 7);
    uint32_t h0[3] = {0, 1, 1};
    memcpy(raw.data(), h0, 12);
    assert(decodeIti(raw).ok() && decodeIti(raw).alpha.empty());
    uint32_t h666[3] = {666, 1, 1};
    memcpy(raw.data(), h666, 12);
    assert(!decodeIti(raw).ok() && decodeIti(raw).width == 1);
  }
  assert(textureGroup("char02b2", {}) == "Characters/Parin");
  assert(textureGroup("char02c1", {}) == "Characters/Fake Parin");
  assert(textureGroup("bs_001ar", {}) == "Bosses/Boss Sap" && textureGroup("bs_001b2", {}) == "Bosses/Armored Boss Sap");
  assert(textureGroup("en_001", {}) == "Enemies/Slime" && textureGroup("cf02_smile", {}) == "Characters/Parin");
  assert(textureGroup("black", {"bs_001"}) == "Bosses/Boss Sap");
  assert(textureGroup("black", {"bs_001", "h_kaban", "mp_0203"}) == "Shared");
  assert(textureGroup("black", {"mp_0101", "mp_0203"}) == "Maps/Shared");
  assert(textureGroup("black", {"mp_0101", "mp_0102"}) == "Maps/mp_01");
  assert(modelLabel("bs_001") == "bs_001 (Boss Sap)" && modelLabel("h_kaban") == "h_kaban");
  assert(textureGroup("mp_0101", {}) == "Maps/mp_01" && textureGroup("kabe1", {"mp_0203"}) == "Maps/mp_02");
  assert(textureGroup("gf_menu", {}) == "Interface" && textureGroup("lens04", {}) == "Effects" &&
         textureGroup("zzz", {}) == "Other" && textureGroup("tex", {"o_123"}) == "Objects");
  {
    std::vector<std::string> all{"b", "_export", "A", ".git"};
    assert((texturePackOrder("*", all) == std::vector<std::string>{"A", "b"}));
    assert((texturePackOrder("", all) == std::vector<std::string>{"A", "b"}));
    assert((texturePackOrder(" Mine , Other,Mine,_export", all) == std::vector<std::string>{"Mine", "Other"}));
  }
  assert(htmlEscape("<a&\"b\">") == "&lt;a&amp;&quot;b&quot;&gt;");
  {
    assert(replacementSizeAllowed(8192, 8192, 8192) && replacementSizeAllowed(1, 1, 2048));
    assert(!replacementSizeAllowed(8193, 16, 8192) && !replacementSizeAllowed(16, 16384, 8192));
    assert(!replacementSizeAllowed(0, 16, 8192) && !replacementSizeAllowed(16, 16, 0));
    // A header bigger than the limit is refused before any pixel memory.
    int w = 0, h = 0, pixelReads = 0;
    std::vector<uint8_t> bgra;
    auto header = [](unsigned width, unsigned height) {
      return [=](unsigned &w, unsigned &h) {
        w = width;
        h = height;
        return true;
      };
    };
    auto countReads = [&](std::vector<uint8_t> &) {
      ++pixelReads;
      return true;
    };
    assert(!readReplacementImage(8192, header(16384, 16384), countReads, w, h, bgra));
    assert(w == 16384 && h == 16384 && pixelReads == 0 && bgra.empty());
    assert(!readReplacementImage(8192, header(0xffffffffu, 4), countReads, w, h, bgra));
    assert(pixelReads == 0 && bgra.empty());
    // Within the limit: one buffer of w*h*4 bytes, filled by the reader.
    assert(readReplacementImage(8192, header(64, 32), countReads, w, h, bgra));
    assert(w == 64 && h == 32 && pixelReads == 1 && bgra.size() == 64 * 32 * 4);
    // A failed header or pixel read, and running out of memory, are failures.
    auto noHeader = [](unsigned &, unsigned &) { return false; };
    assert(!readReplacementImage(8192, noHeader, countReads, w, h, bgra) && pixelReads == 1);
    auto failRead = [](std::vector<uint8_t> &) { return false; };
    assert(!readReplacementImage(8192, header(4, 4), failRead, w, h, bgra));
    auto outOfMemory = [](std::vector<uint8_t> &) -> bool { throw std::bad_alloc(); };
    bgra.assign(16, 1);
    assert(!readReplacementImage(8192, header(4, 4), outOfMemory, w, h, bgra) && bgra.empty());
  }
  {
    auto script = parseAutotestScript("# comment\nwait 2\npress a\npress down 0.3\n"
                                      "hold lb rb 1\nstick 0.5 -1 2\nshot field_1\n"
                                      "until map mp_ 30\nuntil mode 1 5\nlog hello there \nquit\n");
    assert(script.error.empty() && script.steps.size() == 10);
    assert(script.steps[0].command == AutotestCommand::Wait && script.steps[0].seconds == 2 &&
           script.steps[0].line == 2);
    assert(script.steps[1].buttons == 1 && script.steps[1].seconds == .15);
    assert(script.steps[2].buttons == AutotestDown && script.steps[2].seconds == .3);
    assert(script.steps[3].command == AutotestCommand::Hold && script.steps[3].buttons == 0x30);
    assert(script.steps[4].command == AutotestCommand::Stick && script.steps[4].y == -1);
    assert(script.steps[5].text == "field_1");
    assert(script.steps[6].command == AutotestCommand::UntilMap && script.steps[6].text == "mp_");
    assert(script.steps[7].command == AutotestCommand::UntilMode && script.steps[7].mode == 1);
    assert(script.steps[8].text == "hello there" && script.steps[9].command == AutotestCommand::Quit);
    for (const char *bad : {"wait", "press", "press z", "hold a", "stick 2 0 1", "shot a/b",
                            "until mode x 3", "until map mp_", "jump"})
      assert(!parseAutotestScript(bad).error.empty() && parseAutotestScript(bad).steps.empty());
    assert(parseAutotestScript("wait 1\nfly\n").error == "line 2: unknown command");
    auto unicode = parseAutotestScript("unicode-menu").steps[0];
    assert(unicode.command == AutotestCommand::UnicodeMenu);
    for (const char *bad : {"unicode-menu extra", "wait inf", "stick nan 0 1",
                            "until mode 1.5 3", "until mode 1e15 3"})
      assert(!parseAutotestScript(bad).error.empty());

    auto press = parseAutotestScript("press a down").steps[0];
    auto held = autotestInputAt(press, .1), released = autotestInputAt(press, .2);
    assert(held.buttons == 1 && held.stick && held.y == -1 && held.x == 0);
    assert(!released.buttons && !released.stick && autotestStepLength(press) == .3);
  }
  ModernSettings textureDefaults;
  assert(textureDefaults.textures == 1 && !strcmp(textureDefaults.texturePacks, "*"));
  testModFiles();
  testMenuTranslation();
  testMenuTextShown();
  testFontRecord();
  testLauncherReset();
  testItemCaption();
  testTextScripts();
  testSpeedrun();
  testMutators();
}

static void testSpeedrun() {
  ModernSettings defaults;
  assert(defaults.speedrunTimer == SpeedrunTimerOff && defaults.speedrunSplits == SpeedrunSplitsClears);
  assert(validSpeedrunTimer(2) && !validSpeedrunTimer(3) && !validSpeedrunSplits(-1));
  // Start: the name entry's state leaves 1/2 for 10 or more, in mode 10 only.
  assert(nameConfirmed(10, 2, 10) && nameConfirmed(10, 1, 12));
  assert(!nameConfirmed(10, 10, 11) && !nameConfirmed(1, 2, 10) && !nameConfirmed(10, 2, 2));
  assert(finalVoiceLine("C:\\Games\\Gurumin\\wav\\d03_056_.itm"));
  assert(finalVoiceLine("mod/voices/D03_056_.ogg"));
  assert(!finalVoiceLine("wav\\d03_057_.itm") && !finalVoiceLine("d03_05") && !finalVoiceLine(nullptr));

  SpeedrunRun run;
  assert(run.state() == SpeedrunRun::State::Idle && run.elapsed(5) == 0);
  run.split("ignored", 1);
  run.start(10);
  run.split("Clear 1", 70.25);
  assert(run.running() && run.elapsed(100) == 90 && run.splits().size() == 1);
  run.finish(130);
  run.finish(140); // only once
  assert(run.state() == SpeedrunRun::State::Finished && run.elapsed(500) == 120);
  assert(run.splits().size() == 2 && run.splits()[1].name == "Credits");
  run.reset(); // a finished run stays
  assert(run.state() == SpeedrunRun::State::Finished);
  SpeedrunRun abandoned;
  abandoned.start(0);
  abandoned.split("Clear 1", 5);
  abandoned.reset();
  assert(abandoned.state() == SpeedrunRun::State::Idle && abandoned.splits().empty());

  assert(speedrunTime(9.55) == "0:09.5" && speedrunTime(3725.25) == "1:02:05.2");
  assert(speedrunTime(59.99) == "0:59.9" && speedrunTime(-1) == "0:00.0");
  assert(speedrunDelta(-1.25) == "-1.2" && speedrunDelta(0) == "+0.0" && speedrunDelta(65) == "+1:05.0");

  std::string text = writeSpeedrunSplits(run.splits());
  auto back = readSpeedrunSplits(text + "garbage line\r\nx\tbad\r\n");
  assert(back.size() == 2 && back[0].name == "Clear 1" && back[0].time == 60.25 && back[1].time == 120);
  assert(speedrunBeatsBest(run.splits(), {}));
  std::vector<SpeedrunSplit> slower = {{"Clear 1", 61}, {"Credits", 121}};
  std::vector<SpeedrunSplit> unfinished = {{"Clear 1", 10}};
  assert(speedrunBeatsBest(run.splits(), slower) && !speedrunBeatsBest(slower, run.splits()));
  assert(speedrunBeatsBest(run.splits(), unfinished) && !speedrunBeatsBest(unfinished, {}));
  double at;
  assert(speedrunBestAt(slower, 1, at) && at == 121 && !speedrunBestAt(slower, 2, at));
}

static void testMutators() {
  ModernSettings defaults;
  assert(defaults.parinSize == ParinSizeNormal && defaults.gravity == GravityNormal &&
         defaults.oneHitKills == 0 && defaults.damageTaken == DamageTakenNormal);
  assert(validParinSize(2) && !validParinSize(3) && !validGravity(-1) && validDamageTaken(2));
  assert(parinSizeScale(ParinSizeNormal) == 1 && parinSizeScale(ParinSizeTiny) < 1 &&
         parinSizeScale(ParinSizeGiant) > 1 && gravityScale(GravityNormal) == 1);
  // Normal gravity changes nothing.
  assert(risingSpeedWithGravity(10, 1) == 10 && fallingSpeedWithGravity(3, 1) == 3);
  // Half gravity gives back half of this frame's 2.8 while rising, nothing at the top.
  assert(std::fabs(risingSpeedWithGravity(10, .5f) - 11.4f) < 1e-4f);
  assert(risingSpeedWithGravity(0, .5f) == 0);
  // The ground reach rests at 1 and grows by 0.8 a frame in the air; at half
  // gravity by 0.4, never below the resting 1.
  assert(std::fabs(fallingSpeedWithGravity(1.8f, .5f) - 1.4f) < 1e-4f);
  assert(fallingSpeedWithGravity(1.2f, .25f) == 1 && fallingSpeedWithGravity(1, .25f) == 1);
  assert(damageTaken(3, DamageTakenNormal, 20) == 3 && damageTaken(3, DamageTakenDouble, 20) == 6);
  assert(damageTaken(3, DamageTakenOneHit, 20) == 20 && damageTaken(30, DamageTakenOneHit, 20) == 30);
  assert(damageTaken(0, DamageTakenOneHit, 20) == 0 && damageTaken(-1, DamageTakenDouble, 20) == -1);
}
