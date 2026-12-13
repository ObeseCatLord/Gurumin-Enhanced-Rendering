#pragma once
// The game builds the mod runs on: the Steam game.exe (1.4) and the GOG
// gurumin.exe (the same 1.4 code without the Steam API, linked a few minutes
// earlier). Addresses in the sources are Steam RVAs; gameRva() turns one into
// the running build's, using the generated GOG table (tools/gog/).
#include "gog_addresses.hpp"
#include <cstddef>
#include <cstdint>
#include <windows.h>

namespace game_build {
enum class Build { Unknown, Steam, Gog };
struct BuildInfo {
  Build build;
  const char *name;
  DWORD timestamp;
  size_t fileSize;
  // File offsets of the display mode and texture limit values tools/install.py
  // may patch (width, height, internal edge, texture width, texture height),
  // and of the "1920  x  1080" launcher label.
  unsigned resolutionOffsets[5];
  unsigned modeLabelOffset;
  unsigned char sha256[32]; // of the file with those values at stock
};
constexpr BuildInfo Builds[] = {
    {Build::Steam, "Steam 1.4", 0x553e3cc7, 6029312, {0x209982, 0x20998c, 0x209996, 0x31b81e, 0x31b832},
     0x567559, {0x4a, 0x27, 0xc7, 0x27, 0x16, 0x0d, 0x25, 0x65, 0xf0, 0x24, 0x88, 0x88, 0x3e, 0x86, 0xa3, 0x4a,
                0xc6, 0xe0, 0xf6, 0x50, 0xae, 0xe5, 0x28, 0xf0, 0xa1, 0xe2, 0x40, 0x17, 0xee, 0xdc, 0x5e, 0x9e}},
    {Build::Gog, "GOG 1.4", 0x553e3b6f, 6021632, {0x208e55, 0x208e5f, 0x208e69, 0x319fce, 0x319fe2},
     0x565959, {0x85, 0x8a, 0x21, 0xc3, 0x3f, 0xbd, 0x9b, 0x34, 0x40, 0xbf, 0xd5, 0x63, 0xfa, 0x9a, 0x28, 0xcd,
                0x6b, 0x41, 0x1c, 0x88, 0xd6, 0x67, 0x85, 0xf5, 0x4e, 0xcd, 0x6e, 0xb6, 0xa1, 0xdd, 0x63, 0xb5}},
};

// The build with this PE time stamp, or nullptr.
inline const BuildInfo *buildWithTimestamp(DWORD timestamp) {
  for (const BuildInfo &info : Builds)
    if (info.timestamp == timestamp)
      return &info;
  return nullptr;
}
// The running executable's build, from its PE time stamp (the file hash is
// checked separately, by verifyExecutable in display.cpp).
inline const BuildInfo *running() {
  static const BuildInfo *info = [] {
    auto base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS *>(base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
    return buildWithTimestamp(nt->FileHeader.TimeDateStamp);
  }();
  return info;
}
inline bool known() { return running() != nullptr; }
inline bool steam() { return running() && running()->build == Build::Steam; }
inline bool gog() { return running() && running()->build == Build::Gog; }

constexpr uint32_t NoAddress = 0;
// The GOG RVA for a Steam RVA, or NoAddress when the table lacks it.
inline uint32_t gogRva(uint32_t steamRva) {
  size_t low = 0, high = sizeof(GogAddresses) / sizeof(GogAddresses[0]);
  while (low < high) {
    size_t middle = (low + high) / 2;
    if (GogAddresses[middle].steam < steamRva)
      low = middle + 1;
    else
      high = middle;
  }
  bool found = low < sizeof(GogAddresses) / sizeof(GogAddresses[0]) && GogAddresses[low].steam == steamRva;
  return found ? GogAddresses[low].gog : NoAddress;
}
// The Steam RVA for a GOG RVA listed in the table, or NoAddress.
inline uint32_t steamRvaForGog(uint32_t gog) {
  constexpr size_t count = sizeof(GogAddresses) / sizeof(GogAddresses[0]);
  static const auto byGog = [] {
    struct Sorted {
      AddressPair pairs[count];
    } sorted{};
    for (size_t i = 0; i < count; ++i)
      sorted.pairs[i] = GogAddresses[i];
    for (size_t i = 1; i < count; ++i)
      for (size_t j = i; j > 0 && sorted.pairs[j].gog < sorted.pairs[j - 1].gog; --j) {
        AddressPair swapped = sorted.pairs[j];
        sorted.pairs[j] = sorted.pairs[j - 1];
        sorted.pairs[j - 1] = swapped;
      }
    return sorted;
  }();
  size_t low = 0, high = count;
  while (low < high) {
    size_t middle = (low + high) / 2;
    if (byGog.pairs[middle].gog < gog)
      low = middle + 1;
    else
      high = middle;
  }
  return low < count && byGog.pairs[low].gog == gog ? byGog.pairs[low].steam : NoAddress;
}
} // namespace game_build
