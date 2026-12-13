// Music packs: bgm05.mp3 (or .wav) anywhere in a mod folder plays
// instead of the game's bgm\BGM05.de2, looping at the file's LOOPSTART and
// LOOPEND (or LOOPLENGTH) tags, or a WAV file's smpl loop, or else as a whole.
//
// What the game does (EN addresses, gurumin-decomp decomp_en/jp_en_map.tsv):
// - Bgm_Play (0x5a5500) takes the track's row of #BGMTable in bin\map.txt
//   (name, loop start and end in samples, start position, play once or loop)
//   and calls Bgm_StartStream (0x63e6d0), which builds "<data>\bgm\<name>.de2"
//   and queues it with SoundArc_PlayStream (0x7c5750, cdecl: channel, path,
//   start, loop start, loop end, loop). The path is copied into a 256-byte slot.
// - The sound engine's WaveStream::Open (0x7bfe80) chooses its reader by the
//   last letter of the path: '2' .de2, 'v' WAV, '3' MP3, 'g' Ogg Vorbis. Each
//   file plays in its own sample rate and channel count. The Ogg reader
//   freezes the game, so .ogg files are not used.
// - Bgm_Play still checks the header of the game's own .de2 (anti-tamper), so
//   the game's file stays in place; only the queued path changes.
#include "music_rules.hpp"
#include <map>

namespace music {
constexpr uintptr_t PlayStreamRva = 0x3c5750, EngineReadyRva = 0x2574090;
constexpr size_t StreamPathBytes = 256;
constexpr size_t TagSearchBytes = 1 << 20;

using PlayStreamFn = int(__cdecl *)(unsigned channel, const char *path, int start, int loopStart,
                                    int loopEnd, int loop);
static PlayStreamFn originalPlayStream;

struct Track {
  std::string path;
  gurumin::MusicLoop loop;
};
static std::map<std::string, Track> announced; // replacement path -> what was logged

static std::vector<uint8_t> readHead(FILE *file, size_t bytes) {
  std::vector<uint8_t> data(bytes);
  data.resize(fread(data.data(), 1, bytes, file));
  return data;
}
static uint32_t littleEndian32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24);
}
// Walks a RIFF/WAVE file's chunks for 'smpl'.
static bool readWavLoop(FILE *file, gurumin::MusicLoop &loop) {
  uint8_t header[12];
  if (fseek(file, 0, SEEK_SET) || fread(header, 1, 12, file) != 12 || memcmp(header, "RIFF", 4) ||
      memcmp(header + 8, "WAVE", 4))
    return false;
  uint8_t chunk[8];
  while (fread(chunk, 1, 8, file) == 8) {
    uint32_t size = littleEndian32(chunk + 4);
    if (!memcmp(chunk, "smpl", 4) && size < 0x10000) {
      std::vector<uint8_t> body = readHead(file, size);
      return gurumin::musicSmplLoop(body.data(), body.size(), loop);
    }
    if (fseek(file, static_cast<long>(size + (size & 1)), SEEK_CUR))
      break;
  }
  return false;
}
static gurumin::MusicLoop readLoop(const std::string &path) {
  gurumin::MusicLoop loop;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file)
    return loop;
  if (!readWavLoop(file, loop)) {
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

static int __cdecl playStreamHook(unsigned channel, const char *path, int start, int loopStart,
                                  int loopEnd, int loop) {
  std::string track = gurumin::musicTrackName(path);
  std::string replacement = track.empty() ? std::string() : mod_files::musicReplacement(track);
  if (replacement.empty())
    return originalPlayStream(channel, path, start, loopStart, loopEnd, loop);
  auto known = announced.find(replacement);
  if (known == announced.end()) {
    Track entry{streamablePath(replacement), readLoop(replacement)};
    if (entry.path.empty())
      log("Music: %s is not used, its path is longer than %u characters", replacement.c_str(),
          unsigned(StreamPathBytes - 1));
    else if (entry.loop.tagged)
      log("Music: %s <- %s (loop %d to %d)", track.c_str(), replacement.c_str(), entry.loop.start,
          entry.loop.end);
    else
      log("Music: %s <- %s (loops as a whole)", track.c_str(), replacement.c_str());
    known = announced.emplace(replacement, entry).first;
  }
  const Track &use = known->second;
  if (use.path.empty())
    return originalPlayStream(channel, path, start, loopStart, loopEnd, loop);
  int end = use.loop.end > 0 ? use.loop.end : gurumin::MusicEndOfTrack;
  return originalPlayStream(channel, use.path.c_str(), 0, use.loop.start, end, loop);
}

// push ebp; mov ebp, esp; cmp dword [sound engine ready], 0 (the address is
// relocated with the executable).
static bool codeMatches() {
  auto code = reinterpret_cast<const unsigned char *>(gameBase + PlayStreamRva);
  uint32_t readyFlag;
  memcpy(&readyFlag, code + 5, 4);
  return !memcmp(code, "\x55\x8b\xec\x83\x3d", 5) && readyFlag == gameBase + EngineReadyRva &&
         code[9] == 0;
}
static void install() {
  if (!codeMatches()) {
    log("Music: game code differs, music files off");
    return;
  }
  auto target = reinterpret_cast<void *>(gameBase + PlayStreamRva);
  auto status = MH_CreateHook(target, reinterpret_cast<void *>(playStreamHook),
                              reinterpret_cast<void **>(&originalPlayStream));
  if (status == MH_OK)
    status = MH_EnableHook(target);
  log("Music: music files %s (status %d)", status == MH_OK ? "on" : "off", status);
}
} // namespace music
