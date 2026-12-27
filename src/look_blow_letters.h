/* look_blow_letters: the letters that a blow leaves in the picture: how large they are, and how one
 * is added. For the files of look_blow and for look_wood. */
#ifndef LOOK_BLOW_LETTERS_H
#define LOOK_BLOW_LETTERS_H
#include "hash.h"
#include "look_scene.h"

#define LETTER_M 0.10f /* the height of a letter as the usual camera sees it, 14 pixels */
#define LETTER_USUAL_M 24.0f
#define LETTER_POWER 0.6f /* taste: close by they are larger, but not as large as they would be */
#define LETTER_BROAD 0.5f /* of its height, as the glyphs are baked */

/* In steps, so that a camera that breathes does not deal the letters anew all the time. */
static inline float letter_height(const LookScene *look) {
    const float far_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const float size = LETTER_POWER * log2f(far_m / LETTER_USUAL_M);
    const float lens = fminf(look->camera.half_view / ORBIT_HALF_VIEW, 1); /* a long one is near */
    return lens * LETTER_M * exp2f(roundf(3 * size) / 3);
}

static inline void add_letter(LookScene *look, BlowLetter letter) {
    LookBlow *out = &look->blow;
    if (out->letter_count < BLOW_LETTERS) {
        letter.pos = vec3_sub(letter.pos, look->origin);
        out->letters[out->letter_count++] = letter;
    }
}

static inline float sign_of(const char signs[5], uint32_t pick) {
    return (float)(signs[pick & 3u] - ' ');
}
#endif
