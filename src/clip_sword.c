#include <stdlib.h>

#include "clip_parts.h"
#include "hero_shape.h"
#include "rotation.h"

/* in lengths of his leg */
#define PALM 0.09f        /* from the wrist on to the middle of the fist */
#define HOLDS_UNDER 0.40f /* fists so near to each other hold one hilt */
#define LETS_GO_OVER 0.55f
#define APART_LEAST 0.05f /* nearer than that they do not tell which way the hilt goes */
#define SWINGS_FROM_LEGPS 4.0f
#define SWINGS_LEGPS 10.0f /* the point: from here on its way alone tells the edge */
#define EDGE_PER_S 6.0f
#define SMOOTH_S 0.035f /* to both sides: the fists tremble in the picture, steel does not */

static Vec3 fist_of(const ClipFrame *frame, int32_t side, Vec3 *out_forearm);
static void read_hilt(ClipFrame *frame, const ClipFrame *before, float frame_s);
static void smooth(Clip *clip, Vec3 *blade, Vec3 *edge);
static void edge_goes_first(Clip *clip, int32_t i);

bool clip_find_sword(Clip *clip) {
    for (int32_t i = 0; i < clip->frames; i++) {
        read_hilt(&clip->frame[i], i > 0 ? &clip->frame[i - 1] : NULL, clip->frame_s);
    }
    Vec3 *room = malloc(2 * (size_t)clip->frames * sizeof *room);
    if (!room) {
        return false;
    }
    smooth(clip, room, room + clip->frames);
    for (int32_t i = 1; i + 1 < clip->frames; i++) {
        edge_goes_first(clip, i);
    }
    free(room);
    return true;
}

/* The right hand is at the guard, the left at the end of the hilt: from fist to fist goes the
 * blade, if the file has not got it. The edge is where knuckles and forearms go, as far as that is
 * across the blade. When only the right hand holds it, it keeps the way it had to that forearm.
 * ponytail: the turn of the hand joint is not used; it is, once a file shows that it is good. */
static void read_hilt(ClipFrame *frame, const ClipFrame *before, float frame_s) {
    Vec3 arm[SIDE_COUNT];
    const Vec3 left = fist_of(frame, SIDE_LEFT, &arm[SIDE_LEFT]);
    const Vec3 right = fist_of(frame, SIDE_RIGHT, &arm[SIDE_RIGHT]);
    const Vec3 hilt = vec3_sub(right, left);
    const float apart = vec3_len(hilt);
    frame->left_holds = 1 - clampf((apart - HOLDS_UNDER) / (LETS_GO_OVER - HOLDS_UNDER), 0, 1);
    if (vec3_len(frame->blade) > 0) { /* it was recorded itself */
        frame->blade = vec3_norm(frame->blade);
    } else if (frame->left_holds > 0 && apart > APART_LEAST) {
        frame->blade = vec3_scale(hilt, 1 / apart);
    } else {
        frame->blade = before ? before->blade : arm[SIDE_RIGHT];
    }
    const Vec3 out = vec3_add(arm[SIDE_LEFT], arm[SIDE_RIGHT]);
    const Vec3 across = vec3_sub(out, vec3_scale(frame->blade, vec3_dot(out, frame->blade)));
    if (!before) {
        frame->edge = clip_square_to(across, frame->blade);
        return;
    }
    /* Steel does not turn about itself for nothing: the edge goes along with the blade, and gives
     * way to what the arms say, the less the more they are stretched along it. */
    const Vec3 axis = vec3_cross(before->blade, frame->blade);
    const float sine = vec3_len(axis), cosine = vec3_dot(before->blade, frame->blade);
    const Vec3 turn = sine > 1e-6f ? vec3_scale(axis, atan2f(sine, cosine) / sine) : axis;
    const Vec3 was = rotation_apply(turn, before->edge);
    const float share = 1 - expf(-EDGE_PER_S * frame_s * vec3_len(across));
    frame->edge = clip_square_to(vec3_lerp(was, vec3_norm(across), share), frame->blade);
}

static Vec3 fist_of(const ClipFrame *frame, int32_t side, Vec3 *out_forearm) {
    const Vec3 wrist = frame->at[CLIP_WRIST + side];
    *out_forearm = vec3_norm(vec3_sub(wrist, frame->at[CLIP_ELBOW + side]));
    return vec3_add(wrist, vec3_scale(*out_forearm, PALM));
}

static void smooth(Clip *clip, Vec3 *blade, Vec3 *edge) {
    const int32_t reach = (int32_t)(SMOOTH_S / clip->frame_s);
    for (int32_t i = 0; i < clip->frames; i++) {
        blade[i] = edge[i] = (Vec3){ 0, 0, 0 };
        for (int32_t k = i - reach; k <= i + reach; k++) {
            if (k >= 0 && k < clip->frames) {
                const float weight = (float)(reach + 1 - abs(k - i));
                blade[i] = vec3_add(blade[i], vec3_scale(clip->frame[k].blade, weight));
                edge[i] = vec3_add(edge[i], vec3_scale(clip->frame[k].edge, weight));
            }
        }
    }
    for (int32_t i = 0; i < clip->frames; i++) {
        clip->frame[i].blade = vec3_norm(blade[i]);
        clip->frame[i].edge = clip_square_to(edge[i], clip->frame[i].blade);
    }
}

/* A sword that cuts does so in the plane of its edge, whatever the wrists seem to say: the faster
 * the point goes, the more its way counts. Raised, it goes back first in the same plane. */
static void edge_goes_first(Clip *clip, int32_t i) {
    ClipFrame *frame = &clip->frame[i];
    const ClipFrame *before = frame - 1, *after = frame + 1;
    const Vec3 fist = vec3_sub(after->at[CLIP_WRIST + SIDE_RIGHT], before->at[CLIP_WRIST + 1]);
    const Vec3 way = vec3_add(fist, vec3_sub(after->blade, before->blade));
    const Vec3 across = vec3_sub(way, vec3_scale(frame->blade, vec3_dot(way, frame->blade)));
    const float legps = vec3_len(across) / (2 * clip->frame_s);
    const float share = shape_smooth(SWINGS_FROM_LEGPS, SWINGS_LEGPS, legps);
    const float sign = vec3_dot(across, frame->edge) < 0 ? -1.0f : 1.0f;
    const Vec3 swing = vec3_scale(vec3_norm(across), sign);
    frame->edge = clip_square_to(vec3_lerp(frame->edge, swing, share), frame->blade);
}
