// g++ -std=c++17 -Wall -Wextra tests/music_rules_test.cpp -o music_rules_test && ./music_rules_test
#include "../src/music_rules.hpp"
#include <cassert>
#include <string>
#include <vector>
using namespace gurumin;

static MusicLoop loopOf(const std::string &bytes) {
  return musicTagLoop(reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size());
}

int main() {
  assert(musicTrackName("C:\\Games\\Gurumin\\bgm\\BGM05.de2") == "bgm05");
  assert(musicTrackName("bgm\\bgm01.de2") == "bgm01");
  assert(musicTrackName("C:/Games/Gurumin/BGM/bgm99.DE2") == "bgm99");
  assert(musicTrackName("C:\\Games\\Gurumin\\notbgm\\bgm05.de2").empty());
  assert(musicTrackName("C:\\Games\\Gurumin\\bgm\\bgm05.ogg").empty());
  assert(musicTrackName("C:\\Games\\Gurumin\\wav\\bgm05.de2").empty());
  assert(musicTrackName(nullptr).empty());
  assert(musicNeedsDecoding("a\\bgm05.OGG") && musicNeedsDecoding("bgm05.flac"));
  assert(!musicNeedsDecoding("bgm05.mp3") && !musicNeedsDecoding("bgm05.wav") && !musicNeedsDecoding("g"));

  // Vorbis comments: length-prefixed "NAME=value".
  MusicLoop vorbis = loopOf(std::string("\x0f\0\0\0LOOPSTART=44100\x0e\0\0\0LOOPEND=882000", 38));
  assert(vorbis.tagged && vorbis.start == 44100 && vorbis.end == 882000);
  MusicLoop length = loopOf("loopstart=1000 LoopLength=5000");
  assert(length.tagged && length.start == 1000 && length.end == 6000);
  MusicLoop startOnly = loopOf("LOOPSTART=123");
  assert(startOnly.tagged && startOnly.start == 123 && startOnly.end == 0);
  // ID3 TXXX: encoding byte, description, NUL, value.
  MusicLoop id3 = loopOf(std::string("TXXX\0\0\0\x10\0\0\x03LOOPSTART\0" "2048", 25));
  assert(id3.tagged && id3.start == 2048);
  assert(!loopOf("no tags here").tagged);
  assert(!loopOf("LOOPSTARTX=5").tagged);
  MusicLoop badEnd = loopOf("LOOPSTART=500 LOOPEND=100");
  assert(badEnd.tagged && badEnd.start == 500 && badEnd.end == 0);

  // smpl chunk: 36-byte header (loop count at 28), then loops of 24 bytes.
  uint8_t smpl[60] = {};
  smpl[28] = 1;
  smpl[36 + 8] = 0x10;           // start 16
  smpl[36 + 12] = 0x00;          // end 0x200 (inclusive)
  smpl[36 + 13] = 0x02;
  MusicLoop wav;
  assert(musicSmplLoop(smpl, sizeof(smpl), wav));
  assert(wav.start == 16 && wav.end == 0x201);
  smpl[28] = 0;
  assert(!musicSmplLoop(smpl, sizeof(smpl), wav));

  // Sample rates: a WAV fmt chunk, an MP3 frame header after an ID3 tag.
  uint8_t wavHead[36] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                         1, 0, 2, 0, 0x80, 0xbb, 0, 0};
  assert(musicSampleRate(wavHead, sizeof(wavHead)) == 48000);
  uint8_t mp3Head[16] = {'I', 'D', '3', 3, 0, 0, 0, 0, 0, 2, 0, 0, 0xff, 0xfb, 0x90, 0x64};
  assert(musicSampleRate(mp3Head, sizeof(mp3Head)) == 44100);
  mp3Head[13] = 0xf3; // MPEG 2
  mp3Head[14] = 0x94; // rate index 1
  assert(musicSampleRate(mp3Head, sizeof(mp3Head)) == 24000);
  assert(musicSampleRate(smpl, 8) == 0);

  // A chunk length near 4 GB before "fmt " used to loop for ever in 32 bits.
  uint8_t damaged[64] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'J', 'U', 'N', 'K', 0xf8, 0xff, 0xff, 0xff};
  assert(musicSampleRate(damaged, sizeof(damaged)) == 0);
  auto scan = [](const std::vector<uint8_t> &file, MusicLoop &loop) {
    return scanMusicWav(file.size(), [&](uint64_t at, uint8_t *out, size_t bytes) {
      if (at + bytes > file.size())
        return false;
      memcpy(out, file.data() + at, bytes);
      return true;
    }, loop);
  };
  MusicLoop found;
  assert(scan(std::vector<uint8_t>(damaged, damaged + sizeof(damaged)), found) == 0 && !found.tagged);
  // The format after a large chunk, then a smpl loop, then a damaged chunk.
  std::vector<uint8_t> file(wavHead, wavHead + 12);
  auto chunk = [&](const char *name, uint32_t length, const std::vector<uint8_t> &body) {
    file.insert(file.end(), name, name + 4);
    for (int i = 0; i < 4; ++i)
      file.push_back(uint8_t(length >> (8 * i)));
    file.insert(file.end(), body.begin(), body.end());
  };
  chunk("bext", 100001, std::vector<uint8_t>(100002));
  chunk("fmt ", 16, std::vector<uint8_t>(wavHead + 20, wavHead + 36));
  smpl[28] = 1;
  chunk("smpl", 60, std::vector<uint8_t>(smpl, smpl + 60));
  chunk("data", 0xfffffff8u, {});
  assert(scan(file, found) == 48000 && found.tagged && found.start == 16 && found.end == 0x201);
  assert(!loopOf("LOOPSTART=99999999999 LOOPLENGTH=5").tagged);
  return 0;
}
