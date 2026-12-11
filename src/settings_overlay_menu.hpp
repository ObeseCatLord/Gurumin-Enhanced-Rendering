#pragma once
// The in-game settings overlay's menu logic (pure, unit tested).
#include <cstddef>
#include <vector>

namespace gurumin {
struct OverlayChoice {
  int value;
  const char *name;
};
// The position of `value` among `choices`; the first when it is not there.
inline size_t overlayChoiceIndex(const std::vector<OverlayChoice> &choices, int value) {
  for (size_t i = 0; i < choices.size(); ++i)
    if (choices[i].value == value)
      return i;
  return 0;
}
// The value one step left (-1) or right (+1) of `value`, wrapping around.
inline int overlayNextValue(const std::vector<OverlayChoice> &choices, int value, int step) {
  if (choices.empty())
    return value;
  int count = int(choices.size());
  int index = (int(overlayChoiceIndex(choices, value)) + step % count + count) % count;
  return choices[size_t(index)].value;
}
// The row one step up (-1) or down (+1), wrapping around.
inline int overlayNextRow(int row, int step, int rows) {
  return rows <= 0 ? 0 : ((row + step) % rows + rows) % rows;
}
// A held key or button fires when pressed, then after 0.4 s every 0.12 s.
struct HeldKey {
  bool down = false;
  double pressedAt = 0, firedAt = 0;
};
inline bool overlayKeyFires(HeldKey &key, bool down, double now) {
  if (!down) {
    key.down = false;
    return false;
  }
  if (!key.down) {
    key = {true, now, now};
    return true;
  }
  if (now - key.pressedAt >= .4 && now - key.firedAt >= .12) {
    key.firedAt = now;
    return true;
  }
  return false;
}
} // namespace gurumin
