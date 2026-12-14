// Build: g++ -std=c++17 -O1 tests/outfits_test.cpp -o build/outfits_test.exe
#include "../src/outfit_rules.hpp"
#include <cassert>
#include <cstdio>

using namespace gurumin;

static Outfit parse(const char *text, std::string &error) {
  error.clear();
  return parseOutfit(text, error);
}

static void testPspOutfits() {
  Outfit vampire = pspOutfit(13), samurai = pspOutfit(14), santa = pspOutfit(18);
  assert(vampire.number == 13 && vampire.unlock == 10 && !vampire.poponTool);
  assert(samurai.poponTool && std::string(samurai.toolModel) == "spscop2.it3" &&
         std::string(samurai.toolName) == "Samurai Sword");
  assert(santa.unlock == OutfitUnlockChristmas && santa.refusesHelmets);
  assert(pspOutfit(12).number == -1 && pspOutfit(19).number == -1);
  assert(outfitModelFile(vampire, "char02b") == "char02b13.it3");
  assert(outfitAvailable(vampire, 1u << 10, 0) && !outfitAvailable(vampire, 1u << 11, 0));
  assert(outfitAvailable(pspOutfit(17), 1u << 14, 0));
  assert(outfitAvailable(santa, 0, 1) && !outfitAvailable(santa, 0xffff, 0));
}

static void testCustomOutfit() {
  std::string error;
  Outfit outfit = parse("; a custom outfit\r\n"
                        "[Outfit]\r\n"
                        "Number = 21\r\n"
                        "Name = Pirate Coat\r\n"
                        "Model = pirate.it3\r\n"
                        "Tool = popon\r\n"
                        "ToolModel = cutlass.it3\r\n"
                        "ToolName = Old Cutlass\r\n"
                        "Helmets = no\r\n"
                        "VoiceHelmet = 0x2e\r\n"
                        "Voices = p00,p01,p02,p03,p04,p05,p06,p07,p08,p09,p10,p11,p12,p13,p14.itm\r\n",
                        error);
  assert(error.empty() && outfit.number == 21);
  assert(std::string(outfit.name) == "Pirate Coat" && std::string(outfit.model) == "pirate.it3");
  assert(outfit.poponTool && std::string(outfit.toolModel) == "cutlass.it3");
  assert(outfit.refusesHelmets && outfit.hasVoices && outfit.voiceHelmet == 0x2e);
  assert(std::string(outfit.voices[0]) == "p00" && std::string(outfit.voices[14]) == "p14");
  assert(outfit.unlock == OutfitUnlockAlways && outfitAvailable(outfit, 0, 0));
  assert(outfitModelFile(outfit, "char02b") == "pirate.it3");
  assert(outfitVoiceVariant(outfit, 0x2e, true) == 1 && outfitVoiceVariant(outfit, 0x15, true) == 0);
  assert(outfitVoiceVariant(outfit, 0x2e, false) == 0);
  assert(outfitGameText("Old Cutlass", false) == "Old\x81\x40" "Cutlass");
  assert(outfitGameText("Old Cutlass", true) == "old\x81\x40" "cutlass");

  Outfit plain = parse("[outfit]\nNumber=40\n", error);
  assert(plain.number == 40 && std::string(plain.name) == "Outfit 40");
  assert(outfitModelFile(plain, "char02b") == "char02b40.it3" && !plain.hasVoices);
  assert(outfitVoiceVariant(plain, 0, true) == 1);
}

static void testOverridesAndErrors() {
  std::string error;
  Outfit vampire = overridePspOutfit(parse("[Outfit]\nNumber=13\nName=Red Vampire\n", error));
  assert(vampire.unlock == 10 && std::string(vampire.name) == "Red Vampire");
  Outfit free = overridePspOutfit(parse("[Outfit]\nNumber=13\nUnlock=always\n", error));
  assert(free.unlock == OutfitUnlockAlways);
  assert(parse("[Outfit]\nNumber=13\nUnlock=15\n", error).unlock == 15);
  assert(parse("[Outfit]\nNumber=13\nUnlock=newyear\n", error).unlock == OutfitUnlockNewYear);

  const char *bad[] = {"[Outfit]\nName=No number\n",
                       "Number=20\n",
                       "[Outfit]\nNumber=12\n",
                       "[Outfit]\nNumber=64\n",
                       "[Outfit]\nNumber=twenty\n",
                       "[Outfit]\nNumber=20\nModel=..\\3ddata\\x.it3\n",
                       "[Outfit]\nNumber=20\nUnlock=16\n",
                       "[Outfit]\nNumber=20\nVoices=a,b,c\n",
                       "[Outfit]\nNumber=20\nVoices=a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p\n",
                       "[Outfit]\nNumber=20\nVoiceHelmet=helmet\n"};
  for (const char *text : bad) {
    Outfit outfit = parse(text, error);
    assert(outfit.number == -1 && !error.empty());
  }
  // Keys outside [Outfit] are not read.
  assert(parse("[Other]\nNumber=20\n[Outfit]\nNumber=21\n", error).number == 21);
}

int main() {
  testPspOutfits();
  testCustomOutfit();
  testOverridesAndErrors();
  puts("outfits_test passed");
  return 0;
}
