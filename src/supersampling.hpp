#pragma once
// Supersampling: the game renders at RenderScale percent of the window size
// (scene, HUD and text alike), and every frame is scaled down to the window
// through a second swap chain with a linear StretchRect, which at 200 % is an
// exact 2x2 box filter. Windowed and borderless only; exclusive fullscreen
// and VR keep the window size.
namespace supersampling {
static unsigned windowWidth, windowHeight; // 0 when off
static IDirect3DSwapChain9 *chain;
static IDirect3DSurface9 *resolved; // single-sample copy of a multisampled back buffer

static bool enabled() { return windowWidth && windowHeight; }
static void release() {
  if (chain)
    chain->Release();
  if (resolved)
    resolved->Release();
  chain = nullptr;
  resolved = nullptr;
}
// The size the game renders at for a window of `width` x `height`.
static gurumin::Resolution renderSize(gurumin::Resolution window) {
  int scale = modernSettings.renderScale;
  return {window.width * scale / 100, window.height * scale / 100};
}
static void createChain(IDirect3DDevice9 *device, const D3DPRESENT_PARAMETERS &game) {
  release();
  if (!enabled())
    return;
  if (!game.Windowed) {
    log("Supersampling: exclusive fullscreen; rendering at the window size");
    windowWidth = windowHeight = 0;
    return;
  }
  D3DPRESENT_PARAMETERS window = game;
  window.BackBufferWidth = windowWidth;
  window.BackBufferHeight = windowHeight;
  window.BackBufferCount = 1;
  window.MultiSampleType = D3DMULTISAMPLE_NONE;
  window.MultiSampleQuality = 0;
  window.SwapEffect = D3DSWAPEFFECT_DISCARD;
  window.EnableAutoDepthStencil = FALSE;
  window.Flags = 0;
  if (!window.hDeviceWindow)
    window.hDeviceWindow = gameWindow;
  HRESULT result = device->CreateAdditionalSwapChain(&window, &chain);
  log("Supersampling: %ux%u rendered, %ux%u shown, chain hr=%08lx", game.BackBufferWidth,
      game.BackBufferHeight, windowWidth, windowHeight, (unsigned long)result);
  if (FAILED(result))
    chain = nullptr;
}
// The finished back buffer scaled into `target` (any size).
static bool scaleBackBuffer(IDirect3DDevice9 *device, IDirect3DSurface9 *target) {
  IDirect3DSurface9 *back = nullptr;
  D3DSURFACE_DESC desc{};
  if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)))
    return false;
  bool ok = SUCCEEDED(back->GetDesc(&desc));
  IDirect3DSurface9 *source = back;
  if (ok && desc.MultiSampleType != D3DMULTISAMPLE_NONE) {
    if (!resolved &&
        FAILED(device->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE,
                                          0, FALSE, &resolved, nullptr)))
      resolved = nullptr;
    ok = resolved && SUCCEEDED(device->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE));
    source = resolved;
  }
  ok = ok && SUCCEEDED(device->StretchRect(source, nullptr, target, nullptr, D3DTEXF_LINEAR));
  back->Release();
  return ok;
}
// Present through the window-sized chain; the game's own Present otherwise.
template <class Present>
static HRESULT present(IDirect3DDevice9 *device, Present gamePresent) {
  if (!chain)
    return gamePresent();
  IDirect3DSurface9 *target = nullptr;
  bool scaled = SUCCEEDED(chain->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &target)) &&
                scaleBackBuffer(device, target);
  if (target)
    target->Release();
  if (!scaled) {
    static unsigned failures;
    if (failures++ < 5)
      log("Supersampling: scaling failed; presenting the game's frame");
    return gamePresent();
  }
  return chain->Present(nullptr, nullptr, nullptr, nullptr, 0);
}
} // namespace supersampling
