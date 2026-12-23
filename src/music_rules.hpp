// Rules for music replacements (music.hpp): which game track a stream path is,
// and the loop points written in a music file's tags.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

namespace gurumin {
// Music file types, in order of preference when a mod folder holds the same
// track twice. The game's sound engine plays MP3 and WAV itself; Ogg Vorbis
// (its own reader freezes the game) and FLAC are decoded to WAV first.
constexpr const char *MusicExtensions[] = {".ogg", ".flac", ".mp3", ".wav"};
inline bool musicNeedsDecoding(const std::string &path) {
  auto endsWith = [&](const char *extension) {
    size_t length = strlen(extension);
    if (path.size() < length)
      return false;
    for (size_t i = 0; i < length; ++i)
      if (std::tolower(static_cast<unsigned char>(path[path.size() - length + i])) != extension[i])
        return false;
    return true;
  };
  return endsWith(".ogg") || endsWith(".flac");
}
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
  if (start < 0 || start >= MusicEndOfTrack)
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
// The game counts music positions in 44.1 kHz samples (the rate of its .de2 files).
constexpr int GameMusicRate = 44100;

inline int plausibleMusicRate(uint32_t rate) {
  return rate >= 1000 && rate <= 384000 ? static_cast<int>(rate) : 0;
}
// A WAV file's sample rate (0: not a WAV file the game can play) and its smpl
// loop, whatever comes before them. `read(offset, buffer, bytes)` reads part
// of the file and says whether it was all there.
template <class Read> int scanMusicWav(uint64_t fileSize, Read read, MusicLoop &loop) {
  uint8_t header[16];
  if (fileSize < 12 || !read(uint64_t(0), header, size_t(12)) || memcmp(header, "RIFF", 4) ||
      memcmp(header + 8, "WAVE", 4))
    return 0;
  int rate = 0;
  auto u32 = [](const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
  };
  for (uint64_t at = 12; at + 8 <= fileSize;) {
    if (!read(at, header, size_t(8)))
      break;
    uint32_t length = u32(header + 4);
    bool format = !memcmp(header, "fmt ", 4), sampler = !memcmp(header, "smpl", 4);
    if (format && length >= 16 && !rate) {
      if (!read(at + 8, header, size_t(16)))
        break;
      rate = plausibleMusicRate(u32(header + 4));
    } else if (sampler && !loop.tagged) {
      uint8_t body[36 + 24];
      if (length >= sizeof(body) && read(at + 8, body, sizeof(body)))
        musicSmplLoop(body, sizeof(body), loop);
    }
    at += 8 + uint64_t(length) + (length & 1);
  }
  return rate;
}

// The sample rate of a WAV or MP3 file from its first bytes; 0 when unknown.
inline int musicSampleRate(const uint8_t *data, size_t size) {
  auto u32 = [&](size_t at) {
    return static_cast<uint32_t>(data[at] | data[at + 1] << 8 | data[at + 2] << 16 |
                                 static_cast<uint32_t>(data[at + 3]) << 24);
  };
  if (size >= 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WAVE", 4)) {
    // 64-bit: a damaged length near 4 GB must not wrap round to this chunk.
    for (uint64_t at = 12; at + 16 <= size;) {
      uint32_t length = u32(size_t(at) + 4);
      if (!memcmp(data + at, "fmt ", 4))
        return plausibleMusicRate(u32(size_t(at) + 12));
      at += 8 + uint64_t(length) + (length & 1);
    }
    return 0;
  }
  size_t at = 0;
  if (size >= 10 && !memcmp(data, "ID3", 3))
    at = 10 + ((data[6] & 0x7f) << 21 | (data[7] & 0x7f) << 14 | (data[8] & 0x7f) << 7 | (data[9] & 0x7f));
  for (; at + 3 < size; ++at) {
    if (data[at] != 0xff || (data[at + 1] & 0xe0) != 0xe0)
      continue;
    int version = (data[at + 1] >> 3) & 3; // 3 MPEG 1, 2 MPEG 2, 0 MPEG 2.5
    int layer = (data[at + 1] >> 1) & 3;
    int rateIndex = (data[at + 2] >> 2) & 3;
    if (version == 1 || layer == 0 || rateIndex == 3)
      continue;
    static const int rates[3] = {44100, 48000, 32000};
    return rates[rateIndex] / (version == 3 ? 1 : version == 2 ? 2 : 4);
  }
  return 0;
}
} // namespace gurumin
