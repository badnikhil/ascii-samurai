/* wav: the file as bytes. */
#include "check.h"

#include <stdio.h>
#include <string.h>

#include "wav.h"

TEST(file_holds_the_header_and_every_sample) {
    static const float STEREO[] = { 0, 1, -1, 0.5f };
    static const uint8_t WHOLE[] = { 'R', 'I', 'F',  'F',  44,  0,    0,    0,    'W', 'A', 'V',
                                     'E', 'f', 'm',  't',  ' ', 16,   0,    0,    0,   1,   0,
                                     2,   0,   0x80, 0xBB, 0,   0,    0x00, 0xEE, 2,   0,   4,
                                     0,   16,  0,    'd',  'a', 't',  'a',  8,    0,   0,   0,
                                     0,   0,   0xFF, 0x7F, 1,   0x80, 0x00, 0x40 };
    const char *path = test_tmp_path("two.wav");
    Wav wav;
    REQUIRE(wav_open(&wav, path));
    wav_write(&wav, STEREO, 1);
    wav_write(&wav, STEREO + 2, 1);
    CHECK(wav_close(&wav, path));
    uint8_t bytes[sizeof WHOLE + 1];
    FILE *file = fopen(path, "rb");
    REQUIRE(file);
    CHECK_INT(fread(bytes, 1, sizeof bytes, file), sizeof WHOLE);
    fclose(file);
    CHECK(memcmp(bytes, WHOLE, sizeof WHOLE) == 0);
}

/* prints one warning each */
TEST(path_that_cannot_be_written_is_refused) {
    Wav wav;
    CHECK(!wav_open(&wav, "no/such/folder/x.wav"));
}

TEST(full_disk_is_reported) {
    static const float QUIET[2 * 480] = { 0 };
    Wav wav;
    REQUIRE(wav_open(&wav, "/dev/full"));
    for (int32_t i = 0; i < 100; i++) {
        wav_write(&wav, QUIET, 480);
    }
    CHECK(!wav_close(&wav, "/dev/full"));
}
