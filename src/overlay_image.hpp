// Draws one of the mod's own images (the settings panel, the speedrun timer)
// over the finished frame, or into the VR HUD image.
#include <functional>

struct OverlayImage {
  IDirect3DTexture9 *texture = nullptr; // A8R8G8B8, straight alpha
  UINT width = 0, height = 0;
  float left = 0, top = 0; // pixel position on the target
};
// `prepare` gets the target's size and fills in the image to draw (false: draw
// nothing).
static bool drawOverlayImage(IDirect3DDevice9 *device, IDirect3DSurface9 *hud,
                             const std::function<bool(UINT, UINT, OverlayImage &)> &prepare) {
  IDirect3DSurface9 *target = hud, *previousTarget = nullptr;
  D3DSURFACE_DESC desc{};
  D3DVIEWPORT9 previousViewport{};
  if (target)
    target->AddRef();
  else if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &target)))
    return false;
  IDirect3DStateBlock9 *state = nullptr;
  OverlayImage image;
  bool ok = false;
  if (SUCCEEDED(target->GetDesc(&desc)) && prepare(desc.Width, desc.Height, image) && image.texture &&
      SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state)) &&
      SUCCEEDED(device->GetViewport(&previousViewport)) &&
      SUCCEEDED(device->GetRenderTarget(0, &previousTarget)) && SUCCEEDED(device->BeginScene())) {
    if (SUCCEEDED(setTarget(device, 0, target))) {
      D3DVIEWPORT9 viewport{0, 0, desc.Width, desc.Height, 0, 1};
      setViewport(device, &viewport);
      device->SetVertexShader(nullptr);
      device->SetPixelShader(nullptr);
      device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
      device->SetRenderState(D3DRS_ZENABLE, FALSE);
      device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
      device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
      device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
      device->SetRenderState(D3DRS_FOGENABLE, FALSE);
      device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
      device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
      device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
      device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
      device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
      device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
      if (hud) {
        // The OpenXR HUD image uses premultiplied RGB and coverage alpha.
        device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
        device->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_INVSRCALPHA);
        device->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);
      }
      device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
      device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
      device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
      device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
      device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
      device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
      device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
      device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
      device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
      setSampler(device, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
      setSampler(device, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
      setSampler(device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
      setSampler(device, 0, D3DSAMP_SRGBTEXTURE, FALSE);
      device->SetTexture(0, image.texture);
      struct Vertex {
        float x, y, z, rhw, u, v;
      };
      float left = image.left - .5f, top = image.top - .5f;
      float right = left + float(image.width), bottom = top + float(image.height);
      Vertex quad[4] = {{left, top, 0, 1, 0, 0},
                        {right, top, 0, 1, 1, 0},
                        {left, bottom, 0, 1, 0, 1},
                        {right, bottom, 0, 1, 1, 1}};
      ok = SUCCEEDED(drawUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex)));
    }
    device->EndScene();
    state->Apply();
    setTarget(device, 0, previousTarget);
    setViewport(device, &previousViewport);
    textures::refreshBinding(device);
  }
  if (previousTarget)
    previousTarget->Release();
  if (state)
    state->Release();
  target->Release();
  return ok;
}

// Both the world HUD and the cinema screen publish only a centred 4:3
// crop. Keep edge-aligned panels inside it. A tall panel must not be
// erased by the host when the lower HUD is routed to the palm.
static void drawProgressImage(IDirect3DDevice9 *device,
                              const std::function<bool(UINT, UINT, OverlayImage &)> &prepare) {
  auto hud = vrPassRan && vrHudRedirected ? vrImages.overlaySurface : nullptr;
  drawOverlayImage(device, hud, [&](UINT w, UINT h, OverlayImage &image) {
    UINT canvas = vrSession ? std::min(w, h * 4 / 3) : w;
    if (!prepare(canvas, h, image))
      return false;
    image.left += float((w - canvas) / 2);
    if (hud && image.top + image.height > h * vrPalmRect[1])
      vrPanelOverlapsPalm = true;
    return true;
  });
}

// Text drawn with GDI into an A8R8G8B8 texture: `paint` draws on a DIB of the
// texture's size, then every pixel gets `alpha` (the background is opaque).
static bool paintOverlayTexture(IDirect3DTexture9 *texture, UINT width, UINT height, BYTE alpha,
                                const std::function<void(HDC)> &paint) {
  HDC dc = CreateCompatibleDC(nullptr);
  BITMAPINFO info{};
  info.bmiHeader = {sizeof(BITMAPINFOHEADER), LONG(width), -LONG(height), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
  void *pixels = nullptr;
  HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0) : nullptr;
  bool ok = dc && bitmap && pixels;
  if (ok) {
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    paint(dc);
    GdiFlush();
    D3DLOCKED_RECT locked{};
    ok = SUCCEEDED(texture->LockRect(0, &locked, nullptr, 0));
    if (ok) {
      uint32_t alphaBits = uint32_t(alpha) << 24;
      for (UINT y = 0; y < height; ++y) {
        auto source = static_cast<const uint32_t *>(pixels) + size_t(y) * width;
        auto row = reinterpret_cast<uint32_t *>(static_cast<unsigned char *>(locked.pBits) +
                                                size_t(y) * locked.Pitch);
        for (UINT x = 0; x < width; ++x)
          row[x] = alphaBits | (source[x] & 0xffffff);
      }
      texture->UnlockRect(0);
    }
    SelectObject(dc, oldBitmap);
  }
  if (bitmap)
    DeleteObject(bitmap);
  if (dc)
    DeleteDC(dc);
  return ok;
}
