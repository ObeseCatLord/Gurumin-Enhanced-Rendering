#pragma once
// Outfit colours (OutfitColours, OutfitHue, OutfitSaturation, OutfitBrightness):
// the pure part, unit tested in tests/outfit_colour_test.cpp. textures.hpp
// recolours Parin's costume textures as the game loads them.
// Her costume atlases also hold her skin (arms, legs), so skin-coloured pixels
// keep their colour; her face (char02bf, cf02_*) and hair (char02b1) are left
// out by name.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace gurumin {
struct OutfitColour {
  const char *name;
  int hue, saturation, brightness; // degrees; percent; percent
};
constexpr int OutfitColoursOriginal = 0, OutfitColoursCustom = 10;
inline const OutfitColour *outfitColourPresets() {
  static const OutfitColour presets[] = {
      {"Original", 0, 100, 100},     {"Rotate 60 degrees", 60, 100, 100},
      {"Rotate 120 degrees", 120, 100, 100}, {"Rotate 180 degrees", 180, 100, 100},
      {"Rotate 240 degrees", 240, 100, 100}, {"Rotate 300 degrees", 300, 100, 100},
      {"Pastel", 0, 55, 112},        {"Vivid", 0, 150, 100},
      {"Dark", 0, 110, 60},          {"Greyscale", 0, 0, 100},
  };
  return presets;
}
inline bool validOutfitColours(int preset) {
  return preset >= OutfitColoursOriginal && preset <= OutfitColoursCustom;
}
inline OutfitColour outfitColourFor(int preset, int hue, int saturation, int brightness) {
  if (preset == OutfitColoursCustom)
    return {"Custom", ((hue % 360) + 360) % 360, std::clamp(saturation, 0, 300),
            std::clamp(brightness, 0, 300)};
  return outfitColourPresets()[validOutfitColours(preset) ? preset : 0];
}
inline bool outfitColourChanges(const OutfitColour &colour) {
  return colour.hue % 360 != 0 || colour.saturation != 100 || colour.brightness != 100;
}

// Parin's costume textures (3ddata\char02b*.iti and the costume parts
// char02f..j, char02s), by texture key (lower case, no extension).
inline bool parinOutfitTexture(const std::string &key) {
  if (key == "char02b1" || key == "char02bf")
    return false;
  if (key.rfind("char02b", 0) == 0 && key.size() > 7)
    return true;
  return key.size() == 7 && key.rfind("char02", 0) == 0 && std::string("fghijs").find(key[6]) != std::string::npos;
}

struct Hsv {
  float h, s, v; // degrees, 0..1, 0..1
};
inline Hsv toHsv(float r, float g, float b) {
  float high = std::max({r, g, b}), low = std::min({r, g, b}), range = high - low;
  Hsv out{0, high > 0 ? range / high : 0, high};
  if (range > 0) {
    if (high == r)
      out.h = 60 * std::fmod((g - b) / range + 6, 6.f);
    else if (high == g)
      out.h = 60 * ((b - r) / range + 2);
    else
      out.h = 60 * ((r - g) / range + 4);
  }
  return out;
}
inline void fromHsv(const Hsv &in, float &r, float &g, float &b) {
  float c = in.v * in.s, h = std::fmod(in.h, 360.f) / 60, x = c * (1 - std::fabs(std::fmod(h, 2.f) - 1));
  float m = in.v - c;
  int sector = int(h) % 6;
  float rgb[6][3] = {{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}};
  r = rgb[sector][0] + m, g = rgb[sector][1] + m, b = rgb[sector][2] + m;
}
// Light peach: her skin in every costume atlas.
inline bool skinColour(const Hsv &c) {
  return c.h >= 5 && c.h <= 45 && c.s >= 0.06f && c.s <= 0.5f && c.v >= 0.55f;
}

// Recolours one pixel, blue first as the game's texture loader hands them.
inline void recolourPixel(uint8_t *bgr, const OutfitColour &colour) {
  Hsv c = toHsv(bgr[2] / 255.f, bgr[1] / 255.f, bgr[0] / 255.f);
  if (skinColour(c))
    return;
  c.h = std::fmod(c.h + float(colour.hue) + 360, 360.f);
  c.s = std::min(1.f, c.s * float(colour.saturation) / 100);
  c.v = std::min(1.f, c.v * float(colour.brightness) / 100);
  float r, g, b;
  fromHsv(c, r, g, b);
  auto byte = [](float f) { return uint8_t(std::lround(std::clamp(f, 0.f, 1.f) * 255)); };
  bgr[0] = byte(b), bgr[1] = byte(g), bgr[2] = byte(r);
}
} // namespace gurumin
