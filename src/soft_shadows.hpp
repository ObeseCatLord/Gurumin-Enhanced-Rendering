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
  failed = false;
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
static bool drawPass(IDirect3DDevice9 *device, IDirect3DTexture9 *source,
                     UINT width, UINT height, int radius, float du, float dv) {
  struct Vertex { float x, y, z, rhw, u, v; };
  float right = float(width) - .5f, bottom = float(height) - .5f;
  if (FAILED(device->SetTexture(0, source)))
    return false;
  for (int tap = -radius; tap <= radius; ++tap) {
    float u = tap * du, v = tap * dv;
    Vertex quad[4] = {{-.5f, -.5f, 0, 1, u, v},
                      {right, -.5f, 0, 1, 1 + u, v},
                      {-.5f, bottom, 0, 1, u, 1 + v},
                      {right, bottom, 0, 1, 1 + u, 1 + v}};
    if (FAILED(drawUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex))))
      return false;
  }
  return true;
}
static bool soften(IDirect3DDevice9 *device, IDirect3DSurface9 *target) {
  D3DSURFACE_DESC desc{};
  if (FAILED(target->GetDesc(&desc)) || !prepare(device, desc))
    return false;
  IDirect3DSurface9 *small[2] = {};
  IDirect3DTexture9 *source = nullptr;
  D3DVIEWPORT9 previousViewport{};
  bool ok = SUCCEEDED(target->GetContainer(__uuidof(IDirect3DTexture9),
                                          reinterpret_cast<void **>(&source))) &&
            SUCCEEDED(blur.small[0]->GetSurfaceLevel(0, &small[0])) &&
            SUCCEEDED(blur.small[1]->GetSurfaceLevel(0, &small[1])) &&
            SUCCEEDED(device->GetViewport(&previousViewport)) &&
            SUCCEEDED(savedState->Capture());
  if (ok) {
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
    // The game switches shadow targets inside its scene. Use ordinary draws
    // for down/upscaling, since native D3D9 forbids StretchRect there.
    auto redirect = [&](IDirect3DSurface9 *surface, UINT width, UINT height) {
      D3DVIEWPORT9 viewport{0, 0, width, height, 0, 1};
      return SUCCEEDED(device->SetTexture(0, nullptr)) &&
             SUCCEEDED(setTarget(device, 0, surface)) &&
             SUCCEEDED(setViewport(device, &viewport));
    };
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_TEXTUREFACTOR, 0xffffffff);
    ok = redirect(small[0], blur.edge, blur.edge) &&
         drawPass(device, source, blur.edge, blur.edge, 0, 0, 0);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_TEXTUREFACTOR, 0x33333333);
    float texel = 1.f / float(blur.edge);
    for (int pass = 0; ok && pass < 2; ++pass) {
      ok = redirect(small[1 - pass], blur.edge, blur.edge) &&
           SUCCEEDED(clear(device, 0, nullptr, D3DCLEAR_TARGET, 0, 1, 0)) &&
           drawPass(device, blur.small[pass], blur.edge, blur.edge, 2,
                    pass == 0 ? texel : 0, pass == 1 ? texel : 0);
    }
    if (ok) {
      device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
      device->SetRenderState(D3DRS_TEXTUREFACTOR, 0xffffffff);
      ok = redirect(target, desc.Width, desc.Height) &&
           drawPass(device, blur.small[0], desc.Width, desc.Height, 0, 0, 0);
    }
    device->SetTexture(0, nullptr);
    setTarget(device, 0, target);
    savedState->Apply();
    setViewport(device, &previousViewport);
    textures::refreshBinding(device);
  }
  if (source)
    source->Release();
  for (auto *surface : small)
    if (surface)
      surface->Release();
  return ok;
}
// The target currently bound to stage zero is complete when the game leaves it.
static void beforeTargetChange(IDirect3DDevice9 *device, DWORD index, IDirect3DSurface9 *next) {
  if (index != 0 || !modernSettings.shadowSoftness || failed)
    return;
  IDirect3DSurface9 *leaving = nullptr;
  if (FAILED(device->GetRenderTarget(0, &leaving)) || !leaving)
    return;
  if (leaving != next && isShadowTarget(leaving)) {
    if (soften(device, leaving)) {
      if (blurred++ == 0)
        log("Soft shadows: level %d, blurred at %u texels", modernSettings.shadowSoftness, blur.edge);
    } else {
      failed = true;
      log("Soft shadows: blur unavailable; shadows stay as drawn");
    }
  }
  leaving->Release();
}
} // namespace soft_shadows
