#pragma once
// Softer shadows: the game draws each character's shadow as a silhouette
// into one of ten targets (shadow0..9) and projects it onto the ground. When
// the game leaves a shadow target, the silhouette is scaled down to 512
// (soft) or 256 (softer) texels, blurred there with a separable 5-tap box
// filter and scaled back up with linear filtering, which gives soft edges at
// a small fixed cost whatever the shadow resolution.
namespace soft_shadows {
struct Blur {
  UINT edge = 0;
  IDirect3DTexture9 *small[2] = {};
};
static Blur blur;
static IDirect3DStateBlock9 *savedState;
static IDirect3DSurface9 *currentTarget;
static bool failed;
static unsigned blurred;

static void release() {
  for (auto *&texture : blur.small)
    if (texture) {
      texture->Release();
      texture = nullptr;
    }
  blur.edge = 0;
  if (savedState)
    savedState->Release();
  savedState = nullptr;
  currentTarget = nullptr;
}
// The blur size: 512 or 256 texels, never above the target's own edge.
static UINT blurEdge(UINT targetEdge) {
  UINT edge = modernSettings.shadowSoftness >= 2 ? 256 : 512;
  return std::min(edge, targetEdge);
}
static bool isShadowTarget(IDirect3DSurface9 *surface) {
  if (!surface)
    return false;
  for (int handle : shadowTargetHandles)
    if (handle >= 0 && shadowSurface(shadowResourceForHandle(handle)) == surface)
      return true;
  return false;
}
static bool prepare(IDirect3DDevice9 *device, const D3DSURFACE_DESC &target) {
  UINT edge = blurEdge(target.Width);
  if (blur.edge == edge && blur.small[0])
    return true;
  release();
  for (auto *&texture : blur.small)
    if (FAILED(device->CreateTexture(edge, edge, 1, D3DUSAGE_RENDERTARGET, target.Format,
                                     D3DPOOL_DEFAULT, &texture, nullptr))) {
      texture = nullptr;
      release();
      return false;
    }
  if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &savedState))) {
    savedState = nullptr;
    release();
    return false;
  }
  blur.edge = edge;
  return true;
}
// Five copies of `source`, `step` texels apart along x or y, each at 1/5
// strength, added into the bound target.
static void boxPass(IDirect3DDevice9 *device, IDirect3DTexture9 *source, UINT edge, bool vertical) {
  struct Vertex {
    float x, y, z, rhw, u, v;
  };
  float size = float(edge) - .5f, texel = 1.f / float(edge);
  device->SetTexture(0, source);
  for (int tap = -2; tap <= 2; ++tap) {
    float du = vertical ? 0 : tap * texel, dv = vertical ? tap * texel : 0;
    Vertex quad[4] = {{-.5f, -.5f, 0, 1, du, dv},
                      {size, -.5f, 0, 1, 1 + du, dv},
                      {-.5f, size, 0, 1, du, 1 + dv},
                      {size, size, 0, 1, 1 + du, 1 + dv}};
    drawUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
  }
}
static bool soften(IDirect3DDevice9 *device, IDirect3DSurface9 *target) {
  D3DSURFACE_DESC desc{};
  if (FAILED(target->GetDesc(&desc)) || !prepare(device, desc))
    return false;
  IDirect3DSurface9 *small[2] = {};
  for (int i = 0; i < 2; ++i)
    blur.small[i]->GetSurfaceLevel(0, &small[i]);
  bool ok = small[0] && small[1] &&
            SUCCEEDED(device->StretchRect(target, nullptr, small[0], nullptr, D3DTEXF_LINEAR));
  if (ok) {
    savedState->Capture();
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
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
    device->SetRenderState(D3DRS_TEXTUREFACTOR, 0x33333333); // 51/255 = 1/5 per tap
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TFACTOR);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_TFACTOR);
    device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    setSampler(device, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    setSampler(device, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    setSampler(device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    setSampler(device, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    setSampler(device, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    setSampler(device, 0, D3DSAMP_SRGBTEXTURE, FALSE);
    for (int pass = 0; pass < 2; ++pass) {
      setTarget(device, 0, small[1 - pass]);
      D3DVIEWPORT9 viewport{0, 0, blur.edge, blur.edge, 0, 1};
      setViewport(device, &viewport);
      clear(device, 0, nullptr, D3DCLEAR_TARGET, 0, 1, 0);
      boxPass(device, blur.small[pass], blur.edge, pass == 1);
    }
    savedState->Apply();
    ok = SUCCEEDED(device->StretchRect(small[0], nullptr, target, nullptr, D3DTEXF_LINEAR));
  }
  for (auto *surface : small)
    if (surface)
      surface->Release();
  return ok;
}
// From the SetRenderTarget hook: the game is leaving `currentTarget` for
// `next`, so a shadow it has just drawn is complete.
static void beforeTargetChange(IDirect3DDevice9 *device, DWORD index, IDirect3DSurface9 *next) {
  if (index != 0)
    return;
  IDirect3DSurface9 *leaving = currentTarget;
  currentTarget = next;
  if (!modernSettings.shadowSoftness || failed || leaving == next || !isShadowTarget(leaving))
    return;
  if (!soften(device, leaving)) {
    failed = true;
    log("Soft shadows: blur unavailable; shadows stay as drawn");
    return;
  }
  if (blurred++ == 0)
    log("Soft shadows: level %d, blurred at %u texels", modernSettings.shadowSoftness, blur.edge);
}
} // namespace soft_shadows
