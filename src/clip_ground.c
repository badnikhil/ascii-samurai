#include <stdlib.h>

#include "clip_parts.h"
#include "hero_shape.h"

/* in lengths of his leg, some 0.85 m */
#define FLAT_SHARE 0.10f /* of all frames the lower foot is lower than on the ground in so many */
#define STANDS_UNDER 0.06f
#define STANDS_LEGPS 0.40f /* slower than that it stands */
#define STANDS_S 0.07f     /* for shorter it only passes */

typedef struct {
    Vec3 *off;    /* of each frame: so much the foot is put aside */
    bool *stands; /* in each frame */
} Footing;

static float height_when_flat(const Clip *clip, ClipPoint point, float *scratch);
static int by_size(const void *a, const void *b);
static void find_standing(const Clip *clip, int32_t side, bool *stands);
static void hold_still(Clip *clip, int32_t side, const Footing *footing);

bool clip_set_on_ground(Clip *clip) {
    const size_t frames = (size_t)clip->frames;
    float *scratch = malloc(frames * sizeof *scratch);
    const Footing footing = { malloc(frames * sizeof(Vec3)), malloc(frames * sizeof(bool)) };
    const bool has_room = scratch && footing.off && footing.stands;
    if (has_room) {
        const float ankle = height_when_flat(clip, CLIP_ANKLE, scratch);
        const float toe = height_when_flat(clip, CLIP_TOE, scratch);
        for (int32_t i = 0; i < clip->frames; i++) {
            for (int32_t point = 0; point < CLIP_POINTS; point++) {
                const bool is_toe = point == CLIP_TOE || point == CLIP_TOE + 1;
                clip->frame[i].at[point].z -= is_toe ? toe : ankle;
            }
        }
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            find_standing(clip, side, footing.stands);
            hold_still(clip, side, &footing);
        }
    }
    free(scratch);
    free(footing.off);
    free(footing.stands);
    return has_room;
}

static float height_when_flat(const Clip *clip, ClipPoint point, float *scratch) {
    for (int32_t i = 0; i < clip->frames; i++) {
        const Vec3 *at = clip->frame[i].at;
        scratch[i] = fminf(at[point].z, at[point + 1].z);
    }
    qsort(scratch, (size_t)clip->frames, sizeof *scratch, by_size);
    return scratch[(int32_t)(FLAT_SHARE * (float)(clip->frames - 1))];
}

static int by_size(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

/* By its toes: the heel may go up while he turns on the ball of the foot. */
static void find_standing(const Clip *clip, int32_t side, bool *stands) {
    const int32_t toe = CLIP_TOE + side, last = clip->frames - 1;
    for (int32_t i = 0; i <= last; i++) {
        const int32_t a = i > 0 ? i - 1 : 0, b = i < last ? i + 1 : last;
        const Vec3 way = vec3_sub(clip->frame[b].at[toe], clip->frame[a].at[toe]);
        const float legps = vec3_len(way) / ((float)(b - a) * clip->frame_s);
        stands[i] = legps < STANDS_LEGPS && clip->frame[i].at[toe].z < STANDS_UNDER;
    }
    const int32_t least = 1 + (int32_t)(STANDS_S / clip->frame_s);
    for (int32_t i = 0, from = 0; i <= last + 1; i++) {
        if (i <= last && stands[i]) {
            continue;
        }
        for (int32_t k = from; k < i && i - from < least; k++) {
            stands[k] = false;
        }
        from = i + 1;
    }
}

/* Each time it stands it does so in one place, the mean of where the camera saw it. On its way it
 * goes over from what it was put aside at one place to what it is at the next. */
static void hold_still(Clip *clip, int32_t side, const Footing *footing) {
    const int32_t toe = CLIP_TOE + side, frames = clip->frames;
    Vec3 before = { 0, 0, 0 };
    for (int32_t i = 0; i < frames;) {
        int32_t from = i, to = i;
        while (to < frames && footing->stands[to] == footing->stands[from]) {
            to++;
        }
        if (footing->stands[from]) {
            Vec3 sum = { 0, 0, 0 };
            for (int32_t k = from; k < to; k++) {
                sum = vec3_add(sum, clip->frame[k].at[toe]);
            }
            const Vec3 place = vec3_scale(sum, 1 / (float)(to - from));
            for (int32_t k = from; k < to; k++) {
                const Vec3 at = clip->frame[k].at[toe];
                footing->off[k] = (Vec3){ place.x - at.x, place.y - at.y, -at.z };
            }
            before = footing->off[to - 1];
        } else {
            footing->off[from] = before; /* until it is known where it comes down */
        }
        i = to;
    }
    for (int32_t i = 0; i < frames;) {
        int32_t to = i;
        while (to < frames && !footing->stands[to]) {
            to++;
        }
        const Vec3 off = i < to ? footing->off[i] : (Vec3){ 0, 0, 0 };
        const Vec3 next = to < frames ? footing->off[to] : off;
        for (int32_t k = i; k < to; k++) {
            const float share = shape_smooth((float)i - 1, (float)to, (float)k);
            footing->off[k] = vec3_lerp(i > 0 ? off : next, next, share);
        }
        i = to < frames ? to + 1 : to;
    }
    for (int32_t i = 0; i < frames; i++) {
        Vec3 *at = clip->frame[i].at;
        at[toe] = vec3_add(at[toe], footing->off[i]);
        at[CLIP_ANKLE + side] = vec3_add(at[CLIP_ANKLE + side], footing->off[i]);
    }
}
