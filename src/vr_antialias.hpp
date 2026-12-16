#pragma once
#include "antialias.hpp"
#include <initializer_list>

namespace gurumin {
// At Present the two views occupy adjacent rectangles in a possibly padded
// texture. Draw both or fall back to the ordinary pair of StretchRect copies.
// Use the original target/viewport functions to bypass the game's HUD hooks.
template <class Target, class Viewport>
bool filterEyes(IDirect3DDevice9 *d, IDirect3DSurface9 *scene, IDirect3DSurface9 **eyes,
                UINT width, UINT height, int quality, SceneAA &aa, SceneAA::DrawUP draw,
                Target target, Viewport viewport) {
  if (!quality || !draw || !scene || !width || !height)
    return false;
  IDirect3DTexture9 *texture = nullptr;
  IDirect3DStateBlock9 *saved = nullptr;
  IDirect3DSurface9 *previous = nullptr;
  D3DVIEWPORT9 original{};
  D3DSURFACE_DESC desc{};
  bool ok = false;
  if (SUCCEEDED(scene->GetDesc(&desc)) && width <= desc.Width / 2 && height <= desc.Height &&
      SUCCEEDED(scene->GetContainer(__uuidof(IDirect3DTexture9), reinterpret_cast<void **>(&texture))) &&
      SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL, &saved)) &&
      SUCCEEDED(d->GetRenderTarget(0, &previous)) && SUCCEEDED(d->GetViewport(&original)) &&
      SUCCEEDED(d->BeginScene())) {
    d->SetVertexShader(nullptr);
    d->SetPixelShader(nullptr);
    d->SetFVF(0x4c4);
    for (auto state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_STENCILENABLE,
                       D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_FOGENABLE,
                       D3DRS_SCISSORTESTENABLE, D3DRS_SRGBWRITEENABLE, D3DRS_SPECULARENABLE})
      d->SetRenderState(state, FALSE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    d->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
    d->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    d->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    ok = SUCCEEDED(d->SetTexture(0, texture));
    D3DVIEWPORT9 vp{0, 0, width, height, 0, 1};
    struct Vertex {
      float x, y, z, rhw;
      DWORD diffuse, specular;
      float u, v, unused[6];
    };
    for (unsigned h = 0; ok && h < 2; ++h) {
      Vertex quad[4]{};
      for (unsigned i = 0; i < 4; ++i) {
        float x = float((i & 1) * width), y = float((i >> 1) * height);
        quad[i] = {x - .5f, y - .5f, 0, 1, 0xffffffff, 0,
                   (h * width + x) / desc.Width, y / desc.Height, {}};
      }
      ok = SUCCEEDED(target(d, 0, eyes[h])) && SUCCEEDED(viewport(d, &vp)) &&
           SUCCEEDED(aa.draw(d, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex), quality, draw)) &&
           aa.lastApplied() && SUCCEEDED(aa.lastRestoreResult());
    }
    ok = SUCCEEDED(d->EndScene()) && ok;
    saved->Apply();
    target(d, 0, previous);
    viewport(d, &original);
  }
  if (previous) previous->Release();
  if (saved) saved->Release();
  if (texture) texture->Release();
  return ok;
}
} // namespace gurumin
