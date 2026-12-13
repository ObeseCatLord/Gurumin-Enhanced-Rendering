// Ogg Vorbis and FLAC files decoded to 16-bit PCM (audio_decoders.c).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

typedef struct DecodedAudio {
  short *samples;            // interleaved
  unsigned long long frames; // samples per channel
  int channels, sample_rate;
} DecodedAudio;

int decode_ogg_file(const char *path, DecodedAudio *audio);
int decode_flac_file(const char *path, DecodedAudio *audio);
void free_decoded_audio(DecodedAudio *audio);

#ifdef __cplusplus
}
#endif
