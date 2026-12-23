// HD movies: an .mmv made at 2x or 4x its original width and height plays at
// the original size on screen, with the extra detail. Same file format as the
// JP modding tools (gurumin-decomp tools/mmv_tool.py, docs/MOVIES_HD.md): the
// unused fourth bytes of palette entries 0, 1 and 2 hold 'H', 'D' and the
// scale. The game ignores those bytes.
//
// What the game does (EN addresses, decomp_en/include/mmv_player.h):
// - MmvPlayer::Open (0x7a8f90) loads the whole movie and takes its size from
//   the header (player +0x40/+0x42).
// - MmvPlayer::DrawToTexture (0x7a8ec0) copies the decoded frame into the
//   movie texture (created 1024x512), clipped to the texture's width and
//   height (+0x08/+0x0c).
// - The drawing code takes the movie size from the player for the size on
//   screen and divides it by 1024 and 512 for the texture coordinates.
//
// For an HD movie the player reports the original size, so every screen keeps
// its layout. While it plays, the movie texture is swapped for one `scale`
// times larger, so the game's texture coordinates cover the whole HD frame,
// and the frame is copied at its full size. Other movies and the DirectShow
// videos (VideoSurface::CopyTo 0x7a3f90) get the original texture back first.
namespace movies {
constexpr uintptr_t MmvOpen = 0x3a8f90, MmvDrawToTexture = 0x3a8ec0, MmvClose = 0x3a9860,
                    VideoCopyTo = 0x3a3f90;
constexpr int MovieTextureWidth = 1024, MovieTextureHeight = 512;

struct MovieTexture { // the start of the game's TextureObject
  IDirect3DTexture9 *texture;
  IDirect3DSurface9 *surface;
  int width, height;
};
static short &movieWidth(void *player) { return *reinterpret_cast<short *>(static_cast<char *>(player) + 0x40); }
static short &movieHeight(void *player) { return *reinterpret_cast<short *>(static_cast<char *>(player) + 0x42); }
static const unsigned char *movieMemory(void *player) {
  return *reinterpret_cast<unsigned char **>(static_cast<char *>(player) + 0x450);
}

using OpenFn = void(__thiscall *)(void *player, const char *path);
using DrawToTextureFn = int(__thiscall *)(void *player, MovieTexture *target, int secondPalette);
using CloseFn = void(__thiscall *)(void *player);
using CopyToFn = void(__thiscall *)(void *video, MovieTexture *target);
static OpenFn originalOpen;
static DrawToTextureFn originalDrawToTexture;
static CloseFn originalClose;
static CopyToFn originalCopyTo;

// The one HD movie playing (the game has one movie texture).
static struct {
  void *player;
  int width, height, scale;
} hdMovie;
// The movie texture while the HD texture is in it.
static struct {
  MovieTexture *target;
  IDirect3DTexture9 *original, *hd;
  int width, height;
} swapped;
static IDirect3DTexture9 *hdTextures[5]; // by scale (2 and 4), kept for the rest of the game

static int hdScale(const unsigned char *movie) {
  if (!movie || movie[9] != 'H' || movie[13] != 'D')
    return 1;
  return movie[17] == 2 || movie[17] == 4 ? movie[17] : 1;
}
static void restoreMovieTexture() {
  if (!swapped.target)
    return;
  // After a device reset the game has a new texture there: keep that one.
  if (swapped.target->texture == swapped.hd) {
    swapped.target->texture = swapped.original;
    swapped.target->width = swapped.width;
    swapped.target->height = swapped.height;
  }
  swapped.target = nullptr;
}
static IDirect3DTexture9 *hdTextureLike(IDirect3DTexture9 *original, int scale) {
  if (hdTextures[scale])
    return hdTextures[scale];
  D3DSURFACE_DESC desc;
  IDirect3DDevice9 *device = nullptr;
  if (FAILED(original->GetLevelDesc(0, &desc)) || FAILED(original->GetDevice(&device)))
    return nullptr;
  // The same pool as the game's (system memory): the renderer copies it into
  // a video-memory texture with UpdateTexture, which needs that source.
  HRESULT result = device->CreateTexture(MovieTextureWidth * scale, MovieTextureHeight * scale, 1,
                                         desc.Usage, desc.Format, desc.Pool, &hdTextures[scale], nullptr);
  device->Release();
  log("HD movies: texture %dx%d format %d pool %d -> %08lx", MovieTextureWidth * scale,
      MovieTextureHeight * scale, desc.Format, desc.Pool, result);
  if (FAILED(result))
    hdTextures[scale] = nullptr;
  return hdTextures[scale];
}
static bool swapInHdTexture(MovieTexture *target, int scale) {
  if (swapped.target == target && target->texture == swapped.hd)
    return true;
  restoreMovieTexture();
  if (!target->texture || target->width != MovieTextureWidth || target->height != MovieTextureHeight)
    return false;
  IDirect3DTexture9 *hd = hdTextureLike(target->texture, scale);
  if (!hd)
    return false;
  swapped = {target, target->texture, hd, target->width, target->height};
  target->texture = hd;
  target->width = MovieTextureWidth * scale;
  target->height = MovieTextureHeight * scale;
  return true;
}

static void __fastcall openHook(void *player, void *, const char *path) {
  originalOpen(player, path);
  if (hdMovie.player == player)
    hdMovie.player = nullptr;
  int scale = hdScale(movieMemory(player));
  if (scale == 1 || movieWidth(player) % scale || movieHeight(player) % scale)
    return;
  hdMovie = {player, movieWidth(player), movieHeight(player), scale};
  movieWidth(player) = short(hdMovie.width / scale);
  movieHeight(player) = short(hdMovie.height / scale);
  log("HD movies: %s is HD x%d (%dx%d)", path ? path : "?", scale, hdMovie.width, hdMovie.height);
}
static int __fastcall drawToTextureHook(void *player, void *, MovieTexture *target, int secondPalette) {
  if (hdMovie.player != player || !target) {
    restoreMovieTexture();
    return originalDrawToTexture(player, target, secondPalette);
  }
  // Without the HD texture (out of memory) the game's own texture shows the
  // part of the frame that fits. The frame is copied by its real width in any
  // case: with the reported one its rows would come apart.
  if (!swapInHdTexture(target, hdMovie.scale)) {
    restoreMovieTexture();
    static bool logged;
    if (!logged)
      log("HD movies: no texture for x%d; the movie is shown cropped", hdMovie.scale);
    logged = true;
  }
  short width = movieWidth(player), height = movieHeight(player);
  movieWidth(player) = short(hdMovie.width);
  movieHeight(player) = short(hdMovie.height);
  int result = originalDrawToTexture(player, target, secondPalette);
  movieWidth(player) = width;
  movieHeight(player) = height;
  return result;
}
static void __fastcall closeHook(void *player, void *) {
  if (hdMovie.player == player) {
    hdMovie.player = nullptr;
    restoreMovieTexture();
  }
  originalClose(player);
}
static void __fastcall copyToHook(void *video, void *, MovieTexture *target) {
  restoreMovieTexture();
  originalCopyTo(video, target);
}

// The first bytes of each function in the supported game.exe.
static bool codeMatches() {
  auto at = [](uintptr_t rva) { return reinterpret_cast<const unsigned char *>(gameAddress(rva)); };
  return !memcmp(at(MmvOpen), "\x55\x8b\xec\x6a\xff\x68", 6) &&
         !memcmp(at(MmvDrawToTexture), "\x55\x8b\xec\x53\x8b\xd9", 6) &&
         !memcmp(at(MmvClose), "\x56\x8b\xf1\x80\x7e\x4b\x00", 7) &&
         !memcmp(at(VideoCopyTo), "\x55\x8b\xec\x83\xec\x6c\x56\x8b\xf1", 9);
}
// The detours are __fastcall (this, unused edx, arguments...) to stand in for __thiscall.
template <class F> static MH_STATUS hookGame(uintptr_t rva, void *detour, F &original) {
  auto target = reinterpret_cast<void *>(gameAddress(rva));
  auto created = MH_CreateHook(target, detour, reinterpret_cast<void **>(&original));
  return created == MH_OK ? MH_EnableHook(target) : created;
}
static void install() {
  if (!codeMatches()) {
    log("HD movies: game code differs, support off");
    return;
  }
  auto open = hookGame(MmvOpen, reinterpret_cast<void *>(openHook), originalOpen);
  auto draw = hookGame(MmvDrawToTexture, reinterpret_cast<void *>(drawToTextureHook), originalDrawToTexture);
  auto close = hookGame(MmvClose, reinterpret_cast<void *>(closeHook), originalClose);
  auto copy = hookGame(VideoCopyTo, reinterpret_cast<void *>(copyToHook), originalCopyTo);
  log("HD movies: open=%d draw=%d close=%d video=%d", open, draw, close, copy);
}
} // namespace movies
