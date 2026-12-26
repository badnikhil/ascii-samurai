#include "glr_through.h"

#include <string.h>

#include "glr_textures.h"

#define LOOKS_EVERY 8 /* pictures, while nothing hides her */
#define HIDDEN_PX \
    150 /* so many pixels hidden and she is drawn, less than half of them and no more */

static GLuint fbo; /* the picture alone: the shader reads the depth while it draws */
static struct {
    GLuint query;
    bool is_asked, is_hidden; /* as the last answer had it */
    uint32_t pictures;
} H;

static bool is_worth_a_look(void);

bool glr_through_init(void) {
    glGenQueries(1, &H.query);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_PICTURE), 0);
    return glr_fbo_is_whole("her through things");
}

void glr_through_shutdown(void) {
    glDeleteFramebuffers(1, &fbo);
    glDeleteQueries(1, &H.query);
    memset(&H, 0, sizeof H);
    fbo = 0;
}

void glr_through_draw(const LookScene *look, const GlrPeople *people) {
    if (look->hero.vertex_count == 0 || (look->tricks_off & LOOK_THROUGH) != 0 ||
        !is_worth_a_look()) {
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const bool asks = !H.is_asked;
    if (asks) {
        glBeginQuery(GL_SAMPLES_PASSED, H.query);
    }
    if (!H.is_hidden) { /* it only counts: a spot in every fourth picture would flicker */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    }
    glr_people_draw(look, people, H.is_hidden ? PROGRAM_HER_THROUGH : PROGRAM_HER_COUNTED,
                    PASS_PICTURE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (asks) {
        glEndQuery(GL_SAMPLES_PASSED);
        H.is_asked = true;
    }
    glDisable(GL_BLEND);
}

/* PERF: she is looked for in every pixel of hers, and mostly nothing hides her. So as long as that
 * is so it is tried now and then only: what comes before her shows a few pictures later. */
static bool is_worth_a_look(void) {
    GLuint64 is_there = 0, passed = 0;
    if (H.is_asked) {
        glGetQueryObjectui64v(H.query, GL_QUERY_RESULT_AVAILABLE, &is_there);
    }
    if (is_there) {
        glGetQueryObjectui64v(H.query, GL_QUERY_RESULT, &passed);
        H.is_hidden = passed > (H.is_hidden ? HIDDEN_PX / 2 : HIDDEN_PX);
        H.is_asked = false;
    }
    return H.is_hidden || H.pictures++ % LOOKS_EVERY == 0;
}
