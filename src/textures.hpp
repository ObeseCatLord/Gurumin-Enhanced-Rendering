// HD texture packs: PNG files in textures\<pack>\ replace the game's .iti
// textures of the same name, at any size up to the GPU's limit. With export on,
// the game's textures are written to textures\_export\ as PNG, sorted by
// character, enemy, map or type, with index.html showing which models use each.
//
// Texture_LoadIti (EN 0x736f60, cdecl(path, flags, force)) reads
// 3ddata\<name>.iti, decodes it and hands RGB and alpha (3 bytes per pixel
// each, blue first) to TextureObject::Create (0x71c410, thiscall(w, h, rgb, alpha, flags)),
// which copies them and builds the D3D texture. The hooks note the name in the
// first and swap the pixels in the second.
#include "texture_pack.hpp"
#include <wincodec.h>
#include <atomic>
#include <mutex>
#include <thread>

namespace textures {
constexpr uintptr_t LoadItiRva = 0x336f60, CreateRva = 0x31c410, LimitWidthRva = 0x31c41e,
                    LimitHeightRva = 0x31c432, UploadRva = 0x37d950, DeviceCopyRva = 0x3a11e0,
                    NewHandleRva = 0x3a1080, BoundA = 0x1de47ec, BoundB = 0x1de47f0,
                    Device = 0x1da3540;
using LoadItiFn = int(__cdecl *)(const char *, int, int);
using CreateFn = unsigned(__thiscall *)(void *, int, int, const uint8_t *, const uint8_t *, int);
// 0x77d950: thiscall(w, h, bgr, alpha) builds the system-memory texture
// (R5G6B5, or A4R4G4B4 with alpha, one level); 0x7a11e0(handle, texture, w, h,
// opaque) makes the device copy on first use, in the same 16-bit format.
using UploadFn = bool(__thiscall *)(int *, int, int, const uint8_t *, const uint8_t *);
using DeviceCopyFn = IDirect3DTexture9 *(__cdecl *)(int, IDirect3DTexture9 *, int, int, int);
static LoadItiFn loadIti;
static CreateFn create;
static UploadFn upload;
static DeviceCopyFn deviceCopy;
static thread_local bool upgradeUpload;               // next upload is an HD texture
static thread_local D3DFORMAT copyFormat = D3DFMT_UNKNOWN; // device copy of one
static thread_local UINT copyLevels;
static unsigned upgraded;
static bool installed, uploadHooked;
static int maxTextureSize = 2048;
static std::wstring gameFolder, texturesFolder, exportFolder;
static std::map<std::string, std::pair<std::wstring, std::string>> replacements; // key -> file, pack
static thread_local std::string loading;  // texture Texture_LoadIti is reading
static thread_local bool created;         // its Create call was handled
static unsigned replaced, failed;

static std::wstring widen(const std::string &s) {
  int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
  std::wstring w(n > 0 ? n - 1 : 0, L'\0');
  if (n > 1)
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, &w[0], n);
  return w;
}
static std::string narrow(const std::wstring &w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
  std::string s(n > 0 ? n - 1 : 0, '\0');
  if (n > 1)
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
  return s;
}
static void makeFolders(const std::wstring &path) {
  for (size_t i = 3; i < path.size(); ++i)
    if (path[i] == L'\\')
      CreateDirectoryW(path.substr(0, i).c_str(), nullptr);
  CreateDirectoryW(path.c_str(), nullptr);
}
static IWICImagingFactory *imaging() {
  static thread_local IWICImagingFactory *factory;
  if (!factory) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, reinterpret_cast<void **>(&factory))))
      factory = nullptr;
  }
  return factory;
}
// PNG/JPEG -> top-down BGRA. Images larger than `limit` on either side are
// refused from their header, before any pixel memory is allocated.
static bool readImage(const std::wstring &path, int limit, int &w, int &h,
                      std::vector<uint8_t> &bgra) {
  auto factory = imaging();
  if (!factory)
    return false;
  IWICBitmapDecoder *decoder = nullptr;
  IWICBitmapFrameDecode *frame = nullptr;
  IWICFormatConverter *converter = nullptr;
  bool opened = SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                             WICDecodeMetadataCacheOnDemand, &decoder)) &&
                SUCCEEDED(decoder->GetFrame(0, &frame)) &&
                SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
                SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA,
                                                WICBitmapDitherTypeNone, nullptr, 0,
                                                WICBitmapPaletteTypeCustom));
  auto readSize = [&](unsigned &width, unsigned &height) {
    UINT wicWidth = 0, wicHeight = 0;
    bool ok = opened && SUCCEEDED(converter->GetSize(&wicWidth, &wicHeight));
    width = wicWidth;
    height = wicHeight;
    return ok;
  };
  auto readPixels = [&](std::vector<uint8_t> &pixels) {
    UINT stride = UINT(w) * 4;
    return SUCCEEDED(converter->CopyPixels(nullptr, stride, UINT(pixels.size()), pixels.data()));
  };
  bool ok = gurumin::readReplacementImage(limit, readSize, readPixels, w, h, bgra);
  if (converter)
    converter->Release();
  if (frame)
    frame->Release();
  if (decoder)
    decoder->Release();
  return ok;
}
// `bgr`: the game's 3-byte pixels, blue first (0x77d950 packs byte 2 as red).
static bool writePng(const std::wstring &path, int w, int h, const uint8_t *bgr,
                     const uint8_t *alpha) {
  auto factory = imaging();
  if (!factory)
    return false;
  std::vector<uint8_t> bgra(size_t(w) * h * 4);
  for (size_t i = 0, n = size_t(w) * h; i < n; ++i) {
    bgra[i * 4] = bgr[i * 3];
    bgra[i * 4 + 1] = bgr[i * 3 + 1];
    bgra[i * 4 + 2] = bgr[i * 3 + 2];
    bgra[i * 4 + 3] = alpha ? alpha[i * 3] : 255;
  }
  std::wstring temp = path + L".tmp";
  IWICStream *stream = nullptr;
  IWICBitmapEncoder *encoder = nullptr;
  IWICBitmapFrameEncode *frame = nullptr;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  bool ok = SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromFilename(temp.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
            SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
            SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
            SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(w, h)) &&
            SUCCEEDED(frame->SetPixelFormat(&format)) &&
            IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA) &&
            SUCCEEDED(frame->WritePixels(h, w * 4, UINT(bgra.size()), bgra.data())) &&
            SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
  if (frame)
    frame->Release();
  if (encoder)
    encoder->Release();
  if (stream)
    stream->Release();
  ok = ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
  if (!ok)
    DeleteFileW(temp.c_str());
  return ok;
}
static std::vector<uint8_t> readFile(const std::wstring &path) {
  std::vector<uint8_t> data;
  HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE)
    return data;
  LARGE_INTEGER size{};
  if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (256 << 20)) {
    data.resize(size_t(size.QuadPart));
    DWORD read = 0;
    if (!ReadFile(file, data.data(), DWORD(data.size()), &read, nullptr) || read != data.size())
      data.clear();
  }
  CloseHandle(file);
  return data;
}
template <class F> static void eachFile(const std::wstring &folder, F &&visit, int depth = 0) {
  WIN32_FIND_DATAW entry;
  HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &entry);
  if (find == INVALID_HANDLE_VALUE)
    return;
  do {
    std::wstring name = entry.cFileName;
    if (name == L"." || name == L"..")
      continue;
    if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (depth < 8 && name[0] != L'.')
        eachFile(folder + L"\\" + name, visit, depth + 1);
    } else
      visit(folder, name);
  } while (FindNextFileW(find, &entry));
  FindClose(find);
}

// --- Export ----------------------------------------------------------------
struct Entry {
  int width = 0, height = 0, type = -1;
  std::vector<std::string> models;
  std::string group, file; // file: relative to the export folder, "" if not yet written
};
static std::mutex exportLock;
static std::map<std::string, Entry> entries;
static std::atomic<bool> exportDone{false};
static bool indexDirty;
// Textures the game decoded before the export knew them: written afterwards.
struct Capture {
  int width = 0, height = 0;
  std::vector<uint8_t> rgb, alpha;
};
static std::map<std::string, Capture> captures;
static bool writeLoaded(const std::string &, int, int, const uint8_t *, const uint8_t *);

static void writeIndex() {
  std::string html =
      "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Gurumin textures</title><style>"
      "body{font-family:Segoe UI,Arial,sans-serif;background:#1d1d22;color:#ddd;margin:16px}"
      "h2{border-bottom:1px solid #555;margin-top:28px}a{color:#9cf}"
      ".grid{display:flex;flex-wrap:wrap;gap:10px}.t{width:190px;background:#2a2a31;padding:6px;"
      "border-radius:6px;font-size:12px;word-wrap:break-word}.t img{width:178px;height:178px;"
      "object-fit:contain;background:repeating-conic-gradient(#555 0 25%,#444 0 50%) 0 0/16px 16px}"
      ".n{font-weight:bold;font-size:13px;color:#fff}.m{color:#aaa}.w{color:#e9b04d}"
      "#q{font-size:15px;padding:5px;width:320px}</style></head><body>"
      "<h1>Gurumin textures</h1><p>To replace a texture, save a PNG with the same file name (for example "
      "<b>char02b2.png</b>) anywhere inside <b>textures\\&lt;your pack name&gt;\\</b> next to the game. "
      "It may be larger than the original (2x, 4x, ...); keep the proportions. "
      "Folders here only sort the textures; the name alone decides what is replaced.</p>"
      "<p><input id=\"q\" placeholder=\"Filter by texture, model or character\" "
      "oninput=\"for(const t of document.querySelectorAll('.t'))t.style.display="
      "t.textContent.toLowerCase().includes(this.value.toLowerCase())?'':'none'\"></p>";
  std::map<std::string, std::vector<const std::pair<const std::string, Entry> *>> groups;
  for (auto &e : entries)
    groups[e.second.group].push_back(&e);
  auto title = [](std::string g) {
    for (size_t i; (i = g.find('/')) != std::string::npos;)
      g.replace(i, 1, " \xe2\x80\xba ");
    return gurumin::htmlEscape(g);
  };
  html += "<p>";
  int anchor = 0;
  for (auto &g : groups)
    html += "<a href=\"#g" + std::to_string(anchor++) + "\">" + title(g.first) + "</a> (" +
            std::to_string(g.second.size()) + ") &nbsp; ";
  html += "</p>";
  anchor = 0;
  for (auto &g : groups) {
    html += "<h2 id=\"g" + std::to_string(anchor++) + "\">" + title(g.first) + " (" +
            std::to_string(g.second.size()) + ")</h2><div class=\"grid\">";
    for (auto *e : g.second) {
      const Entry &t = e->second;
      std::string file = t.file;
      for (char &c : file)
        if (c == '\\')
          c = '/';
      html += "<div class=\"t\">";
      if (!file.empty())
        html += "<a href=\"" + gurumin::htmlEscape(file) + "\"><img loading=\"lazy\" src=\"" +
                gurumin::htmlEscape(file) + "\"></a>";
      html += "<div class=\"n\">" + gurumin::htmlEscape(e->first) + ".png</div><div>" +
              std::to_string(t.width) + " x " + std::to_string(t.height) + "</div>";
      if (file.empty())
        html += "<div class=\"w\">Packed texture: exported when the game first shows it.</div>";
      if (!t.models.empty()) {
        html += "<div class=\"m\">Used by: ";
        for (size_t i = 0; i < t.models.size(); ++i)
          html += (i ? ", " : "") + gurumin::htmlEscape(gurumin::modelLabel(t.models[i]));
        html += "</div>";
      }
      html += "</div>";
    }
    html += "</div>";
  }
  html += "</body></html>\n";
  std::string tsv = "texture\tfolder\twidth\theight\tfile\tused_by_models\n";
  for (auto &e : entries) {
    tsv += e.first + "\t" + e.second.group + "\t" + std::to_string(e.second.width) + "\t" +
           std::to_string(e.second.height) + "\t" + e.second.file + "\t";
    for (size_t i = 0; i < e.second.models.size(); ++i)
      tsv += (i ? "," : "") + e.second.models[i];
    tsv += "\n";
  }
  for (auto [name, text] : {std::pair<const wchar_t *, std::string *>{L"index.html", &html},
                            {L"textures.tsv", &tsv}}) {
    std::wstring path = exportFolder + L"\\" + name;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
      DWORD written;
      WriteFile(file, text->data(), DWORD(text->size()), &written, nullptr);
      CloseHandle(file);
    }
  }
  indexDirty = false;
}
static std::wstring exportPath(const std::string &key, const Entry &e) {
  std::string group = e.group;
  for (char &c : group)
    if (c == '/')
      c = '\\';
  return widen(group) + L"\\" + widen(key) + L".png";
}
static void exportAll() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  std::wstring data = gameFolder + L"3ddata";
  std::map<std::string, std::set<std::string>> users;
  std::map<std::string, std::wstring> textureFiles;
  unsigned models = 0;
  eachFile(data, [&](const std::wstring &folder, const std::wstring &name) {
    std::string key = gurumin::textureKey(narrow(name));
    std::wstring lower = name;
    for (auto &c : lower)
      c = wchar_t(towlower(c));
    if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, L".it3") == 0) {
      ++models;
      for (auto &t : gurumin::it3TextureNames(readFile(folder + L"\\" + name)))
        users[t].insert(key);
    } else if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, L".iti") == 0)
      textureFiles[key] = folder + L"\\" + name;
  });
  {
    std::lock_guard<std::mutex> guard(exportLock);
    for (auto &t : textureFiles) {
      Entry &e = entries[t.first];
      e.models.assign(users[t.first].begin(), users[t.first].end());
      e.group = gurumin::textureGroup(t.first, e.models);
    }
  }
  unsigned written = 0, kept = 0, packed = 0;
  for (auto &t : textureFiles) {
    auto img = gurumin::decodeIti(readFile(t.second));
    std::lock_guard<std::mutex> guard(exportLock);
    Entry &e = entries[t.first];
    e.type = img.type;
    if (img.width > 0) {
      e.width = img.width;
      e.height = img.height;
    }
    if (!e.file.empty())
      continue; // captured in game meanwhile
    if (!img.ok()) {
      ++packed;
      continue;
    }
    std::wstring relative = exportPath(t.first, e), path = exportFolder + L"\\" + relative;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
      ++kept;
    else {
      makeFolders(path.substr(0, path.find_last_of(L'\\')));
      if (!writePng(path, img.width, img.height, img.rgb.data(),
                    img.alpha.empty() ? nullptr : img.alpha.data()))
        continue;
      ++written;
    }
    e.file = narrow(relative);
  }
  std::lock_guard<std::mutex> guard(exportLock);
  for (auto &c : captures)
    if (!entries[c.first].group.empty())
      writeLoaded(c.first, c.second.width, c.second.height, c.second.rgb.data(),
                  c.second.alpha.empty() ? nullptr : c.second.alpha.data());
  captures.clear();
  writeIndex();
  exportDone = true;
  log("Textures: export models=%u textures=%u written=%u kept=%u packed=%u (exported when shown)",
      models, unsigned(textureFiles.size()), written, kept, packed);
}
// Called with exportLock held.
static bool writeLoaded(const std::string &key, int w, int h, const uint8_t *rgb,
                        const uint8_t *alpha) {
  auto found = entries.find(key);
  if (found == entries.end() || !found->second.file.empty())
    return false;
  Entry &e = found->second;
  if (e.width && (w != e.width || h != e.height))
    return false; // the game halved it (low texture quality); wait for full size
  std::wstring relative = exportPath(key, e), path = exportFolder + L"\\" + relative;
  makeFolders(path.substr(0, path.find_last_of(L'\\')));
  if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
      !writePng(path, w, h, rgb, alpha))
    return false;
  e.file = narrow(relative);
  log("Textures: exported %s %dx%d (loaded by the game)", key.c_str(), w, h);
  return true;
}
// A texture the game decoded itself (packed types): written when first seen.
static void exportLoaded(const std::string &key, int w, int h, const uint8_t *rgb,
                         const uint8_t *alpha) {
  if (!rgb)
    return;
  std::lock_guard<std::mutex> guard(exportLock);
  if (!exportDone) {
    if (!captures.count(key)) {
      Capture &c = captures[key];
      c.width = w;
      c.height = h;
      c.rgb.assign(rgb, rgb + size_t(w) * h * 3);
      if (alpha)
        c.alpha.assign(alpha, alpha + size_t(w) * h * 3);
    }
    return;
  }
  if (writeLoaded(key, w, h, rgb, alpha))
    writeIndex();
}

// --- Replacement -----------------------------------------------------------
static void indexPacks() {
  std::vector<std::string> folders;
  WIN32_FIND_DATAW entry;
  HANDLE find = FindFirstFileW((texturesFolder + L"\\*").c_str(), &entry);
  if (find != INVALID_HANDLE_VALUE) {
    do
      if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && entry.cFileName[0] != L'.')
        folders.push_back(narrow(entry.cFileName));
    while (FindNextFileW(find, &entry));
    FindClose(find);
  }
  auto packs = gurumin::texturePackOrder(modernSettings.texturePacks, folders);
  for (auto &pack : packs) {
    unsigned files = 0;
    std::wstring wpack;
    int n = MultiByteToWideChar(CP_UTF8, 0, pack.c_str(), -1, nullptr, 0);
    if (n > 1) {
      wpack.resize(n - 1);
      MultiByteToWideChar(CP_UTF8, 0, pack.c_str(), -1, &wpack[0], n);
    }
    eachFile(texturesFolder + L"\\" + wpack, [&](const std::wstring &folder, const std::wstring &name) {
      std::string file = narrow(name);
      if (!gurumin::replacementImageFile(file))
        return;
      ++files;
      replacements.emplace(gurumin::textureKey(file), std::make_pair(folder + L"\\" + name, pack));
    });
    log("Textures: pack \"%s\" images=%u", pack.c_str(), files);
  }
  log("Textures: %u replacement textures in %u packs", unsigned(replacements.size()),
      unsigned(packs.size()));
}
static void raiseSizeLimit(int edge) {
  unsigned current = codeImmediate(LimitWidthRva);
  if (unsigned(edge) <= current)
    return;
  patchTextureLimit(LimitWidthRva, unsigned(edge));
  patchTextureLimit(LimitHeightRva, unsigned(edge));
  log("Textures: game texture size limit raised %u -> %d", current, edge);
}
// One mip level from the one above (2x2 box filter, odd edges clamped).
static void downsample(const uint32_t *src, int sw, int sh, uint32_t *dst, int dw, int dh) {
  for (int y = 0; y < dh; ++y)
    for (int x = 0; x < dw; ++x) {
      int x0 = std::min(x * 2, sw - 1), x1 = std::min(x * 2 + 1, sw - 1);
      int y0 = std::min(y * 2, sh - 1), y1 = std::min(y * 2 + 1, sh - 1);
      uint32_t p[4] = {src[y0 * sw + x0], src[y0 * sw + x1], src[y1 * sw + x0], src[y1 * sw + x1]};
      uint32_t out = 0;
      for (int c = 0; c < 32; c += 8) {
        unsigned sum = 2;
        for (uint32_t q : p)
          sum += (q >> c) & 0xff;
        out |= (sum / 4) << c;
      }
      dst[y * dw + x] = out;
    }
}
// Every level of `texture` from the game's BGR (and alpha) buffers. False when
// a level cannot be locked or memory runs out.
static bool fillMipChain(IDirect3DTexture9 *texture, int w, int h, const uint8_t *bgr,
                         const uint8_t *alpha) {
  try {
    std::vector<uint32_t> level(size_t(w) * h), next;
    for (size_t i = 0, n = level.size(); i < n; ++i)
      level[i] = uint32_t(bgr[i * 3]) | uint32_t(bgr[i * 3 + 1]) << 8 |
                 uint32_t(bgr[i * 3 + 2]) << 16 | uint32_t(alpha ? alpha[i * 3] : 255) << 24;
    int lw = w, lh = h;
    DWORD levels = texture->GetLevelCount();
    for (DWORD l = 0; l < levels; ++l) {
      if (l) {
        int nw = std::max(1, lw / 2), nh = std::max(1, lh / 2);
        next.resize(size_t(nw) * nh);
        downsample(level.data(), lw, lh, next.data(), nw, nh);
        level.swap(next);
        lw = nw;
        lh = nh;
      }
      D3DLOCKED_RECT rect;
      if (FAILED(texture->LockRect(l, &rect, nullptr, 0)))
        return false;
      for (int y = 0; y < lh; ++y)
        memcpy(static_cast<uint8_t *>(rect.pBits) + y * rect.Pitch, &level[size_t(y) * lw],
               size_t(lw) * 4);
      texture->UnlockRect(l);
    }
    return true;
  } catch (const std::bad_alloc &) {
    return false;
  }
}
// HD textures: 32-bit with a full mip chain instead of the game's 16 bits.
static bool __fastcall uploadHook(int *self, void *, int w, int h, const uint8_t *bgr,
                                  const uint8_t *alpha) {
  if (!upgradeUpload)
    return upload(self, w, h, bgr, alpha);
  upgradeUpload = false;
  auto device = game<IDirect3DDevice9 *>(Device);
  bool alphaBuffer = uintptr_t(alpha) > 2;
  if (!device || uintptr_t(alpha) == 1 || uintptr_t(alpha) == 2)
    return upload(self, w, h, bgr, alpha);
  IDirect3DTexture9 *texture = nullptr;
  if (FAILED(device->CreateTexture(UINT(w), UINT(h), 0, 0,
                                   alphaBuffer ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8,
                                   D3DPOOL_SYSTEMMEM, &texture, nullptr)))
    return upload(self, w, h, bgr, alpha);
  if (!fillMipChain(texture, w, h, bgr, alphaBuffer ? alpha : nullptr)) {
    texture->Release();
    return upload(self, w, h, bgr, alpha);
  }
  // The same object fields 0x77d950 fills: texture, surface, size, kind
  // (1 opaque, 2 alpha) and the device-copy handle.
  if (game<int *>(BoundA) == self)
    game<int *>(BoundA) = reinterpret_cast<int *>(1);
  if (game<int *>(BoundB) == self)
    game<int *>(BoundB) = reinterpret_cast<int *>(1);
  self[0] = reinterpret_cast<intptr_t>(texture);
  self[1] = 0;
  self[2] = w;
  self[3] = h;
  self[4] = 0;
  self[6] = 0;
  self[7] = alphaBuffer ? 2 : 1;
  self[5] = reinterpret_cast<int(__cdecl *)()>(gameBase + NewHandleRva)();
  texturesMipmapped = true;
  ++upgraded;
  return true;
}
static IDirect3DTexture9 *__cdecl deviceCopyHook(int handle, IDirect3DTexture9 *source, int w, int h,
                                                 int opaque) {
  D3DSURFACE_DESC desc{};
  if (source && SUCCEEDED(source->GetLevelDesc(0, &desc)) && desc.Pool == D3DPOOL_SYSTEMMEM &&
      (desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8)) {
    copyFormat = desc.Format;
    copyLevels = source->GetLevelCount();
  }
  auto result = deviceCopy(handle, source, w, h, opaque);
  copyFormat = D3DFMT_UNKNOWN;
  return result;
}
// Called from the device's CreateTexture hook: the device copy of an HD
// texture takes its format and mip levels (UpdateTexture needs them equal).
static void deviceCopyFormat(UINT &levels, D3DFORMAT &format, D3DPOOL pool) {
  if (copyFormat == D3DFMT_UNKNOWN || pool != D3DPOOL_DEFAULT)
    return;
  levels = copyLevels;
  format = copyFormat;
  copyFormat = D3DFMT_UNKNOWN;
}
// The pack image as the game's buffers: BGR, and alpha (repeated in 3 bytes)
// when the original texture has it. False keeps the original texture.
static bool prepareReplacement(const std::wstring &file, bool withAlpha, int &w, int &h,
                               std::vector<uint8_t> &rgb, std::vector<uint8_t> &alpha) {
  std::vector<uint8_t> bgra;
  if (!readImage(file, maxTextureSize, w, h, bgra))
    return false;
  size_t n = size_t(w) * h;
  try {
    rgb.resize(n * 3);
    alpha.resize(withAlpha ? n * 3 : 0);
  } catch (const std::bad_alloc &) {
    return false;
  }
  for (size_t i = 0; i < n; ++i) {
    rgb[i * 3] = bgra[i * 4];
    rgb[i * 3 + 1] = bgra[i * 4 + 1];
    rgb[i * 3 + 2] = bgra[i * 4 + 2];
    if (withAlpha)
      alpha[i * 3] = alpha[i * 3 + 1] = alpha[i * 3 + 2] = bgra[i * 4 + 3];
  }
  return true;
}
static unsigned __fastcall createHook(void *self, void *, int w, int h, const uint8_t *rgb,
                                      const uint8_t *alpha, int flags) {
  if (loading.empty() || created)
    return create(self, w, h, rgb, alpha, flags);
  created = true;
  bool alphaBuffer = uintptr_t(alpha) > 2;
  if (modernSettings.textures == 2)
    exportLoaded(loading, w, h, rgb, alphaBuffer ? alpha : nullptr);
  auto found = replacements.find(loading);
  if (found == replacements.end())
    return create(self, w, h, rgb, alpha, flags);
  int iw = 0, ih = 0;
  std::vector<uint8_t> newRgb, newAlpha;
  if (!prepareReplacement(found->second.first, alphaBuffer, iw, ih, newRgb, newAlpha)) {
    if (failed++ < 20)
      log("Textures: cannot use %s from pack \"%s\" (%dx%d, limit %d); original kept",
          loading.c_str(), found->second.second.c_str(), iw, ih, maxTextureSize);
    return create(self, w, h, rgb, alpha, flags);
  }
  raiseSizeLimit(std::max(iw, ih));
  upgradeUpload = uploadHooked;
  unsigned result = create(self, iw, ih, newRgb.data(), alphaBuffer ? newAlpha.data() : alpha, flags);
  upgradeUpload = false;
  if (!result) {
    if (failed++ < 20)
      log("Textures: game refused %s %dx%d; original kept", loading.c_str(), iw, ih);
    return create(self, w, h, rgb, alpha, flags);
  }
  if (replaced++ < 200)
    log("Textures: %s %dx%d -> %dx%d from pack \"%s\" (%s)", loading.c_str(), w, h, iw, ih,
        found->second.second.c_str(), upgraded ? "32-bit, mipmapped" : "16-bit");
  return result;
}
static int __cdecl loadItiHook(const char *path, int flags, int force) {
  std::string previous = loading;
  bool previousCreated = created;
  loading = path ? gurumin::textureKey(path) : std::string();
  created = false;
  int result = loadIti(path, flags, force);
  loading = previous;
  created = previousCreated;
  return result;
}
static void writeGuide() {
  std::wstring path = texturesFolder + L"\\README.txt";
  if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
    return;
  const char text[] =
      "Gurumin Enhanced Rendering - HD texture packs\r\n"
      "\r\n"
      "Each folder here is a texture pack. A PNG (or JPEG) inside it, in any sub-folder,\r\n"
      "replaces the game texture with the same name: textures\\MyPack\\char02b2.png replaces\r\n"
      "3ddata\\char02b2.iti (Parin). Replacements may be larger than the originals; keep\r\n"
      "the proportions (a 256 x 256 texture can become 1024 x 1024). Transparency is used\r\n"
      "where the original texture has it. Replaced textures are kept in full 32-bit colour\r\n"
      "with mipmaps, so they stay smooth from far away.\r\n"
      "\r\n"
      "To see the game's textures, choose \"Texture packs + export game textures\" under\r\n"
      "HD textures in the launcher (More settings), or set Textures=2 in GuruminModern.ini,\r\n"
      "and start the game once. textures\\_export\\ then holds every texture as PNG, sorted\r\n"
      "into folders by character, enemy, boss, map area and type, and index.html shows\r\n"
      "them all with the models that use each one. Copy the ones you want to change into\r\n"
      "your pack folder and edit them there.\r\n"
      "\r\n"
      "When two packs have the same texture, the one listed first in TexturePacks wins\r\n"
      "(GuruminModern.ini; * = all packs in alphabetical order). Folders starting with\r\n"
      "_ or . are never packs.\r\n";
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    DWORD written;
    WriteFile(file, text, sizeof(text) - 1, &written, nullptr);
    CloseHandle(file);
  }
}
static void install(IDirect3DDevice9 *device) {
  if (installed || !supported || modernSettings.textures == 0)
    return;
  wchar_t exe[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
  wchar_t *slash = n && n < MAX_PATH ? wcsrchr(exe, L'\\') : nullptr;
  if (!slash)
    return;
  slash[1] = 0;
  gameFolder = exe;
  texturesFolder = gameFolder + L"textures";
  exportFolder = texturesFolder + L"\\_export";
  D3DCAPS9 caps{};
  if (device && SUCCEEDED(device->GetDeviceCaps(&caps)))
    maxTextureSize = int(std::min(std::min(caps.MaxTextureWidth, caps.MaxTextureHeight), 8192ul));
  CreateDirectoryW(texturesFolder.c_str(), nullptr);
  writeGuide();
  indexPacks();
  if (replacements.empty() && modernSettings.textures != 2) {
    log("Textures: no texture packs; hooks not installed");
    return;
  }
  auto a = MH_CreateHook(reinterpret_cast<void *>(gameBase + LoadItiRva),
                         reinterpret_cast<void *>(loadItiHook), reinterpret_cast<void **>(&loadIti));
  auto b = MH_CreateHook(reinterpret_cast<void *>(gameBase + CreateRva),
                         reinterpret_cast<void *>(createHook), reinterpret_cast<void **>(&create));
  if (a == MH_OK && b == MH_OK) {
    a = MH_EnableHook(reinterpret_cast<void *>(gameBase + LoadItiRva));
    b = MH_EnableHook(reinterpret_cast<void *>(gameBase + CreateRva));
  }
  installed = a == MH_OK && b == MH_OK;
  if (!installed) {
    MH_DisableHook(reinterpret_cast<void *>(gameBase + LoadItiRva));
    MH_DisableHook(reinterpret_cast<void *>(gameBase + CreateRva));
    MH_RemoveHook(reinterpret_cast<void *>(gameBase + LoadItiRva));
    MH_RemoveHook(reinterpret_cast<void *>(gameBase + CreateRva));
  }
  if (installed && !replacements.empty()) {
    auto c = MH_CreateHook(reinterpret_cast<void *>(gameBase + UploadRva),
                           reinterpret_cast<void *>(uploadHook), reinterpret_cast<void **>(&upload));
    auto d = MH_CreateHook(reinterpret_cast<void *>(gameBase + DeviceCopyRva),
                           reinterpret_cast<void *>(deviceCopyHook),
                           reinterpret_cast<void **>(&deviceCopy));
    if (c == MH_OK && d == MH_OK) {
      c = MH_EnableHook(reinterpret_cast<void *>(gameBase + DeviceCopyRva));
      d = c == MH_OK ? MH_EnableHook(reinterpret_cast<void *>(gameBase + UploadRva)) : c;
    }
    uploadHooked = c == MH_OK && d == MH_OK;
    if (!uploadHooked) {
      for (uintptr_t rva : {UploadRva, DeviceCopyRva}) {
        MH_DisableHook(reinterpret_cast<void *>(gameBase + rva));
        MH_RemoveHook(reinterpret_cast<void *>(gameBase + rva));
      }
    }
    log("Textures: 32-bit mipmapped upload hooks=%d,%d", c, d);
  }
  log("Textures: hooks=%d,%d mode=%d max size=%d", a, b, modernSettings.textures, maxTextureSize);
  if (installed && modernSettings.textures == 2) {
    makeFolders(exportFolder);
    std::thread(exportAll).detach();
  }
}
} // namespace textures
