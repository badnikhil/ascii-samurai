#include "glr_through.h"

#include "glr_textures.h"

#define AROUND_HER_M 1.9f /* with her blade drawn, and what lies a hand beside it */

static GLuint depth_fbo, picture_fbo; /* apart: the shader reads the one while it draws the other */

static void fetch_depth(const LookScene *look, const GlrPeople *people,
                        const GlrThroughConfig *config);

bool glr_through_init(void) {
    glGenFramebuffers(1, &depth_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, depth_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_DEPTH), 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const bool has_depth = glr_fbo_is_whole("depth round her");
    glGenFramebuffers(1, &picture_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_PICTURE), 0);
    return glr_fbo_is_whole("her through things") && has_depth;
}

void glr_through_shutdown(void) {
    glDeleteFramebuffers(1, &depth_fbo);
    glDeleteFramebuffers(1, &picture_fbo);
    depth_fbo = picture_fbo = 0;
}

void glr_through_draw(const LookScene *look, const GlrPeople *people,
                      const GlrThroughConfig *config) {
    if (look->hero.vertex_count == 0 || (look->tricks_off & LOOK_THROUGH) != 0) {
        return;
    }
    fetch_depth(look, people, config);
    glBindFramebuffer(GL_FRAMEBUFFER, picture_fbo);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glr_people_draw(look, people, PROGRAM_HER_THROUGH, PASS_PICTURE);
    glDisable(GL_BLEND);
}

/* PERF: of the square round her only: a twentieth of the picture */
static void fetch_depth(const LookScene *look, const GlrPeople *people,
                        const GlrThroughConfig *config) {
    const Vec3 middle = vec3_add(vec3_sub(look->her, look->origin), (Vec3){ 0, 0, 0.9f });
    const Vec4 at = mat4_point(&look->to_screen, middle);
    if (at.w <= 0) {
        return;
    }
    const float x = (at.x / at.w * 0.5f + 0.5f) * (float)config->width;
    const float y = (at.y / at.w * 0.5f + 0.5f) * (float)config->height;
    const float half = AROUND_HER_M * people->px_per_m / at.w;
    const float right = (float)config->width, top = (float)config->height;
    const GLint x0 = (GLint)clampf(x - half, 0, right), x1 = (GLint)clampf(x + half, 0, right);
    const GLint y0 = (GLint)clampf(y - half, 0, top), y1 = (GLint)clampf(y + half, 0, top);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, config->samples_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, depth_fbo);
    glBlitFramebuffer(x0, y0, x1, y1, x0, y0, x1, y1, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}
