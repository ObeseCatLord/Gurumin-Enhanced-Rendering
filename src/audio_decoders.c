// Ogg Vorbis and FLAC decoding for music files (music.hpp), which the game's
// own sound engine cannot play. Built as C: the two libraries are C.
#include "audio_decoders.h"
#include <stdlib.h>
#include <string.h>

#define STB_VORBIS_NO_PUSHDATA_API
#include "../vendor/stb/stb_vorbis.c"

#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#include "../vendor/dr_libs/dr_flac.h"

int decode_ogg_file(const char *path, DecodedAudio *audio) {
  int channels = 0, rate = 0;
  short *samples = NULL;
  int frames = stb_vorbis_decode_filename(path, &channels, &rate, &samples);
  if (frames <= 0 || !samples)
    return 0;
  audio->samples = samples;
  audio->frames = (unsigned long long)frames;
  audio->channels = channels;
  audio->sample_rate = rate;
  return 1;
}

int decode_flac_file(const char *path, DecodedAudio *audio) {
  unsigned int channels = 0, rate = 0;
  drflac_uint64 frames = 0;
  short *decoded = drflac_open_file_and_read_pcm_frames_s16(path, &channels, &rate, &frames, NULL);
  if (!decoded || frames == 0)
    return 0;
  // Freed with free() like stb_vorbis output: copy out of dr_flac's allocator.
  size_t bytes = (size_t)frames * channels * sizeof(short);
  short *samples = (short *)malloc(bytes);
  if (samples)
    memcpy(samples, decoded, bytes);
  drflac_free(decoded, NULL);
  if (!samples)
    return 0;
  audio->samples = samples;
  audio->frames = frames;
  audio->channels = (int)channels;
  audio->sample_rate = (int)rate;
  return 1;
}

void free_decoded_audio(DecodedAudio *audio) {
  free(audio->samples);
  audio->samples = NULL;
}
