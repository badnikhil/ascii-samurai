#include "wav.h"

#include <errno.h>
#include <math.h>
#include <string.h>

#include "sound.h"

#define SAMPLE_BYTES 2
#define FRAME_BYTES (SAMPLE_BYTES * SOUND_CHANNELS)
#define HEADER_BYTES 44
#define SAMPLE_FULL 32767.0f

static void write_header(Wav *wav);
static uint8_t *put(uint8_t *at, uint32_t value, int32_t bytes);
static uint8_t *put_text(uint8_t *at, const char *four);

bool wav_open(Wav *wav, const char *path) {
    *wav = (Wav){ .file = fopen(path, "wb") };
    if (!wav->file) {
        fprintf(stderr, "wav: cannot write %s: %s\n", path, strerror(errno));
        return false;
    }
    write_header(wav); /* once more at the end, when the length is known */
    return true;
}

void wav_write(Wav *wav, const float *stereo, int32_t frames) {
    for (int32_t i = 0; i < frames * SOUND_CHANNELS; i++) {
        uint8_t bytes[SAMPLE_BYTES];
        put(bytes, (uint32_t)lrintf(stereo[i] * SAMPLE_FULL), SAMPLE_BYTES);
        fwrite(bytes, 1, sizeof bytes, wav->file);
    }
    wav->frames += (uint32_t)frames;
}

bool wav_close(Wav *wav, const char *path) {
    bool ok = fseek(wav->file, 0, SEEK_SET) == 0;
    write_header(wav);
    ok = !ferror(wav->file) && ok;
    ok = fclose(wav->file) == 0 && ok;
    wav->file = NULL;
    if (!ok) {
        fprintf(stderr, "wav: %s is not whole: %s\n", path, strerror(errno));
    }
    return ok;
}

static void write_header(Wav *wav) {
    const uint32_t data_bytes = wav->frames * FRAME_BYTES;
    uint8_t header[HEADER_BYTES], *at = header;
    at = put_text(at, "RIFF");
    at = put(at, HEADER_BYTES - 8 + data_bytes, 4);
    at = put_text(at, "WAVE");
    at = put_text(at, "fmt ");
    at = put(at, 16, 4); /* bytes of this part */
    at = put(at, 1, 2);  /* plain samples */
    at = put(at, SOUND_CHANNELS, 2);
    at = put(at, SOUND_HZ, 4);
    at = put(at, SOUND_HZ * FRAME_BYTES, 4);
    at = put(at, FRAME_BYTES, 2);
    at = put(at, 8 * SAMPLE_BYTES, 2);
    at = put_text(at, "data");
    put(at, data_bytes, 4);
    fwrite(header, 1, sizeof header, wav->file);
}

/* the lowest byte first */
static uint8_t *put(uint8_t *at, uint32_t value, int32_t bytes) {
    for (int32_t i = 0; i < bytes; i++) {
        *at++ = (uint8_t)(value >> (8 * i));
    }
    return at;
}

static uint8_t *put_text(uint8_t *at, const char *four) {
    memcpy(at, four, 4);
    return at + 4;
}
