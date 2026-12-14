// The AVI movies (3ddata\op.avi, be.avi, ed.avi) are MPEG-4 Part 2 video. The
// game plays them through DirectShow (DShowStream::Open 0x7a2510: an
// AMMultiMediaStream that opens the file), so they needed an installed codec
// such as XviD or LAV. Windows has its own decoder for this video (the
// "Mpeg4s Decoder DMO"), but DirectShow only picks it for the tags it lists
// (XVID, DX50, MP4S, ...), and be.avi and ed.avi are tagged FMP4.
//
// Before the game's stream opens a movie, this adds that decoder to the
// stream's filter graph. DirectShow tries the filters already in a graph
// first, so every movie decodes with Windows' own decoder, at the original
// quality, with no codec installed.
#include <dshow.h>
#include <amstream.h>
#include <dmodshow.h>
#include <dmoreg.h>

namespace avi_decoder {
// CLSID_CMpeg4sDecMediaObject (mp4sdecd.dll)
constexpr CLSID WindowsMpeg4Decoder = {0x2a11bae2, 0xfe6e, 0x4249, {0x86, 0x4b, 0x9e, 0x9e, 0xd6, 0xe8, 0xdb, 0xc2}};
constexpr CLSID DmoWrapperFilter = {0x94297043, 0xbd82, 0x4dfd, {0xb0, 0xde, 0x81, 0x77, 0x73, 0x9c, 0x6d, 0x20}};
constexpr CLSID AmMultiMediaStream = {0x49c47ce5, 0x9ba4, 0x11d0, {0x82, 0x12, 0x00, 0xc0, 0x4f, 0xc3, 0x2c, 0x45}};
// IAMMultiMediaStream::OpenFile: IUnknown (3), IMultiMediaStream (9), then
// Initialize, GetFilterGraph, GetFilter, AddMediaStream, OpenFile.
constexpr int OpenFileSlot = 16;

using CoCreateInstanceFn = HRESULT(WINAPI *)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
using OpenFileFn = HRESULT(STDMETHODCALLTYPE *)(IAMMultiMediaStream *, LPCWSTR, DWORD);
static CoCreateInstanceFn originalCoCreateInstance;
static OpenFileFn originalOpenFile;
static bool openFileHooked;

static IBaseFilter *createWindowsMpeg4Decoder() {
  IBaseFilter *filter = nullptr;
  IDMOWrapperFilter *wrapper = nullptr;
  if (FAILED(CoCreateInstance(DmoWrapperFilter, nullptr, CLSCTX_INPROC_SERVER, IID_IBaseFilter,
                              reinterpret_cast<void **>(&filter))))
    return nullptr;
  bool ready = SUCCEEDED(filter->QueryInterface(IID_IDMOWrapperFilter, reinterpret_cast<void **>(&wrapper))) &&
               SUCCEEDED(wrapper->Init(WindowsMpeg4Decoder, DMOCATEGORY_VIDEO_DECODER));
  if (wrapper)
    wrapper->Release();
  if (!ready) {
    filter->Release();
    return nullptr;
  }
  return filter;
}
static std::string filterNames(IGraphBuilder *graph) {
  std::string names;
  IEnumFilters *filters = nullptr;
  IBaseFilter *filter = nullptr;
  if (FAILED(graph->EnumFilters(&filters)))
    return names;
  while (filters->Next(1, &filter, nullptr) == S_OK) {
    FILTER_INFO info = {};
    if (SUCCEEDED(filter->QueryFilterInfo(&info))) {
      char name[MAX_FILTER_NAME * 2];
      WideCharToMultiByte(CP_UTF8, 0, info.achName, -1, name, sizeof(name), nullptr, nullptr);
      names += names.empty() ? name : std::string(", ") + name;
      if (info.pGraph)
        info.pGraph->Release();
    }
    filter->Release();
  }
  filters->Release();
  return names;
}
static std::string decoderOutput(IBaseFilter *decoder) {
  char text[160] = "not connected";
  IEnumPins *pins = nullptr;
  IPin *pin = nullptr;
  if (!decoder || FAILED(decoder->EnumPins(&pins)))
    return text;
  while (pins->Next(1, &pin, nullptr) == S_OK) {
    PIN_DIRECTION direction;
    AM_MEDIA_TYPE type = {};
    if (SUCCEEDED(pin->QueryDirection(&direction)) && direction == PINDIR_OUTPUT &&
        SUCCEEDED(pin->ConnectionMediaType(&type))) {
      DWORD fourcc = type.subtype.Data1;
      int bits = 0, width = 0, height = 0;
      if (type.formattype == FORMAT_VideoInfo && type.pbFormat) {
        auto info = reinterpret_cast<VIDEOINFOHEADER *>(type.pbFormat);
        bits = info->bmiHeader.biBitCount;
        width = info->bmiHeader.biWidth;
        height = info->bmiHeader.biHeight;
      }
      snprintf(text, sizeof(text), "subtype %08lx (%.4s) %dx%d %d bits", fourcc,
               reinterpret_cast<const char *>(&fourcc), width, height, bits);
      if (type.pbFormat)
        CoTaskMemFree(type.pbFormat);
    }
    pin->Release();
  }
  pins->Release();
  return text;
}
static HRESULT STDMETHODCALLTYPE openFileWithWindowsDecoder(IAMMultiMediaStream *stream, LPCWSTR file,
                                                            DWORD flags) {
  IGraphBuilder *graph = nullptr;
  if (FAILED(stream->GetFilterGraph(&graph)) || !graph)
    return originalOpenFile(stream, file, flags);
  IBaseFilter *decoder = createWindowsMpeg4Decoder();
  HRESULT added = decoder ? graph->AddFilter(decoder, L"Windows MPEG-4 decoder") : E_FAIL;
  HRESULT opened = originalOpenFile(stream, file, flags);
  char name[MAX_PATH];
  WideCharToMultiByte(CP_UTF8, 0, file ? file : L"?", -1, name, sizeof(name), nullptr, nullptr);
  log("AVI movie %s: decoder added=%08lx, open=%08lx, filters: %s; decoder output: %s", name, added, opened,
      filterNames(graph).c_str(), decoderOutput(decoder).c_str());
  if (decoder)
    decoder->Release();
  graph->Release();
  return opened;
}
static void hookOpenFile(IAMMultiMediaStream *stream) {
  if (openFileHooked)
    return;
  openFileHooked = true;
  void *openFile = (*reinterpret_cast<void ***>(stream))[OpenFileSlot];
  auto init = MH_Initialize();
  auto created = init == MH_OK || init == MH_ERROR_ALREADY_INITIALIZED
      ? MH_CreateHook(openFile, reinterpret_cast<void *>(openFileWithWindowsDecoder),
                      reinterpret_cast<void **>(&originalOpenFile))
      : init;
  auto enabled = created == MH_OK ? MH_EnableHook(openFile) : created;
  log("AVI movies: Windows MPEG-4 decoder hook=%d", enabled);
}
static HRESULT WINAPI coCreateInstanceHook(REFCLSID clsid, LPUNKNOWN outer, DWORD context, REFIID iid,
                                           LPVOID *object) {
  HRESULT result = originalCoCreateInstance(clsid, outer, context, iid, object);
  IAMMultiMediaStream *stream = nullptr;
  if (SUCCEEDED(result) && !openFileHooked && IsEqualCLSID(clsid, AmMultiMediaStream) &&
      SUCCEEDED(static_cast<IUnknown *>(*object)->QueryInterface(IID_IAMMultiMediaStream,
                                                                 reinterpret_cast<void **>(&stream)))) {
    hookOpenFile(stream);
    stream->Release();
  }
  return result;
}
static void install() {
  void **slot = importSlot(gameBase, "CoCreateInstance", "ole32.dll");
  if (!slot) {
    log("AVI movies: CoCreateInstance import not found, Windows decoder not added");
    return;
  }
  originalCoCreateInstance = reinterpret_cast<CoCreateInstanceFn>(*slot);
  if (!replaceImport(slot, reinterpret_cast<void *>(coCreateInstanceHook)))
    log("AVI movies: cannot hook CoCreateInstance");
}

// PlayAVI decodes each frame into the movie texture (VideoSurface::CopyTo)
// but the EN game never draws that texture: the screen stays black and only
// the music plays. While a PlayAVI movie runs, the frame is drawn here over
// the whole screen, letterboxed, just before it is shown.
constexpr uintptr_t VideoStream = 0x974238, VideoWidth = 0x974258, VideoHeight = 0x97425c;
constexpr uintptr_t SceneMovieMode = 0x51f534, MovieTextureSlot = 0x508130, TextureTable = 0x198f6a0;
constexpr int SceneMovieModeAvi = 3, TextureEntrySize = 0x38;
static IDirect3DTexture9 *screenCopy;
static int screenCopyWidth, screenCopyHeight;

static bool aviPlaying() {
  return game<void *>(VideoStream) && game<int>(SceneMovieMode) == SceneMovieModeAvi &&
         game<int>(VideoWidth) > 0 && game<int>(VideoHeight) > 0;
}
static IDirect3DTexture9 *gameMovieTexture() {
  int slot = game<int>(MovieTextureSlot);
  if (slot < 0 || slot >= 1600)
    return nullptr;
  return *reinterpret_cast<IDirect3DTexture9 **>(gameAddress(TextureTable) + slot * TextureEntrySize);
}
// The game's texture is in system memory: copy the frame into a managed one.
static bool copyFrame(IDirect3DDevice9 *device, IDirect3DTexture9 *source, int width, int height) {
  D3DSURFACE_DESC desc;
  if (FAILED(source->GetLevelDesc(0, &desc)) || int(desc.Width) < width || int(desc.Height) < height)
    return false;
  if (screenCopy && (screenCopyWidth != width || screenCopyHeight != height)) {
    screenCopy->Release();
    screenCopy = nullptr;
  }
  if (!screenCopy) {
    if (FAILED(device->CreateTexture(width, height, 1, 0, desc.Format, D3DPOOL_MANAGED, &screenCopy, nullptr)))
      return false;
    screenCopyWidth = width;
    screenCopyHeight = height;
  }
  D3DLOCKED_RECT from, to;
  if (FAILED(source->LockRect(0, &from, nullptr, D3DLOCK_READONLY)))
    return false;
  bool copied = SUCCEEDED(screenCopy->LockRect(0, &to, nullptr, 0));
  if (copied) {
    int rowBytes = width * (desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8 ? 4 : 2);
    for (int y = 0; y < height; ++y)
      memcpy(static_cast<char *>(to.pBits) + y * to.Pitch, static_cast<char *>(from.pBits) + y * from.Pitch,
             rowBytes);
    screenCopy->UnlockRect(0);
  }
  source->UnlockRect(0);
  return copied;
}
static void drawFrame(IDirect3DDevice9 *device, IDirect3DSurface9 *back, const D3DSURFACE_DESC &screen) {
  setTarget(device, 0, back);
  D3DVIEWPORT9 viewport{0, 0, screen.Width, screen.Height, 0, 1};
  setViewport(device, &viewport);
  device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1, 0);
  device->SetVertexShader(nullptr);
  device->SetPixelShader(nullptr);
  device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
  device->SetRenderState(D3DRS_ZENABLE, FALSE);
  device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
  device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
  device->SetRenderState(D3DRS_FOGENABLE, FALSE);
  device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
  device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
  device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
  device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
  device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
  device->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
  device->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
  device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  setSampler(device, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
  setSampler(device, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
  setSampler(device, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  setSampler(device, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
  setSampler(device, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
  setSampler(device, 0, D3DSAMP_SRGBTEXTURE, FALSE);
  device->SetTexture(0, screenCopy);
  float scale = std::min(float(screen.Width) / screenCopyWidth, float(screen.Height) / screenCopyHeight);
  float width = screenCopyWidth * scale, height = screenCopyHeight * scale;
  float left = (screen.Width - width) / 2 - .5f, top = (screen.Height - height) / 2 - .5f;
  struct Vertex {
    float x, y, z, rhw, u, v;
  };
  Vertex quad[4] = {{left, top, 0, 1, 0, 0},
                    {left + width, top, 0, 1, 1, 0},
                    {left, top + height, 0, 1, 0, 1},
                    {left + width, top + height, 0, 1, 1, 1}};
  drawUP(device, D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
}
static void beforePresent(IDirect3DDevice9 *device) {
  if (!aviPlaying())
    return;
  IDirect3DTexture9 *movie = gameMovieTexture();
  IDirect3DSurface9 *back = nullptr, *previousTarget = nullptr;
  IDirect3DStateBlock9 *state = nullptr;
  D3DSURFACE_DESC screen{};
  if (movie && copyFrame(device, movie, game<int>(VideoWidth), game<int>(VideoHeight)) &&
      SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) && SUCCEEDED(back->GetDesc(&screen)) &&
      SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state)) &&
      SUCCEEDED(device->GetRenderTarget(0, &previousTarget)) && SUCCEEDED(device->BeginScene())) {
    drawFrame(device, back, screen);
    device->EndScene();
    state->Apply();
    setTarget(device, 0, previousTarget);
  }
  if (previousTarget)
    previousTarget->Release();
  if (state)
    state->Release();
  if (back)
    back->Release();
}
} // namespace avi_decoder
