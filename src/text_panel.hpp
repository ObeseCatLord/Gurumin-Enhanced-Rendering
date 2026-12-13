// A small text panel drawn with GDI into a texture, for the mod's overlays
// (ghost race differences, collection tracker, play statistics). Each line has
// left and right text with their own colours; the first line can be large.
// The texture is redrawn only when the text changes.
#include <string>
#include <vector>

struct PanelLine {
  std::string left, right;
  COLORREF leftColor = RGB(235, 235, 235), rightColor = RGB(235, 235, 235);
};
constexpr COLORREF PanelGrey = RGB(170, 176, 190), PanelAhead = RGB(110, 220, 120),
                   PanelBehind = RGB(240, 110, 100), PanelGold = RGB(255, 214, 120);

class TextPanel {
public:
  // Lays the lines out for a target `targetHeight` pixels tall, `columns`
  // average characters wide. False when the texture cannot be made.
  bool update(IDirect3DDevice9 *device, UINT targetHeight, const std::vector<PanelLine> &lines,
              int columns, bool bigFirstLine) {
    int smallPixels = std::max(12, int(targetHeight / 50));
    int bigPixels = bigFirstLine ? std::max(16, int(targetHeight / 30)) : smallPixels;
    int margin = smallPixels / 2, lineGap = smallPixels / 4;
    UINT w = UINT(columns * smallPixels / 2 + margin * 2);
    UINT h = UINT(margin * 2);
    auto rowHeight = [&](size_t i) { return (i == 0 ? bigPixels : smallPixels) * 5 / 4; };
    for (size_t i = 0; i < lines.size(); ++i)
      h += UINT(rowHeight(i) + (i ? lineGap : 0));
    std::string key = std::to_string(columns) + (bigFirstLine ? "b" : "s");
    for (auto &line : lines)
      key += "|" + line.left + "\t" + line.right + "\t" + std::to_string(line.leftColor) + "," +
             std::to_string(line.rightColor);
    if (!texture_ || device_ != device || width_ != w || height_ != h) {
      release();
      if (FAILED(device->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture_,
                                       nullptr)))
        return false;
      device_ = device;
      width_ = w;
      height_ = h;
    }
    if (key == text_)
      return true;
    HFONT big = CreateFontA(-bigPixels, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                            CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
    HFONT small = CreateFontA(-smallPixels, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                              CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, "Segoe UI");
    bool ok = big && small && paintOverlayTexture(texture_, w, h, 0xc0, [&](HDC dc) {
      RECT all{0, 0, LONG(w), LONG(h)};
      HBRUSH brush = CreateSolidBrush(RGB(16, 18, 26));
      FillRect(dc, &all, brush);
      DeleteObject(brush);
      SetBkMode(dc, TRANSPARENT);
      HGDIOBJ oldFont = SelectObject(dc, small);
      int y = margin;
      for (size_t i = 0; i < lines.size(); ++i) {
        int pixels = rowHeight(i);
        if (i)
          y += lineGap;
        SelectObject(dc, i == 0 && bigFirstLine ? big : small);
        RECT row{margin, y, LONG(w) - margin, y + pixels};
        SetTextColor(dc, lines[i].leftColor);
        DrawTextA(dc, lines[i].left.c_str(), -1, &row,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        SetTextColor(dc, lines[i].rightColor);
        DrawTextA(dc, lines[i].right.c_str(), -1, &row,
                  DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        y += pixels;
      }
      SelectObject(dc, oldFont);
    });
    if (big)
      DeleteObject(big);
    if (small)
      DeleteObject(small);
    text_ = ok ? key : std::string();
    return ok;
  }
  // The panel as an overlay image at a pixel position on the target.
  OverlayImage at(float left, float top) const { return {texture_, width_, height_, left, top}; }
  UINT width() const { return width_; }
  UINT height() const { return height_; }
  void release() {
    if (texture_)
      texture_->Release();
    texture_ = nullptr;
    text_.clear();
  }

private:
  IDirect3DTexture9 *texture_ = nullptr;
  IDirect3DDevice9 *device_ = nullptr;
  UINT width_ = 0, height_ = 0;
  std::string text_;
};
