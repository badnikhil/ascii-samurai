/* wav: a sound file, 16 bits, two ears, SOUND_HZ. */
#ifndef WAV_H
#define WAV_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "must_check.h"

typedef struct {
    FILE *file;
    uint32_t frames;
} Wav;

/* These say on stderr what went wrong. After a false return of wav_open nothing is held. */
MUST_CHECK bool wav_open(Wav *wav, const char *path);
void wav_write(Wav *wav, const float *stereo, int32_t frames); /* -1 .. 1; errors show in close */
MUST_CHECK bool wav_close(Wav *wav, const char *path);
#endif
