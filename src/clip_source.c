#include <ctype.h>
#include <string.h>

#include "clip_parts.h"

#define NAMES_MAX 8
#define WAIST_UP 0.48f /* of the way from the hips to the neck; WAIST_TO_PELVIS_M */
#define LOOKS_AT_FRAMES 40
#define UPRIGHT 0.8f /* the pose at rest counts if he stands in it: cosine */

/* As programs and studios name them, in small letters without what stands between: * is "left" or
 * "right", ^ is "l" or "r". The first that is there is taken: an arm is before a shoulder, which
 * for some is the collarbone. */
static const char *const NAMES[][NAMES_MAX] = {
    [CLIP_HIP / 2] = { "*upleg", "*hip", "*upperleg", "upperleg^", "*thigh", "thigh^", "^leg" },
    [CLIP_KNEE / 2] = { "*leg", "*knee", "*lowerleg", "lowerleg^", "*shin", "calf^", "^knee" },
    [CLIP_ANKLE / 2] = { "*foot", "*ankle", "foot^", "^ankle" },
    [CLIP_TOE / 2] = { "*toebase", "*toe", "toes^", "toe^", "ball^", "^ball" },
    [CLIP_SHOULDER / 2] = { "*arm", "*upperarm", "upperarm^", "*uparm", "*shoulder", "^arm" },
    [CLIP_ELBOW / 2] = { "*forearm", "*elbow", "*lowerarm", "lowerarm^", "*lowarm", "^elbow" },
    [CLIP_WRIST / 2] = { "*hand", "*wrist", "hand^", "^wrist" },
};

static int32_t find_pair(const Bvh *bvh, int32_t point, int32_t side);
static int32_t find_one(const Bvh *bvh, const char *wanted);
static bool is_called(const char *name, const char *wanted, int32_t side);
static int32_t child_of(const Bvh *bvh, int32_t joint);
static void find_waist(ClipSource *source, const BvhPlace *place);
static void find_up(ClipSource *source);
static void find_sizes(ClipSource *source, const BvhPlace *place);
static void find_head(ClipSource *source);
static Vec3 point_at(const ClipSource *source, const BvhPlace *place, int32_t point);
static Vec3 z_up(const ClipSource *source, Vec3 v);
static BodyAxes chest_of(const ClipSource *source, const BvhPlace *place);

const char *clip_find_source(ClipSource *source, const Bvh *bvh) {
    *source = (ClipSource){ .bvh = bvh };
    for (int32_t point = 0; point < CLIP_WAIST; point++) {
        int32_t joint = find_pair(bvh, point, point % 2);
        if (joint < 0 && point / 2 == CLIP_TOE / 2) {
            joint = child_of(bvh, source->joint[CLIP_ANKLE + point % 2]);
        }
        if (joint < 0) {
            return "a joint of an arm or a leg is missing, or has an unknown name";
        }
        source->joint[point] = joint;
    }
    source->head = find_one(bvh, "head");
    int32_t neck = find_one(bvh, "neck");
    neck = neck < 0 && source->head >= 0 ? bvh->joint[source->head].parent : neck;
    if (source->head < 0 || neck < 0) {
        return "it has no head";
    }
    source->joint[CLIP_NECK] = neck;
    BvhPlace place[BVH_JOINTS_MAX];
    bvh_places(bvh, 0, place);
    find_waist(source, place);
    find_up(source);
    find_sizes(source, place);
    if (!(source->per_leg > 0) || !(source->arm > 0)) {
        return "his legs or arms have no length";
    }
    find_head(source);
    static const char *const BLADES[2] = { "ownblade", "otherblade" };
    for (int32_t i = 0; i < 2; i++) { /* the joint is its point, the end under it is by the guard */
        const int32_t tip = find_one(bvh, BLADES[i]);
        source->blade_tip[i] = tip;
        source->blade_guard[i] = tip < 0 ? -1 : child_of(bvh, tip);
    }
    return NULL;
}

void clip_read_frame(const ClipSource *source, int32_t frame, ClipFrame *out) {
    BvhPlace place[BVH_JOINTS_MAX];
    bvh_places(source->bvh, frame, place);
    for (int32_t point = 0; point < CLIP_OTHER; point++) {
        out->at[point] = vec3_scale(point_at(source, place, point), source->per_leg);
    }
    for (int32_t i = 0; i < 2; i++) {
        const bool is_there = source->blade_tip[i] >= 0 && source->blade_guard[i] >= 0;
        const Vec3 tip = is_there ? place[source->blade_tip[i]].at : (Vec3){ 0, 0, 0 };
        const Vec3 guard = is_there ? place[source->blade_guard[i]].at : tip;
        const Vec3 way = z_up(source, vec3_scale(vec3_sub(tip, guard), source->per_leg));
        *(i == 0 ? &out->blade : &out->other_blade) = way;
        if (i == 1 && is_there) {
            out->at[CLIP_OTHER] = vec3_scale(z_up(source, guard), source->per_leg);
        }
    }
    const BvhPlace *head = &place[source->head];
    const Vec3 ways[2] = { source->head_left, source->head_up };
    Vec3 *const to[2] = { &out->head_left, &out->head_up };
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 way =
            vec3_add(vec3_scale(head->x, ways[i].x),
                     vec3_add(vec3_scale(head->y, ways[i].y), vec3_scale(head->z, ways[i].z)));
        *to[i] = z_up(source, way);
    }
}

static int32_t find_pair(const Bvh *bvh, int32_t point, int32_t side) {
    for (int32_t n = 0; n < NAMES_MAX && NAMES[point / 2][n]; n++) {
        for (int32_t i = 0; i < bvh->joints; i++) {
            if (is_called(bvh->joint[i].name, NAMES[point / 2][n], side)) {
                return i;
            }
        }
    }
    return -1;
}

static int32_t find_one(const Bvh *bvh, const char *wanted) {
    for (int32_t i = 0; i < bvh->joints; i++) {
        if (is_called(bvh->joint[i].name, wanted, 0)) {
            return i;
        }
    }
    return -1;
}

/* "mixamorig:LeftArm", "Left_Arm" and "left arm" are the same to it */
static bool is_called(const char *name, const char *wanted, int32_t side) {
    const char *own = strrchr(name, ':');
    own = own ? own + 1 : name;
    for (; *wanted; wanted++) {
        char letter[2] = { *wanted, 0 };
        const char *part = letter;
        if (*wanted == '*') {
            part = side == SIDE_LEFT ? "left" : "right";
        } else if (*wanted == '^') {
            part = side == SIDE_LEFT ? "l" : "r";
        }
        for (; *part; part++) {
            while (*own && !isalnum((unsigned char)*own)) {
                own++;
            }
            if (tolower((unsigned char)*own) != *part) {
                return false;
            }
            own++;
        }
    }
    return *own == 0;
}

static int32_t child_of(const Bvh *bvh, int32_t joint) {
    for (int32_t i = joint + 1; i < bvh->joints; i++) {
        if (bvh->joint[i].parent == joint) {
            return i;
        }
    }
    return -1;
}

/* the joint of the spine that lies nearest to where our waist is, if there is one between */
static void find_waist(ClipSource *source, const BvhPlace *place) {
    const int32_t neck = source->joint[CLIP_NECK];
    const Vec3 hips =
        vec3_lerp(place[source->joint[CLIP_HIP]].at, place[source->joint[CLIP_HIP + 1]].at, 0.5f);
    const float whole = vec3_len(vec3_sub(place[neck].at, hips));
    float best = 0.25f;
    source->waist_share = WAIST_UP;
    for (int32_t i = source->bvh->joint[neck].parent; i >= 0; i = source->bvh->joint[i].parent) {
        const float up = vec3_len(vec3_sub(place[i].at, hips)) / fmaxf(whole, 1e-6f);
        if (fabsf(up - WAIST_UP) < best) {
            best = fabsf(up - WAIST_UP);
            source->joint[CLIP_WAIST] = i;
            source->waist_share = 0;
        }
    }
}

/* He is upright most of the time: from the feet to the neck. */
static void find_up(ClipSource *source) {
    const Bvh *bvh = source->bvh;
    Vec3 sum = { 0, 0, 0 };
    for (int32_t i = 0; i < LOOKS_AT_FRAMES; i++) {
        BvhPlace place[BVH_JOINTS_MAX];
        bvh_places(bvh, (int32_t)((int64_t)i * bvh->frames / LOOKS_AT_FRAMES), place);
        const Vec3 feet = vec3_lerp(place[source->joint[CLIP_ANKLE]].at,
                                    place[source->joint[CLIP_ANKLE + 1]].at, 0.5f);
        sum = vec3_add(sum, vec3_sub(place[source->joint[CLIP_NECK]].at, feet));
    }
    const float x = fabsf(sum.x), y = fabsf(sum.y), z = fabsf(sum.z);
    source->up = y >= x && y >= z ? 1 : z >= x ? 2 : 0;
}

static void find_sizes(ClipSource *source, const BvhPlace *place) {
    float leg = 0, arm = 0;
    for (int32_t point = CLIP_HIP; point < CLIP_ANKLE; point++) {
        const Vec3 a = place[source->joint[point]].at, b = place[source->joint[point + 2]].at;
        leg += 0.5f * vec3_len(vec3_sub(a, b));
    }
    for (int32_t point = CLIP_SHOULDER; point < CLIP_WRIST; point++) {
        const Vec3 a = place[source->joint[point]].at, b = place[source->joint[point + 2]].at;
        arm += 0.5f * vec3_len(vec3_sub(a, b));
    }
    source->per_leg = leg > 1e-6f ? 1 / leg : 0;
    source->arm = arm * source->per_leg;
}

/* Which way his head looks no joint tells. If he stands upright in the pose at rest, it looks
 * there as his body does; else that is so on the average of the whole movement. */
static void find_head(ClipSource *source) {
    const Bvh *bvh = source->bvh;
    BvhPlace place[BVH_JOINTS_MAX];
    Vec3 left = { 0, 0, 0 }, up = { 0, 0, 0 };
    bvh_places(bvh, BVH_REST, place);
    const bool stands = chest_of(source, place).up.z > UPRIGHT;
    for (int32_t i = 0; i < (stands ? 1 : LOOKS_AT_FRAMES); i++) {
        if (!stands) {
            bvh_places(bvh, (int32_t)((int64_t)i * bvh->frames / LOOKS_AT_FRAMES), place);
        }
        const BodyAxes chest = chest_of(source, place);
        const BvhPlace *head = &place[source->head];
        const Vec3 x = z_up(source, head->x), y = z_up(source, head->y), z = z_up(source, head->z);
        left = vec3_add(left, (Vec3){ vec3_dot(chest.left, x), vec3_dot(chest.left, y),
                                      vec3_dot(chest.left, z) });
        up = vec3_add(up, (Vec3){ x.z, y.z, z.z }); /* he holds it level */
    }
    source->head_left = vec3_norm(left);
    source->head_up = clip_square_to(up, source->head_left);
}

static BodyAxes chest_of(const ClipSource *source, const BvhPlace *place) {
    const Vec3 left = vec3_sub(point_at(source, place, CLIP_SHOULDER + SIDE_LEFT),
                               point_at(source, place, CLIP_SHOULDER + SIDE_RIGHT));
    return body_axes_from(
        left, vec3_sub(point_at(source, place, CLIP_NECK), point_at(source, place, CLIP_WAIST)));
}

static Vec3 point_at(const ClipSource *source, const BvhPlace *place, int32_t point) {
    if (point == CLIP_WAIST && source->waist_share > 0) {
        const Vec3 hips = vec3_lerp(point_at(source, place, CLIP_HIP),
                                    point_at(source, place, CLIP_HIP + 1), 0.5f);
        return vec3_lerp(hips, point_at(source, place, CLIP_NECK), source->waist_share);
    }
    return z_up(source, place[source->joint[point]].at);
}

/* turned, not mirrored: a right hand stays one */
static Vec3 z_up(const ClipSource *source, Vec3 v) {
    return source->up == 2   ? v
           : source->up == 1 ? (Vec3){ v.x, -v.z, v.y }
                             : (Vec3){ -v.z, v.y, v.x };
}
