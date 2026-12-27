#include "glr_through.h"

#include <string.h>

#include "glr_textures.h"

#define NET_POINTS (40 * 40) /* NET in her_cover.glsl */
/* so much of her is hidden before the figure in the shade comes: her head and shoulders */
#define COMES_AT 0.25f
#define GOES_AT 0.16f /* and below this it goes again */
/* So many points are a rope. PERF: one or two are the edge of a man beside her: with one the pass
 * was drawn in half of the pictures of the fight. */
#define THIN_POINTS 3
#define FIGURE_TAKES_S 0.25f
#define THIN_TAKES_S 0.10f
#define LEAP_S 1.0f /* she was put somewhere else, or time was turned */

static struct {
    GLuint fbo; /* the picture alone: the shader reads the depth while it draws */
    GLuint empty_vao;
    GLuint hidden, whole; /* how many points of the net */
    bool is_asked, has_answer, comes, is_crossed;
    float figure, thin, time_s; /* 0..1: how far they have come */
} H;

static void look_at_the_answer(void);
static void ask(void);
static void count_points(GLuint query, float is_whole);
static float gone_on(float from, bool comes, float step);

bool glr_through_init(void) {
    glGenQueries(1, &H.hidden);
    glGenQueries(1, &H.whole);
    glGenVertexArrays(1, &H.empty_vao);
    glGenFramebuffers(1, &H.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, H.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           glr_texture_of(UNIT_PICTURE), 0);
    return glr_fbo_is_whole("her through things");
}

void glr_through_shutdown(void) {
    glDeleteFramebuffers(1, &H.fbo);
    glDeleteVertexArrays(1, &H.empty_vao);
    glDeleteQueries(1, &H.hidden);
    glDeleteQueries(1, &H.whole);
    memset(&H, 0, sizeof H);
}

/* PERF: mostly nothing hides her, and then only the points are asked for. */
void glr_through_draw(const LookScene *look, const GlrPeople *people) {
    if (look->hero.vertex_count == 0 || (look->tricks_off & LOOK_THROUGH) != 0) {
        return;
    }
    look_at_the_answer();
    const float by_s = look->time_s - H.time_s;
    H.time_s = look->time_s;
    const bool leaps = by_s < 0 || by_s > LEAP_S;
    H.figure = gone_on(H.figure, H.comes, leaps ? 1 : by_s / FIGURE_TAKES_S);
    H.thin = gone_on(H.thin, H.is_crossed, leaps ? 1 : by_s / THIN_TAKES_S);
    glBindFramebuffer(GL_FRAMEBUFFER, H.fbo);
    if (!H.is_asked) {
        ask();
    }
    if (H.figure <= 0 && H.thin <= 0) {
        return;
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(glr_program(PROGRAM_HER_THROUGH));
    glUniform2f(glr_program_place(PROGRAM_HER_THROUGH, "uShown"),
                H.figure * H.figure * (3 - 2 * H.figure), H.thin);
    glr_people_draw(look, people, PROGRAM_HER_THROUGH, PASS_PICTURE);
    glDisable(GL_BLEND);
}

float glr_through_figure(void) {
    return H.figure;
}

/* It comes a picture or two after the question, without waiting for the card. */
static void look_at_the_answer(void) {
    GLuint64 is_there = 0, hidden = 0, whole = 0;
    if (H.is_asked) {
        glGetQueryObjectui64v(H.whole, GL_QUERY_RESULT_AVAILABLE, &is_there);
    }
    if (!is_there) {
        return;
    }
    glGetQueryObjectui64v(H.hidden, GL_QUERY_RESULT, &hidden);
    glGetQueryObjectui64v(H.whole, GL_QUERY_RESULT, &whole);
    const float share = whole > 0 ? (float)hidden / (float)whole : 0;
    H.comes = share > (H.comes ? GOES_AT : COMES_AT);
    H.is_crossed = hidden >= THIN_POINTS;
    if (!H.has_answer) { /* the first picture of all: as it is, not on its way */
        H.figure = H.comes;
        H.thin = H.is_crossed;
        H.has_answer = true;
    }
    H.is_asked = false;
}

static void ask(void) {
    glUseProgram(glr_program(PROGRAM_HER_COVER));
    glBindVertexArray(H.empty_vao);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    count_points(H.hidden, 0);
    count_points(H.whole, 1);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    H.is_asked = true;
}

static void count_points(GLuint query, float is_whole) {
    glUniform1f(glr_program_place(PROGRAM_HER_COVER, "uWhole"), is_whole);
    glBeginQuery(GL_SAMPLES_PASSED, query);
    glDrawArrays(GL_POINTS, 0, NET_POINTS);
    glEndQuery(GL_SAMPLES_PASSED);
}

static float gone_on(float from, bool comes, float step) {
    return clampf(from + (comes ? step : -step), 0, 1);
}
