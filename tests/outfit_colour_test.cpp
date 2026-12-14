#include "outfit_colour_rules.hpp"
#include "settings.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>

using namespace gurumin;

static bool near(int a, int b) { return std::abs(a - b) <= 2; }

static void testPresets() {
  assert(!outfitColourChanges(outfitColourFor(OutfitColoursOriginal, 90, 50, 50)));
  for (int preset = 1; preset < OutfitColoursCustom; ++preset)
    assert(outfitColourChanges(outfitColourFor(preset, 0, 100, 100)));
  OutfitColour custom = outfitColourFor(OutfitColoursCustom, -90, 500, -5);
  assert(custom.hue == 270 && custom.saturation == 300 && custom.brightness == 0);
  assert(!outfitColourChanges(outfitColourFor(OutfitColoursCustom, 360, 100, 100)));
  assert(validOutfitColours(OutfitColoursCustom) && !validOutfitColours(11) && !validOutfitColours(-1));
  ModernSettings settings;
  assert(settings.outfitColours == OutfitColoursOriginal && settings.outfitSaturation == 100);
}

static void testTextureNames() {
  assert(parinOutfitTexture("char02b2") && parinOutfitTexture("char02bz") && parinOutfitTexture("char02f"));
  assert(parinOutfitTexture("char02s"));
  assert(!parinOutfitTexture("char02b1") && !parinOutfitTexture("char02bf")); // hair and skin, face
  assert(!parinOutfitTexture("cf02_01") && !parinOutfitTexture("char02c1") && !parinOutfitTexture("char02b"));
  assert(!parinOutfitTexture("char02k") && !parinOutfitTexture("char03b2"));
}

static void testPixels() {
  uint8_t red[3] = {0, 0, 255}; // blue, green, red
  recolourPixel(red, outfitColourFor(3, 0, 100, 100)); // 180 degrees: cyan
  assert(near(red[0], 255) && near(red[1], 255) && near(red[2], 0));

  uint8_t skin[3] = {170, 200, 245}; // light peach
  recolourPixel(skin, outfitColourFor(3, 0, 100, 100));
  assert(skin[0] == 170 && skin[1] == 200 && skin[2] == 245);

  uint8_t blue[3] = {200, 60, 30};
  recolourPixel(blue, outfitColourFor(9, 0, 100, 100)); // greyscale
  assert(blue[0] == blue[1] && blue[1] == blue[2]);

  uint8_t grey[3] = {128, 128, 128};
  recolourPixel(grey, outfitColourFor(1, 0, 100, 100)); // no hue to rotate
  assert(grey[0] == 128 && grey[1] == 128 && grey[2] == 128);

  uint8_t green[3] = {0, 200, 0};
  recolourPixel(green, outfitColourFor(8, 0, 100, 100)); // dark
  assert(green[1] < 200 && green[0] == 0 && green[2] == 0);
}

int main() {
  testPresets();
  testTextureNames();
  testPixels();
  puts("outfit colour tests passed");
}
