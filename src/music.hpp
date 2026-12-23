// Music packs: bgm05.ogg (or .flac, .mp3, .wav) anywhere in a mod folder plays
// instead of the game's bgm\BGM05.de2, looping at the file's LOOPSTART and
// LOOPEND (or LOOPLENGTH) tags, or a WAV file's smpl loop, or else as a whole.
// Ogg and FLAC files are decoded once into a WAV file in a ".music cache"
// folder beside them (audio_decoders.c), and the WAV file is played.
//
// What the game does (EN addresses, gurumin-decomp decomp_en/jp_en_map.tsv):
// - Bgm_Play (0x5a5500) takes the track's row of #BGMTable in bin\map.txt
//   (name, loop start and end in samples, start position, play once or loop)
//   and calls Bgm_StartStream (0x63e6d0), which builds "<data>\bgm\<name>.de2"
//   and queues it with SoundArc_PlayStream (0x7c5750, cdecl: channel, path,
//   start, loop start, loop end, loop). The path is copied into a 256-byte slot.
// - The sound engine's WaveStream::Open (0x7bfe80) chooses its reader by the
//   last letter of the path: '2' .de2, 'v' WAV, '3' MP3, 'g' Ogg Vorbis. Each
//   file plays in its own sample rate and channel count. Its Ogg reader
//   freezes the game (tested 2026-12-12), hence the decoding.
// - The game reads the play position (0x7c55d0 through the pointer at
//   0x9094dc) in 44.1 kHz samples, adds 2500 and subtracts the track's start
//   position for the beat that moves the room's music notes; a position below
//   the start froze the game in Parin's room. A replacement's position is
//   converted to 44.1 kHz and moved past the start position.
// - The sound engine's file opener (0x7bf170) fails for file names of 21
//   characters or more, so the decoded copies have short names.
// - Bgm_Play still checks the header of the game's own .de2 (anti-tamper), so
//   the game's file stays in place; only the queued path changes.
#include "audio_decoders.h"
#include "music_rules.hpp"
#include <map>

namespace music {
constexpr uintptr_t PlayStreamRva = 0x3c5750, PlayPositionRva = 0x3c55d0, EngineReadyRva = 0x2574090;
constexpr size_t StreamPathBytes = 256;
constexpr size_t TagSearchBytes = 1 << 20;

using PlayStreamFn = int(__cdecl *)(unsigned channel, const char *path, int start, int loopStart,
                                    int loopEnd, int loop);
static PlayStreamFn originalPlayStream;
using PlayPositionFn = int(__cdecl *)(unsigned channel);
static PlayPositionFn originalPlayPosition;

struct Track {
  std::string path;
  gurumin::MusicLoop loop;
  int sampleRate = 0; // of the played file; 0 = unknown (taken as 44.1 kHz)
};
// What each of the game's two music channels plays.
struct ChannelMusic {
  bool replaced = false;
  int positionOffset = 0; // the game's start position for the track
  int sampleRate = gurumin::GameMusicRate;
};
static ChannelMusic channels[2];
static std::map<std::string, Track> announced; // replacement path -> what was logged

static std::vector<uint8_t> readHead(FILE *file, size_t bytes) {
  std::vector<uint8_t> data(bytes);
  data.resize(fread(data.data(), 1, bytes, file));
  return data;
}
// Walks a RIFF/WAVE file's chunks for the sample rate and the 'smpl' loop.
static int scanWav(FILE *file, gurumin::MusicLoop &loop) {
  if (_fseeki64(file, 0, SEEK_END))
    return 0;
  long long size = _ftelli64(file);
  return gurumin::scanMusicWav(uint64_t(size > 0 ? size : 0),
                               [&](uint64_t at, uint8_t *out, size_t bytes) {
                                 return !_fseeki64(file, static_cast<long long>(at), SEEK_SET) &&
                                        fread(out, 1, bytes, file) == bytes;
                               },
                               loop);
}
static int readSampleRate(const std::string &path) {
  FILE *file = fopen(path.c_str(), "rb");
  if (!file)
    return 0;
  gurumin::MusicLoop loop;
  int rate = scanWav(file, loop);
  if (!rate && !gurumin::endsWithNoCase(path, ".wav")) {
    fseek(file, 0, SEEK_SET);
    std::vector<uint8_t> head = readHead(file, 1 << 16);
    rate = gurumin::musicSampleRate(head.data(), head.size());
  }
  fclose(file);
  return rate;
}
static gurumin::MusicLoop readLoop(const std::string &path) {
  gurumin::MusicLoop loop;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file)
    return loop;
  scanWav(file, loop);
  if (!loop.tagged) {
    fseek(file, 0, SEEK_SET);
    std::vector<uint8_t> head = readHead(file, TagSearchBytes);
    loop = gurumin::musicTagLoop(head.data(), head.size());
  }
  fclose(file);
  return loop;
}
// The path as the sound engine can take it: shorter than its slot.
static std::string streamablePath(const std::string &path) {
  if (path.size() < StreamPathBytes)
    return path;
  char shortPath[MAX_PATH] = {};
  DWORD length = GetShortPathNameA(path.c_str(), shortPath, sizeof(shortPath));
  return length > 0 && length < StreamPathBytes ? std::string(shortPath) : std::string();
}

static void writeLittleEndian(std::vector<uint8_t> &out, uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i)
    out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}
// A 16-bit PCM WAV file of at most two channels (the game's buffers hold two).
static bool writeWav(const std::string &path, const DecodedAudio &audio) {
  int channels = audio.channels > 1 ? 2 : 1;
  uint64_t dataBytes = audio.frames * channels * 2;
  if (dataBytes > 0x7fff0000u)
    return false;
  std::vector<uint8_t> header;
  header.insert(header.end(), {'R', 'I', 'F', 'F'});
  writeLittleEndian(header, static_cast<uint32_t>(36 + dataBytes), 4);
  header.insert(header.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  writeLittleEndian(header, 16, 4);
  writeLittleEndian(header, 1, 2);
  writeLittleEndian(header, channels, 2);
  writeLittleEndian(header, audio.sample_rate, 4);
  writeLittleEndian(header, audio.sample_rate * channels * 2, 4);
  writeLittleEndian(header, channels * 2, 2);
  writeLittleEndian(header, 16, 2);
  header.insert(header.end(), {'d', 'a', 't', 'a'});
  writeLittleEndian(header, static_cast<uint32_t>(dataBytes), 4);
  FILE *file = fopen(path.c_str(), "wb");
  if (!file)
    return false;
  bool written = fwrite(header.data(), 1, header.size(), file) == header.size();
  if (channels == audio.channels) {
    written = written && fwrite(audio.samples, 2, audio.frames * channels, file) == audio.frames * channels;
  } else {
    std::vector<short> frame(channels);
    for (uint64_t i = 0; written && i < audio.frames; ++i) {
      for (int c = 0; c < channels; ++c)
        frame[c] = audio.samples[i * audio.channels + c];
      written = fwrite(frame.data(), 2, channels, file) == static_cast<size_t>(channels);
    }
  }
  return fclose(file) == 0 && written;
}
// "...\mod\Music\.music cache\bgm05-<size and time>.wav": a new name when the
// music file changes, so an edited file is decoded again.
static std::string cachedWavPath(const std::string &source, const std::string &track) {
  WIN32_FILE_ATTRIBUTE_DATA info = {};
  GetFileAttributesExA(source.c_str(), GetFileExInfoStandard, &info);
  size_t slash = source.find_last_of("\\/");
  std::string folder = source.substr(0, slash == std::string::npos ? 0 : slash) + "\\.music cache";
  uint32_t stamp = 2166136261u; // FNV-1a over the size and the time written
  for (DWORD part : {info.nFileSizeLow, info.nFileSizeHigh, info.ftLastWriteTime.dwLowDateTime,
                     info.ftLastWriteTime.dwHighDateTime})
    for (int shift = 0; shift < 32; shift += 8)
      stamp = (stamp ^ ((part >> shift) & 0xff)) * 16777619u;
  char name[64];
  snprintf(name, sizeof(name), "%s-%08x.wav", track.c_str(), static_cast<unsigned>(stamp));
  return folder + "\\" + name;
}
static void removeOtherCachedWavs(const std::string &keep, const std::string &track) {
  std::string folder = keep.substr(0, keep.find_last_of('\\') + 1);
  WIN32_FIND_DATAA found;
  HANDLE search = FindFirstFileA((folder + track + "-*.wav").c_str(), &found);
  if (search == INVALID_HANDLE_VALUE)
    return;
  do
    if (_stricmp((folder + found.cFileName).c_str(), keep.c_str()))
      DeleteFileA((folder + found.cFileName).c_str());
  while (FindNextFileA(search, &found));
  FindClose(search);
}
// The WAV file the game plays for an Ogg or FLAC file, decoded on first use;
// "" when it cannot be decoded.
static std::string decodedCopy(const std::string &source, const std::string &track) {
  std::string wav = cachedWavPath(source, track);
  if (GetFileAttributesA(wav.c_str()) != INVALID_FILE_ATTRIBUTES)
    return wav;
  DWORD started = GetTickCount();
  DecodedAudio audio = {};
  bool decoded = gurumin::endsWithNoCase(source, ".flac") ? decode_flac_file(source.c_str(), &audio)
                                                          : decode_ogg_file(source.c_str(), &audio);
  if (!decoded) {
    log("Music: %s cannot be decoded", source.c_str());
    return {};
  }
  CreateDirectoryA(wav.substr(0, wav.find_last_of('\\')).c_str(), nullptr);
  std::string partial = wav + ".part";
  bool written = writeWav(partial, audio) && MoveFileExA(partial.c_str(), wav.c_str(), MOVEFILE_REPLACE_EXISTING);
  free_decoded_audio(&audio);
  if (!written) {
    DeleteFileA(partial.c_str());
    log("Music: cannot write %s", wav.c_str());
    return {};
  }
  removeOtherCachedWavs(wav, track);
  log("Music: decoded %s in %lu ms", source.c_str(), GetTickCount() - started);
  return wav;
}
// The file the game plays: the music file itself, or its decoded copy.
static std::string playablePath(const std::string &source, const std::string &track) {
  return gurumin::musicNeedsDecoding(source) ? decodedCopy(source, track) : source;
}

static int __cdecl playStreamHook(unsigned channel, const char *path, int start, int loopStart,
                                  int loopEnd, int loop) {
  std::string track = gurumin::musicTrackName(path);
  std::string replacement = track.empty() ? std::string() : mod_files::musicReplacement(track);
  if (channel < 2)
    channels[channel] = ChannelMusic{};
  if (replacement.empty())
    return originalPlayStream(channel, path, start, loopStart, loopEnd, loop);
  auto known = announced.find(replacement);
  if (known == announced.end()) {
    std::string playable = playablePath(replacement, track);
    Track entry{playable.empty() ? playable : streamablePath(playable), readLoop(replacement)};
    if (playable.empty()) {
      log("Music: %s is not used; the game's track plays", replacement.c_str());
    } else if (entry.path.empty()) {
      log("Music: %s is not used, its path is longer than %u characters", playable.c_str(),
          unsigned(StreamPathBytes - 1));
    } else {
      entry.sampleRate = readSampleRate(playable);
      if (!entry.sampleRate && gurumin::endsWithNoCase(playable, ".wav")) {
        // The game's own reader can hang on such a file.
        log("Music: %s is not used, it is damaged or not a WAV file", replacement.c_str());
        entry.path.clear();
      } else if (entry.loop.tagged)
        log("Music: %s <- %s (%d Hz, loop %d to %d)", track.c_str(), replacement.c_str(),
            entry.sampleRate, entry.loop.start, entry.loop.end);
      else
        log("Music: %s <- %s (%d Hz, loops as a whole)", track.c_str(), replacement.c_str(),
            entry.sampleRate);
    }
    known = announced.emplace(replacement, entry).first;
  }
  const Track &use = known->second;
  if (use.path.empty())
    return originalPlayStream(channel, path, start, loopStart, loopEnd, loop);
  int end = use.loop.end > 0 ? use.loop.end : gurumin::MusicEndOfTrack;
  if (channel < 2) {
    // Bgm_Play passes the table's start position less 1000 (at least 0).
    channels[channel].replaced = true;
    channels[channel].positionOffset = start > 0 ? start + 1000 : 0;
    channels[channel].sampleRate = use.sampleRate > 0 ? use.sampleRate : gurumin::GameMusicRate;
  }
  return originalPlayStream(channel, use.path.c_str(), 0, use.loop.start, end, loop);
}
static int __cdecl playPositionHook(unsigned channel) {
  int position = originalPlayPosition(channel);
  if (channel >= 2 || !channels[channel].replaced)
    return position;
  const ChannelMusic &music = channels[channel];
  long long gameSamples = static_cast<long long>(position) * gurumin::GameMusicRate / music.sampleRate;
  return static_cast<int>(gameSamples) + music.positionOffset;
}

// push ebp; mov ebp, esp; cmp dword [sound engine ready], 0 (the address is
// relocated with the executable).
static bool codeMatches() {
  auto code = reinterpret_cast<const unsigned char *>(gameAddress(PlayStreamRva));
  uint32_t readyFlag;
  memcpy(&readyFlag, code + 5, 4);
  auto position = reinterpret_cast<const unsigned char *>(gameAddress(PlayPositionRva));
  uint32_t positionReadyFlag;
  memcpy(&positionReadyFlag, position + 5, 4);
  return !memcmp(code, "\x55\x8b\xec\x83\x3d", 5) && readyFlag == gameAddress(EngineReadyRva) &&
         code[9] == 0 && !memcmp(position, "\x55\x8b\xec\x83\x3d", 5) &&
         positionReadyFlag == gameAddress(EngineReadyRva) && position[9] == 0;
}
template <class F> static MH_STATUS hookGame(uintptr_t rva, void *detour, F &original) {
  auto target = reinterpret_cast<void *>(gameAddress(rva));
  auto created = MH_CreateHook(target, detour, reinterpret_cast<void **>(&original));
  return created == MH_OK ? MH_EnableHook(target) : created;
}
static void install() {
  if (!codeMatches()) {
    log("Music: game code differs, music files off");
    return;
  }
  // The position hook first: a replacement must never play without it.
  auto position = hookGame(PlayPositionRva, reinterpret_cast<void *>(playPositionHook), originalPlayPosition);
  auto play = position == MH_OK
                  ? hookGame(PlayStreamRva, reinterpret_cast<void *>(playStreamHook), originalPlayStream)
                  : position;
  log("Music: music files %s (status %d, %d)", play == MH_OK ? "on" : "off", position, play);
}
} // namespace music
