// HD texture packs: PNG files in textures\<pack>\ replace the game's .iti
// textures of the same name, at any size up to the GPU's limit. With export on,
// the game's textures are written to textures\_export\ as PNG, sorted by
// character, enemy, map or type, with index.html showing which models use each.
//
// Texture_LoadIti (EN 0x736f60, cdecl(path, flags, force)) reads
// 3ddata\<name>.iti, decodes it and hands RGB and alpha (3 bytes per pixel
// each, blue first) to TextureObject::Create (0x71c410, thiscall(w, h, rgb, alpha, flags)),
// which copies them and builds the stock D3D texture. The hooks associate an
// optional replacement with the stock texture without changing native dimensions.
// Outfit colours (outfit_colour_rules.hpp) recolour Parin's costume textures
// in the same Create call.
#include "texture_pack.hpp"
#include "outfit_colour_rules.hpp"
#include <wincodec.h>
#include <atomic>
#include <mutex>
#include <thread>

namespace textures {
constexpr uintptr_t LoadItiRva = 0x336f60, CreateRva = 0x31c410,
                    DeviceCopyRva = 0x3a11e0, Device = 0x1da3540;
using LoadItiFn = int(__cdecl *)(const char *, int, int);
using CreateFn = unsigned(__thiscall *)(void *, int, int, const uint8_t *, const uint8_t *, int);
using DeviceCopyFn = IDirect3DTexture9 *(__cdecl *)(int, IDirect3DTexture9 *, int, int, int);
using SetTextureFn = HRESULT(WINAPI *)(IDirect3DDevice9 *, DWORD, IDirect3DBaseTexture9 *);
static LoadItiFn loadIti;
static CreateFn create;
static DeviceCopyFn deviceCopy;
static SetTextureFn setTexture;
static bool installed, replacementBinding, replacementsReady;
static IDirect3DDevice9 *bindingDevice;
static bool replacementBound;
static constexpr GUID ReplacementKey{0xd35fefba, 0x2c3d, 0x46f8, {0x85,0x30,0x4a,0x16,0x97,0x34,0x3e,0x26}};
static constexpr GUID ReplacementLevelsKey{0x521c054c, 0x444e, 0x4e24, {0xaa,0x28,0x50,0xc3,0x39,0xb9,0xaa,0x2c}};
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
constexpr int MaxFileDepth = 8;
// Every file in a folder and its sub-folders up to MaxFileDepth levels down
// (start at MaxFileDepth for the folder's own files only).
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
      if (depth < MaxFileDepth && name[0] != L'.')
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
// An exception that leaves a thread ends the game: a damaged file or a lack of
// memory only ends the export.
static void exportInBackground() {
  try {
    exportAll();
  } catch (const std::exception &error) {
    log("Textures: export stopped: %s", error.what());
    std::lock_guard<std::mutex> guard(exportLock);
    captures.clear();
    exportDone = true;
  }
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
  // Images in the mod folders: a pack below every pack in textures\.
  for (const mod_files::SearchedFolder &folder : mod_files::folders()) {
    unsigned files = 0;
    eachFile(widen(folder.path), [&](const std::wstring &where, const std::wstring &name) {
      std::string file = narrow(name);
      if (!gurumin::replacementImageFile(file))
        return;
      if (replacements.emplace(gurumin::textureKey(file), std::make_pair(where + L"\\" + name,
                                                                        std::string("mod"))).second)
        ++files;
    }, folder.withSubFolders ? 0 : MaxFileDepth);
    if (files)
      log("Textures: %u images in %s", files, folder.path.c_str());
  }
  log("Textures: %u replacement textures in %u packs", unsigned(replacements.size()),
      unsigned(packs.size()));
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
// Every level of the replacement, starting with WIC's BGRA pixels.
static bool fillMipChain(IDirect3DTexture9 *texture, int w, int h,
                         const std::vector<uint8_t> &bgra, bool withAlpha) {
  try {
    std::vector<uint32_t> level(size_t(w) * h), next;
    memcpy(level.data(), bgra.data(), bgra.size());
    if (!withAlpha)
      for (auto &pixel : level)
        pixel |= 0xff000000u;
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
      D3DLOCKED_RECT rect{};
      if (FAILED(texture->LockRect(l, &rect, nullptr, 0)))
        return false;
      for (int y = 0; y < lh; ++y)
        memcpy(static_cast<uint8_t *>(rect.pBits) + y * rect.Pitch, &level[size_t(y) * lw],
               size_t(lw) * 4);
      if (FAILED(texture->UnlockRect(l)))
        return false;
    }
    return true;
  } catch (const std::bad_alloc &) {
    return false;
  }
}

// D3D private data owns the replacement reference for the lifetime of the
// native texture. The game's native cache can still discard and recopy it.
static IDirect3DBaseTexture9 *getReplacement(IDirect3DBaseTexture9 *stock) {
  IDirect3DBaseTexture9 *replacement = nullptr;
  DWORD size = sizeof(replacement);
  if (stock && SUCCEEDED(stock->GetPrivateData(ReplacementKey, &replacement, &size)))
    return replacement;
  return nullptr;
}
static DWORD replacementLevels(IDirect3DBaseTexture9 *texture) {
  DWORD levels = 0, size = sizeof(levels);
  return texture && SUCCEEDED(texture->GetPrivateData(ReplacementLevelsKey, &levels, &size))
      ? levels : 0;
}

static IDirect3DTexture9 *__cdecl deviceCopyHook(int handle, IDirect3DTexture9 *source, int w, int h,
                                                 int opaque) {
  auto stock = deviceCopy(handle, source, w, h, opaque);
  if (stock && replacementsReady) {
    if (auto hd = getReplacement(source)) {
      if (replacementLevels(hd))
        stock->SetPrivateData(ReplacementKey, hd, sizeof(hd), D3DSPD_IUNKNOWN);
      hd->Release();
    }
  }
  return stock;
}

static HRESULT WINAPI setTextureHook(IDirect3DDevice9 *device, DWORD stage, IDirect3DBaseTexture9 *stock) {
  if (!replacementsReady || stage != 0)
    return setTexture(device, stage, stock);
  if (device != bindingDevice) {
    bindingDevice = device;
    replacementBound = false;
  }
  if (auto hd = getReplacement(stock)) {
    DWORD levels = replacementLevels(hd);
    if (levels) {
      HRESULT result = setTexture(device, stage, hd);
      if (SUCCEEDED(result)) {
        replacementBound = levels > 1;
        hd->Release();
        if (diagnostics) {
          static unsigned loggedBinds;
          if (loggedBinds++ < 10)
            log("Textures: bound HD texture with %lu mip levels", (unsigned long)levels);
        }
        return result;
      }
      DWORD rejected = 0;
      hd->SetPrivateData(ReplacementLevelsKey, &rejected, sizeof(rejected), 0);
      if (failed++ < 20)
        log("Textures: replacement bind failed (%08lx); original kept", (unsigned long)result);
    }
    hd->Release();
    stock->FreePrivateData(ReplacementKey);
  }
  HRESULT result = setTexture(device, stage, stock);
  // A state-restoration path can rebind the HD object returned by GetTexture.
  if (SUCCEEDED(result))
    replacementBound = replacementLevels(stock) > 1;
  return result;
}

// Applying a D3D state block can restore the texture without calling SetTexture.
static void refreshBinding(IDirect3DDevice9 *device) {
  if (!replacementsReady || device != bindingDevice)
    return;
  IDirect3DBaseTexture9 *bound = nullptr;
  replacementBound = SUCCEEDED(device->GetTexture(0, &bound)) && replacementLevels(bound) > 1;
  if (bound)
    bound->Release();
}

// Enable mip filtering only around draws that actually use a replacement.
// Preserve explicit native filtering and the primitive-local nearest policy.
class MipFilter {
  IDirect3DDevice9 *device;
  bool active = false;
public:
  MipFilter(IDirect3DDevice9 *d, bool point) : device(d) {
    DWORD filter = 0;
    if (replacementBound && d == bindingDevice &&
        SUCCEEDED(d->GetSamplerState(0, D3DSAMP_MIPFILTER, &filter)) && filter == D3DTEXF_NONE)
      active = SUCCEEDED(d->SetSamplerState(0, D3DSAMP_MIPFILTER, point ? D3DTEXF_POINT : D3DTEXF_LINEAR));
  }
  ~MipFilter() {
    if (active)
      device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  }
  MipFilter(const MipFilter &) = delete;
  MipFilter &operator=(const MipFilter &) = delete;
};

// The game is a 32-bit program: large packs can use up its address space, and
// then the game itself fails. Near the limit it keeps its own textures.
constexpr DWORDLONG MemoryKeptFree = 384ull << 20;
static bool memoryForReplacement() {
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (!GlobalMemoryStatusEx(&memory) || memory.ullAvailVirtual >= MemoryKeptFree)
    return true;
  static bool logged;
  if (!logged)
    log("Textures: only %u MB of the game's %u MB address space left; further textures keep the "
        "game's own size", unsigned(memory.ullAvailVirtual >> 20), unsigned(memory.ullTotalVirtual >> 20));
  logged = true;
  return false;
}

static gurumin::OutfitColour chosenOutfitColour() {
  const auto &s = modernSettings;
  return gurumin::outfitColourFor(s.outfitColours, s.outfitHue, s.outfitSaturation, s.outfitBrightness);
}
static unsigned __fastcall createHook(void *self, void *, int w, int h, const uint8_t *rgb,
                                      const uint8_t *alpha, int flags) {
  if (loading.empty() || created)
    return create(self, w, h, rgb, alpha, flags);
  created = true;
  bool alphaBuffer = uintptr_t(alpha) > 2;
  if (modernSettings.textures == 2 && w > 0 && h > 0)
    try {
      exportLoaded(loading, w, h, rgb, alphaBuffer ? alpha : nullptr);
    } catch (const std::bad_alloc &) {
      log("Textures: not enough memory to export %s", loading.c_str());
    }
  std::vector<uint8_t> recoloured;
  gurumin::OutfitColour outfitColour = chosenOutfitColour();
  if (rgb && w > 0 && h > 0 && gurumin::outfitColourChanges(outfitColour) &&
      gurumin::parinOutfitTexture(loading)) {
    recoloured.assign(rgb, rgb + size_t(w) * size_t(h) * 3);
    for (size_t i = 0; i < recoloured.size(); i += 3)
      gurumin::recolourPixel(&recoloured[i], outfitColour);
    rgb = recoloured.data();
    static int logged;
    if (logged++ < 40)
      log("Outfit colours: %s recoloured (%s)", loading.c_str(), outfitColour.name);
  }
  const auto result = create(self, w, h, rgb, alpha, flags);
  if (!result || !replacementBinding)
    return result;
  const auto found = replacements.find(loading);
  if (found == replacements.end())
    return result;
  // The native routine leaves this source pointer and its format kind at +0
  // and +0x1c. Kind 0 denotes resources outside the device-copy cache.
  const auto object = static_cast<const uintptr_t *>(self);
  auto stock = reinterpret_cast<IDirect3DTexture9 *>(object[0]);
  auto device = game<IDirect3DDevice9 *>(Device);
  if (!device || !stock || (object[7] != 1 && object[7] != 2))
    return result;
  if (!memoryForReplacement())
    return result;
  int iw = 0, ih = 0;
  std::vector<uint8_t> bgra;
  IDirect3DTexture9 *hd = nullptr;
  bool usable = readImage(found->second.first, maxTextureSize, iw, ih, bgra) &&
                SUCCEEDED(device->CreateTexture(iw, ih, 0, 0, alphaBuffer ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8,
                                               D3DPOOL_MANAGED, &hd, nullptr)) &&
                fillMipChain(hd, iw, ih, bgra, alphaBuffer);
  if (usable) {
    DWORD levels = hd->GetLevelCount();
    usable = levels && SUCCEEDED(hd->SetPrivateData(ReplacementLevelsKey, &levels, sizeof(levels), 0)) &&
             SUCCEEDED(stock->SetPrivateData(ReplacementKey, hd, sizeof(hd), D3DSPD_IUNKNOWN));
  }
  if (hd)
    hd->Release();
  if (usable) {
    replacementsReady = true;
    if (replaced++ < 200)
      log("Textures: %s %dx%d -> %dx%d from pack \"%s\" (32-bit, mipmapped)",
          loading.c_str(), w, h, iw, ih, found->second.second.c_str());
  } else if (failed++ < 20) {
    log("Textures: cannot use %s from pack \"%s\" (%dx%d, limit %d); original kept",
        loading.c_str(), found->second.second.c_str(), iw, ih, maxTextureSize);
  }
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
  bool recolour = gurumin::outfitColourChanges(chosenOutfitColour());
  if (installed || !supported || (modernSettings.textures == 0 && !recolour))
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
  if (modernSettings.textures != 0) {
    CreateDirectoryW(texturesFolder.c_str(), nullptr);
    writeGuide();
    indexPacks();
  }
  if (replacements.empty() && modernSettings.textures != 2 && !recolour) {
    log("Textures: no texture packs; hooks not installed");
    return;
  }
  auto a = MH_CreateHook(reinterpret_cast<void *>(gameAddress(LoadItiRva)),
                         reinterpret_cast<void *>(loadItiHook), reinterpret_cast<void **>(&loadIti));
  auto b = MH_CreateHook(reinterpret_cast<void *>(gameAddress(CreateRva)),
                         reinterpret_cast<void *>(createHook), reinterpret_cast<void **>(&create));
  if (a == MH_OK && b == MH_OK) {
    a = MH_EnableHook(reinterpret_cast<void *>(gameAddress(LoadItiRva)));
    b = MH_EnableHook(reinterpret_cast<void *>(gameAddress(CreateRva)));
  }
  installed = a == MH_OK && b == MH_OK;
  if (!installed) {
    MH_DisableHook(reinterpret_cast<void *>(gameAddress(LoadItiRva)));
    MH_DisableHook(reinterpret_cast<void *>(gameAddress(CreateRva)));
    MH_RemoveHook(reinterpret_cast<void *>(gameAddress(LoadItiRva)));
    MH_RemoveHook(reinterpret_cast<void *>(gameAddress(CreateRva)));
  }
  if (installed && !replacements.empty()) {
    auto target = reinterpret_cast<void *>(gameAddress(DeviceCopyRva));
    auto status = MH_CreateHook(target, reinterpret_cast<void *>(deviceCopyHook),
                                reinterpret_cast<void **>(&deviceCopy));
    if (status == MH_OK) {
      status = MH_EnableHook(target);
      if (status == MH_OK) {
        hook(device, 65, setTextureHook, setTexture);
        replacementBinding = setTexture != nullptr;
        if (!replacementBinding)
          MH_DisableHook(target);
      }
      if (!replacementBinding)
        MH_RemoveHook(target);
    }
    log("Textures: device copy hook=%d replacement binding=%d", status, replacementBinding);
  }
  log("Textures: hooks=%d,%d mode=%d max size=%d", a, b, modernSettings.textures, maxTextureSize);
  if (installed && modernSettings.textures == 2) {
    makeFolders(exportFolder);
    std::thread(exportInBackground).detach();
  }
}
} // namespace textures
