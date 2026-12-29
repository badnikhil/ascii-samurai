#include "glr_sky_shade.h"

#include <math.h>
#include <string.h>

#include "glr_programs.h"
#include "glr_textures.h"

#define TEXELS 256
#define SIDE_M 40.96f
#define SQUARE_M 2.56f /* it moves in these: whole texels, so that nothing on the land changes */

typedef struct { /* what it was drawn of */
    float corner_x, corner_y;
    void (*dressed_by)(LookSet *set);
    uint32_t village, bamboo;
    int32_t things, straw_gone;
} Drawn;

static struct {
    GLuint tops, tops_fbo, shares_fbo;
    Drawn drawn;
    bool is_due;
    float base_m; /* where her feet were when it was drawn */
} K;

bool glr_sky_shade_init(void) {
    memset(&K, 0, sizeof K);
    K.drawn.corner_x = -INFINITY; /* nothing yet */
    glr_unit_activate(UNIT_SKY_SHADE);
    glBindTexture(GL_TEXTURE_2D, glr_texture_of(UNIT_SKY_SHADE));
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, TEXELS, TEXELS, 0, GL_RGBA, GL_FLOAT, NULL);
    glGenFramebuffers(1, &K.shares_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, K.shares_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_SKY_SHADE), 0);
    if (!glr_fbo_is_whole("sky shade")) {
        return false;
    }
    glGenTextures(1, &K.tops);
    glr_unit_activate(UNIT_DEPTH);
    glBindTexture(GL_TEXTURE_2D, K.tops);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, TEXELS, TEXELS, 0, GL_DEPTH_COMPONENT,
                 GL_FLOAT, NULL);
    glGenFramebuffers(1, &K.tops_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, K.tops_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, K.tops, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    return glr_fbo_is_whole("tops");
}

void glr_sky_shade_shutdown(void) {
    const GLuint fbos[] = { K.tops_fbo, K.shares_fbo };
    glDeleteFramebuffers(2, fbos);
    glDeleteTextures(1, &K.tops);
}

Vec4 glr_sky_shade_follow(const LookScene *look) {
    Drawn now;
    memset(&now, 0, sizeof now); /* it is compared as a whole */
    now.corner_x = floorf(look->her.x / SQUARE_M) * SQUARE_M - SIDE_M / 2;
    now.corner_y = floorf(look->her.y / SQUARE_M) * SQUARE_M - SIDE_M / 2;
    now.dressed_by = look->dressed_by;
    now.village = look->village.changes;
    now.bamboo = look->bamboo.planted_hash;
    now.things = look->things.index_count;
    now.straw_gone = look->village.straw_gone;
    if (memcmp(&now, &K.drawn, sizeof now) != 0) {
        K.drawn = now;
        K.base_m = look->her.z;
        K.is_due = true;
    }
    return (Vec4){ now.corner_x - look->origin.x, now.corner_y - look->origin.y, 1 / SIDE_M,
                   K.base_m - look->origin.z };
}

bool glr_sky_shade_begin(const LookScene *look, Mat4 *out_from_above) {
    if (!K.is_due) {
        return false;
    }
    K.is_due = false;
    const Vec3 middle = { K.drawn.corner_x + SIDE_M / 2, K.drawn.corner_y + SIDE_M / 2, K.base_m };
    const Mat4 view =
        mat4_look(vec3_sub(middle, look->origin), (Vec3){ 0, 0, -1 }, (Vec3){ 0, 1, 0 });
    const Mat4 box = mat4_box(SIDE_M / 2, SKY_SHADE_DEEP_M);
    *out_from_above = mat4_mul(&box, &view);
    glBindFramebuffer(GL_FRAMEBUFFER, K.tops_fbo);
    glViewport(0, 0, TEXELS, TEXELS);
    glClear(GL_DEPTH_BUFFER_BIT);
    return true;
}

void glr_sky_shade_make(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, K.shares_fbo);
    glr_unit_activate(UNIT_PICTURE);
    glBindTexture(GL_TEXTURE_2D, K.tops);
    glDisable(GL_DEPTH_TEST);
    glr_program_use(PROGRAM_SKY_SHADE, PASS_PICTURE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    glBindTexture(GL_TEXTURE_2D, glr_texture_of(UNIT_PICTURE));
}
