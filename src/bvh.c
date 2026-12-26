#include "bvh.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WORD_CHARS 64
#define BYTES_MAX (64L << 20)
#define FASTEST_FRAME_S 0.001f
#define SLOWEST_FRAME_S 0.2f
#define FARTHEST 1e5f /* any unit: nobody is so tall, nobody goes so far */
#define RAD_PER_DEG (PI_F / 180)

typedef struct {
    const char *at, *end;
    char word[WORD_CHARS];
} Reader;

static const char *read_joints(Bvh *bvh, Reader *in);
static const char *begin_joint(Bvh *bvh, Reader *in, int32_t parent, bool is_end);
static const char *read_channels(Bvh *bvh, Reader *in, BvhJoint *joint);
static const char *read_motion(Bvh *bvh, Reader *in);
static bool next_word(Reader *in);
static bool next_is(Reader *in, const char *word);
static bool next_number(Reader *in, float *out);
static bool next_count(Reader *in, int32_t most, int32_t *out);
static BvhPlace place_of(const BvhJoint *joint, const float *value, const BvhPlace *parent);
static void turn(BvhPlace *place, BvhChannel about, float rad);

const char *bvh_parse(Bvh *bvh, const char *text, size_t length) {
    memset(bvh, 0, sizeof *bvh);
    Reader in = { text, text + length, "" };
    const char *wrong = read_joints(bvh, &in);
    wrong = wrong ? wrong : read_motion(bvh, &in);
    if (wrong) {
        bvh_free(bvh);
    }
    return wrong;
}

bool bvh_load(Bvh *bvh, const char *path) {
    memset(bvh, 0, sizeof *bvh);
    const char *wrong = NULL;
    char *text = NULL;
    long bytes = -1;
    FILE *file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "bvh: %s: %s\n", path, strerror(errno));
        return false;
    }
    if (fseek(file, 0, SEEK_END) == 0) {
        bytes = ftell(file);
    }
    if (bytes < 0 || bytes > BYTES_MAX || fseek(file, 0, SEEK_SET) != 0) {
        wrong = "not a file of a sensible size";
    } else if (!(text = malloc((size_t)bytes + 1))) {
        wrong = "out of memory";
    } else if (fread(text, 1, (size_t)bytes, file) != (size_t)bytes) {
        wrong = "cannot be read to its end";
    } else {
        wrong = bvh_parse(bvh, text, (size_t)bytes);
    }
    free(text);
    fclose(file);
    if (wrong) {
        fprintf(stderr, "bvh: %s: %s\n", path, wrong);
    }
    return !wrong;
}

void bvh_free(Bvh *bvh) {
    free(bvh->value);
    memset(bvh, 0, sizeof *bvh);
}

/* HIERARCHY: a joint is open from its { to its } and those inside hang on it. */
static const char *read_joints(Bvh *bvh, Reader *in) {
    if (!next_is(in, "HIERARCHY") || !next_is(in, "ROOT")) {
        return "it does not begin with HIERARCHY and ROOT";
    }
    const char *wrong = begin_joint(bvh, in, -1, false);
    int32_t open = 0;
    while (!wrong && open >= 0) {
        if (!next_word(in)) {
            return "it ends among the joints";
        }
        BvhJoint *joint = &bvh->joint[open];
        if (!strcmp(in->word, "}")) {
            open = joint->parent;
        } else if (!strcmp(in->word, "JOINT") || !strcmp(in->word, "End")) {
            wrong = begin_joint(bvh, in, open, in->word[0] == 'E');
            open = bvh->joints - 1;
        } else if (!strcmp(in->word, "OFFSET")) {
            if (!next_number(in, &joint->offset.x) || !next_number(in, &joint->offset.y) ||
                !next_number(in, &joint->offset.z)) {
                return "an OFFSET is not three numbers";
            }
        } else if (!strcmp(in->word, "CHANNELS")) {
            wrong = read_channels(bvh, in, joint);
        } else {
            return "an unknown word among the joints";
        }
    }
    return wrong;
}

static const char *begin_joint(Bvh *bvh, Reader *in, int32_t parent, bool is_end) {
    if (bvh->joints == BVH_JOINTS_MAX) {
        return "too many joints";
    }
    BvhJoint *joint = &bvh->joint[bvh->joints++];
    joint->parent = parent;
    snprintf(joint->name, sizeof joint->name, "End");
    if (is_end) {
        return next_is(in, "Site") && next_is(in, "{") ? NULL : "an End that is no Site";
    }
    if (!next_word(in) || strlen(in->word) >= sizeof joint->name) {
        return "a joint without a name, or with too long a one";
    }
    memcpy(joint->name, in->word, strlen(in->word) + 1);
    return next_is(in, "{") ? NULL : "a joint without its {";
}

static const char *read_channels(Bvh *bvh, Reader *in, BvhJoint *joint) {
    static const char *const NAMES[] = { "Xposition", "Yposition", "Zposition",
                                         "Xrotation", "Yrotation", "Zrotation" };
    if (joint->channels > 0 || !next_count(in, 6, &joint->channels)) {
        return "CHANNELS without a number from 0 to 6, or twice";
    }
    joint->first = bvh->channels;
    bvh->channels += joint->channels;
    for (int32_t i = 0; i < joint->channels; i++) {
        uint8_t which = 0;
        const bool is_there = next_word(in);
        while (is_there && which < 6 && strcmp(in->word, NAMES[which]) != 0) {
            which++;
        }
        if (!is_there || which == 6) {
            return "an unknown channel";
        }
        joint->channel[i] = which;
    }
    return NULL;
}

static const char *read_motion(Bvh *bvh, Reader *in) {
    if (!next_is(in, "MOTION") || !next_is(in, "Frames:") ||
        !next_count(in, BVH_FRAMES_MAX, &bvh->frames) || bvh->frames < 2) {
        return "no MOTION with a sensible number of Frames:";
    }
    if (!next_is(in, "Frame") || !next_is(in, "Time:") || !next_number(in, &bvh->frame_s) ||
        bvh->frame_s < FASTEST_FRAME_S || bvh->frame_s > SLOWEST_FRAME_S) {
        return "no sensible Frame Time:";
    }
    const size_t count = (size_t)bvh->frames * (size_t)bvh->channels;
    /* a number and what parts it from the next take two characters: no more memory than that */
    if (count == 0 || count > (size_t)(in->end - in->at + 1) / 2) {
        return "it has fewer numbers than frames and channels want";
    }
    bvh->value = malloc(count * sizeof *bvh->value);
    if (!bvh->value) {
        return "out of memory";
    }
    for (size_t i = 0; i < count; i++) {
        if (!next_number(in, &bvh->value[i])) {
            return "a frame holds what is no number, or too few";
        }
    }
    return NULL;
}

/* false: there is none, or it is longer than any that belongs there */
static bool next_word(Reader *in) {
    while (in->at < in->end && strchr(" \t\r\n", *in->at)) { /* a 0 is found too: skipped */
        in->at++;
    }
    size_t chars = 0;
    while (in->at < in->end && !strchr(" \t\r\n", *in->at)) {
        if (chars + 1 >= sizeof in->word) {
            return false;
        }
        in->word[chars++] = *in->at++;
    }
    in->word[chars] = 0;
    return chars > 0;
}

static bool next_is(Reader *in, const char *word) {
    return next_word(in) && !strcmp(in->word, word);
}

static bool next_number(Reader *in, float *out) {
    char *rest;
    if (!next_word(in)) {
        return false;
    }
    *out = strtof(in->word, &rest);
    return *rest == 0 && fabsf(*out) < FARTHEST; /* no NaN is less */
}

static bool next_count(Reader *in, int32_t most, int32_t *out) {
    float number;
    if (!next_number(in, &number) || number < 0 || number > (float)most) {
        return false;
    }
    *out = (int32_t)number;
    return (float)*out == number;
}

void bvh_places(const Bvh *bvh, int32_t frame, BvhPlace out[BVH_JOINTS_MAX]) {
    static const BvhPlace WORLD = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    const float *value =
        frame == BVH_REST ? NULL : bvh->value + (ptrdiff_t)frame * (ptrdiff_t)bvh->channels;
    for (int32_t i = 0; i < bvh->joints; i++) {
        const BvhJoint *joint = &bvh->joint[i];
        out[i] = place_of(joint, value, joint->parent < 0 ? &WORLD : &out[joint->parent]);
    }
}

/* A position channel stands in place of that part of the offset, as other programs have it. */
static BvhPlace place_of(const BvhJoint *joint, const float *value, const BvhPlace *parent) {
    float off[3] = { joint->offset.x, joint->offset.y, joint->offset.z };
    BvhPlace place = *parent;
    for (int32_t i = 0; value && i < joint->channels; i++) {
        const float number = value[joint->first + i];
        if (joint->channel[i] < BVH_X) {
            off[joint->channel[i]] = number;
        } else {
            turn(&place, (BvhChannel)joint->channel[i], number * RAD_PER_DEG);
        }
    }
    place.at =
        vec3_add(parent->at,
                 vec3_add(vec3_scale(parent->x, off[0]),
                          vec3_add(vec3_scale(parent->y, off[1]), vec3_scale(parent->z, off[2]))));
    return place;
}

/* about one of its own axes, by the right hand */
static void turn(BvhPlace *place, BvhChannel about, float rad) {
    Vec3 *const axes[3] = { &place->x, &place->y, &place->z };
    Vec3 *a = axes[(about - BVH_X + 1) % 3], *b = axes[(about - BVH_X + 2) % 3];
    const float c = cosf(rad), s = sinf(rad);
    const Vec3 was = *a;
    *a = vec3_add(vec3_scale(was, c), vec3_scale(*b, s));
    *b = vec3_sub(vec3_scale(*b, c), vec3_scale(was, s));
}
