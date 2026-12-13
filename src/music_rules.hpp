// Rules for music replacements (music.hpp): which game track a stream path is,
// and the loop points written in a music file's tags.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

namespace gurumin {
// The game's sound engine picks its reader by the last letter of the file
// name, so these play without conversion. In order of preference when a mod
// folder holds the same track twice. Its Ogg Vorbis reader freezes the game
// (tested 2026-12-12 with 44.1 and 48 kHz files), so .ogg is not passed on.
constexpr const char *MusicExtensions[] = {".mp3", ".wav"};
// The loop end the game itself passes for "play to the end" (it clamps the end
// to the length of the data).
constexpr int MusicEndOfTrack = 99999999;

// "C:\Game\bgm\BGM05.de2" -> "bgm05"; "" when the path is not a track in bgm\.
inline std::string musicTrackName(const char *path) {
  if (!path)
    return {};
  std::string text(path);
  for (char &c : text)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (char &c : text)
    if (c == '/')
      c = '\\';
  size_t dot = text.rfind('.');
  size_t slash = text.rfind('\\');
  if (dot == std::string::npos || text.compare(dot, std::string::npos, ".de2") != 0)
    return {};
  if (slash == std::string::npos || slash < 3 || text.compare(slash - 3, 3, "bgm") != 0)
    return {};
  if (slash >= 4 && text[slash - 4] != '\\')
    return {};
  return text.substr(slash + 1, dot - slash - 1);
}

// Loop points in samples (per channel). end 0 = the end of the file.
struct MusicLoop {
  int start = 0;
  int end = 0;
  bool tagged = false;
};

// The number after a tag such as LOOPSTART in a Vorbis comment ("LOOPSTART=1234")
// or an ID3 TXXX frame ("LOOPSTART\0" then "1234"); -1 when the tag is missing.
inline long long musicTagNumber(const uint8_t *data, size_t size, const char *tag) {
  size_t length = strlen(tag);
  for (size_t i = 0; i + length < size; ++i) {
    size_t k = 0;
    while (k < length && std::toupper(data[i + k]) == static_cast<unsigned char>(tag[k]))
      ++k;
    if (k < length)
      continue;
    size_t p = i + length;
    if (p < size && std::isalpha(data[p]))
      continue; // a longer tag name
    size_t separators = 0;
    while (p < size && !std::isdigit(data[p]) && separators < 4 &&
           (data[p] == '=' || data[p] == ':' || data[p] == ' ' || data[p] == 0 || data[p] == 3)) {
      ++p;
      ++separators;
    }
    if (p >= size || !std::isdigit(data[p]))
      continue;
    long long value = 0;
    while (p < size && std::isdigit(data[p]) && value < 0x7fffffff)
      value = value * 10 + (data[p++] - '0');
    return value;
  }
  return -1;
}

// The loop of a WAV file's 'smpl' chunk body (its first loop); end is inclusive there.
inline bool musicSmplLoop(const uint8_t *chunk, size_t size, MusicLoop &loop) {
  auto u32 = [&](size_t at) {
    return static_cast<uint32_t>(chunk[at] | chunk[at + 1] << 8 | chunk[at + 2] << 16 |
                                 static_cast<uint32_t>(chunk[at + 3]) << 24);
  };
  if (size < 36 + 24 || u32(28) == 0)
    return false;
  uint32_t start = u32(36 + 8), end = u32(36 + 12);
  if (end <= start || end >= 0x7fffffff)
    return false;
  loop.start = static_cast<int>(start);
  loop.end = static_cast<int>(end) + 1;
  loop.tagged = true;
  return true;
}

// Loop points from LOOPSTART with LOOPEND or LOOPLENGTH, the tags RPG Maker
// and most game music rips use. Without tags the whole file loops.
inline MusicLoop musicTagLoop(const uint8_t *data, size_t size) {
  MusicLoop loop;
  long long start = musicTagNumber(data, size, "LOOPSTART");
  if (start < 0)
    return loop;
  long long end = musicTagNumber(data, size, "LOOPEND");
  long long length = musicTagNumber(data, size, "LOOPLENGTH");
  if (end <= start && length > 0)
    end = start + length;
  loop.start = static_cast<int>(start);
  loop.end = end > start && end < MusicEndOfTrack ? static_cast<int>(end) : 0;
  loop.tagged = true;
  return loop;
}
} // namespace gurumin
