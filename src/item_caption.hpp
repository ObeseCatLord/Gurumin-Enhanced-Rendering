// Item captions without scrolling. Item_DrawCaption (0x5cdf70) works out how
// many characters of the ability list fit from the back buffer width
// (0x908b0c), so at high resolutions the "Lv.N Effect:" line ran past its box
// and past the 640-texel text texture, and scrolled. On the status screen the
// whole list is drawn, wrapped onto more lines (item_caption_layout.hpp); the
// shop's caption scrolls as it does at 640x480.
#include "item_caption_layout.hpp"

namespace item_caption {
constexpr uintptr_t DrawCaptionRva = 0x1cdf70, DrawOutlinedRva = 0x390d10,
                    DrawStringRva = 0x3a2c60, TextWidthRva = 0x3a10e0,
                    BackBufferWidthRva = 0x508b0c;
constexpr int DescriptionY = 0x18c, EffectY = 0x1a2, EffectOffsetX = 0x88;
constexpr int NativeBackBufferWidth = 640, WholeListBackBufferWidth = 1 << 20;
// The status screen's description box in game pixels (measured at 1920x1080).
constexpr gurumin::CaptionBox StatusBox{389, 444, 469 - EffectOffsetX, 17, 0.8f, 0.6f, 0.05f};

using DrawCaptionFn = int(__cdecl *)(int item, float alpha, int x, int width);
using DrawOutlinedFn = int(__fastcall *)(void *renderer, void *, int x, int y, const char *text,
                                         int colour, float depth, float alpha, float scale);
using DrawStringFn = int(__fastcall *)(void *renderer, void *, int colour, int x, int y,
                                       const char *text, int size, int fixedAdvance);
using TextWidthFn = int(__fastcall *)(void *renderer, void *, const char *text, float scale);
static DrawCaptionFn drawCaption;
static DrawOutlinedFn drawOutlined;
static DrawStringFn drawString;

struct OutlinedText {
  int x = 0, y = 0, colour = 0;
  float depth = 0, alpha = 0, scale = 0;
  std::string text;
};
static bool inStatusCaption;
static bool descriptionHeld;
static OutlinedText description;
static void *descriptionRenderer;
static std::string abilityList; // what the game measured before the effect line

static int textWidth(void *renderer, const std::string &text, float scale) {
  auto width = reinterpret_cast<TextWidthFn>(gameAddress(TextWidthRva));
  return width(renderer, nullptr, text.c_str(), scale);
}
static void drawText(void *renderer, const OutlinedText &t) {
  drawOutlined(renderer, nullptr, t.x, t.y, t.text.c_str(), t.colour, t.depth, t.alpha, t.scale);
}
// The effect line with its abilities wrapped, and the held description above.
static void drawWrapped(void *renderer, OutlinedText effect) {
  std::string prefix, list = abilityList;
  if (!list.empty() && effect.text.size() >= list.size() &&
      effect.text.compare(effect.text.size() - list.size(), list.size(), list) == 0)
    prefix = effect.text.substr(0, effect.text.size() - list.size());
  else
    list = effect.text; // unexpected text: one ability, no prefix
  auto layout = gurumin::layoutCaption(
      prefix, gurumin::splitAbilities(list), StatusBox, float(DescriptionY), float(EffectY),
      [&](const std::string &text, float scale) { return textWidth(renderer, text, scale); });
  description.y = int(layout.descriptionY + 0.5f);
  drawText(renderer, description);
  int indent = textWidth(renderer, gurumin::prefixUpToTab(prefix), layout.scale);
  effect.scale = layout.scale;
  for (size_t i = 0; i < layout.effectLines.size(); ++i) {
    OutlinedText line = effect;
    line.text = layout.effectLines[i];
    line.x = effect.x + (i ? indent : 0);
    line.y = int(layout.firstEffectY + layout.effectSpacing * float(i) + 0.5f);
    drawText(renderer, line);
  }
}
static int __fastcall drawOutlinedHook(void *renderer, void *edx, int x, int y, const char *text,
                                       int colour, float depth, float alpha, float scale) {
  if (!inStatusCaption || !text)
    return drawOutlined(renderer, edx, x, y, text, colour, depth, alpha, scale);
  OutlinedText call{x, y, colour, depth, alpha, scale, text};
  if (y == DescriptionY && !descriptionHeld) {
    description = call;
    descriptionRenderer = renderer;
    descriptionHeld = true;
    return textWidth(renderer, call.text, scale);
  }
  if (y == EffectY && descriptionHeld) {
    descriptionHeld = false;
    drawWrapped(renderer, call);
    return textWidth(renderer, call.text, scale);
  }
  return drawOutlined(renderer, edx, x, y, text, colour, depth, alpha, scale);
}
static int __fastcall drawStringHook(void *renderer, void *edx, int colour, int x, int y,
                                     const char *text, int size, int fixedAdvance) {
  if (inStatusCaption && text && !colour && !x && !y)
    abilityList = text;
  return drawString(renderer, edx, colour, x, y, text, size, fixedAdvance);
}
static int __cdecl drawCaptionHook(int item, float alpha, int x, int width) {
  int &backBufferWidth = game<int>(BackBufferWidthRva);
  int savedWidth = backBufferWidth;
  bool statusScreen = x == 0 && width == 0;
  backBufferWidth = statusScreen ? WholeListBackBufferWidth : NativeBackBufferWidth;
  inStatusCaption = statusScreen;
  descriptionHeld = false;
  abilityList.clear();
  int result = drawCaption(item, alpha, x, width);
  inStatusCaption = false;
  backBufferWidth = savedWidth;
  if (descriptionHeld) { // not equipment: the description alone, as the game draws it
    descriptionHeld = false;
    drawText(descriptionRenderer, description);
  }
  return result;
}
template <class Fn>
static bool hook(uintptr_t rva, Fn replacement, Fn &original) {
  auto target = reinterpret_cast<void *>(gameAddress(rva));
  if (MH_CreateHook(target, reinterpret_cast<void *>(replacement),
                    reinterpret_cast<void **>(&original)) != MH_OK)
    return false;
  if (MH_EnableHook(target) == MH_OK)
    return true;
  MH_RemoveHook(target);
  return false;
}
static void install() {
  static bool installed;
  if (installed || !supported)
    return;
  installed = hook(DrawOutlinedRva, drawOutlinedHook, drawOutlined) &&
              hook(DrawStringRva, drawStringHook, drawString) &&
              hook(DrawCaptionRva, drawCaptionHook, drawCaption);
  log("Item captions without scrolling: %s", installed ? "on" : "hook failed");
}
} // namespace item_caption
