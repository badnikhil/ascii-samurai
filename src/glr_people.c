#include "glr_people.h"

#include "glr_textures.h"
#include "hero_mesh.h"

/* Her finer forms have fewer triangles from here on: 14 m on 1080 lines. */
#define HER_FAR_PX_PER_M 240.0f
/* So near a hip, a knee or an ankle there may be a limb in the water. PERF: beside a brook nobody
 * wades: with 2.5 m all of the fight went by the programs with holes, 0.7 ms more */
#define WADES_M 1.0f

typedef struct { /* of the triangles on the card */
    int32_t first, count;
} IndexRange;

static void draw_bodies(const LookScene *look, const GlrPeople *people, ProgramId id,
                        LookPass pass);
static void draw_eyes(const LookScene *look, const GlrPeople *people, ProgramId id, LookPass pass);
static bool may_wade(const LookScene *look);
static IndexRange hers(const LookScene *look, const GlrPeople *people, LookPass pass);
static IndexRange eyes_within(const SolidMesh *hero, bool is_far);

bool glr_people_target_init(GLuint *out_fbo, GLuint *out_depth, int32_t width, int32_t height) {
    glGenFramebuffers(1, out_fbo);
    glGenRenderbuffers(1, out_depth);
    glBindFramebuffer(GL_FRAMEBUFFER, *out_fbo);
    glBindRenderbuffer(GL_RENDERBUFFER, *out_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, *out_depth);
    static const GLenum TARGETS[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    for (int32_t i = 0; i < 2; i++) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, TARGETS[i], GL_TEXTURE_2D,
                               glr_texture_of(UNIT_HER_LIGHT + i), 0);
    }
    glDrawBuffers(2, TARGETS);
    return glr_fbo_is_whole("her");
}

/* PERF: what is under water and what is beside an open eye is left out by a hole in the program,
 * and with that the card works out every layer of cloth, also those that others hide. So on dry
 * land all goes by programs without holes, and only her eyes by the others. */
void glr_people_draw(const LookScene *look, const GlrPeople *people, ProgramId id, LookPass pass) {
    const bool has_holes = id == PROGRAM_HER || id == PROGRAM_HER_UNDER;
    if (!has_holes || may_wade(look)) {
        draw_bodies(look, people, id, pass);
        return;
    }
    const ProgramId whole = id == PROGRAM_HER ? PROGRAM_HER_WHOLE : PROGRAM_HER_UNDER_WHOLE;
    if (id == PROGRAM_HER_UNDER) { /* PERF: how far off all is first: then only the uppermost cloth
                                      is lit */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        draw_bodies(look, people, whole, pass);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    draw_bodies(look, people, whole, pass);
    draw_eyes(look, people, id, pass);
}

static void draw_bodies(const LookScene *look, const GlrPeople *people, ProgramId id,
                        LookPass pass) {
    glr_program_use(id, pass);
    if (id == PROGRAM_MESH || id == PROGRAM_MESH_SHADOW) {
        glUniform3f(glr_program_place(id, "uFrom"), 0, 0, 0);
    }
    if (look->folk.index_count > 0 && id != PROGRAM_HER_THROUGH) {
        glBindVertexArray(people->folk->mesh_vao);
        glDrawElements(GL_TRIANGLES, look->folk.index_count, GL_UNSIGNED_INT, NULL);
    }
    if (look->hero.vertex_count > 0) {
        const IndexRange range = hers(look, people, pass);
        glBindVertexArray(people->hero->mesh_vao);
        glDrawElements(GL_TRIANGLES, range.count, GL_UNSIGNED_INT,
                       (const void *)((size_t)range.first * sizeof(uint32_t)));
    }
}

static void draw_eyes(const LookScene *look, const GlrPeople *people, ProgramId id, LookPass pass) {
    if (look->hero.vertex_count == 0) {
        return;
    }
    const IndexRange all = hers(look, people, pass);
    const IndexRange eyes = eyes_within(&look->hero, all.first > 0);
    glr_program_use(id, pass);
    glBindVertexArray(people->hero->mesh_vao);
    glDrawElements(GL_TRIANGLES, eyes.count, GL_UNSIGNED_INT,
                   (const void *)((size_t)(all.first + eyes.first) * sizeof(uint32_t)));
}

/* whether anybody is so near fresh water that a part of them may be under it */
static bool may_wade(const LookScene *look) {
    if (look->swimmer.x > 0) { /* in the sea too */
        return true;
    }
    if (!look->has_fresh) {
        return false;
    }
    if (look->sphere_count == LOOK_SPHERES) { /* perhaps not everybody has one */
        return true;
    }
    for (int32_t i = 0; i < look->sphere_count; i++) {
        const Vec4 body = look->spheres[i];
        const Vec2 at = { body.x + look->origin.x, body.y + look->origin.y };
        if (look_land_has_water_within(&look->land, at, WADES_M)) {
            return true;
        }
    }
    return false;
}

/* the finer triangles come first on the card, then the coarser ones */
static IndexRange hers(const LookScene *look, const GlrPeople *people, LookPass pass) {
    const float away_m = vec3_len(vec3_sub(look->camera.eye, look->her));
    const bool is_far = pass == PASS_SHADOW_NEAR || /* its texels are coarser than her hairs */
                        people->px_per_m < HER_FAR_PX_PER_M * away_m;
    int32_t near_count, count;
    forms_indices(false, &near_count);
    forms_indices(is_far, &count);
    return (IndexRange){ is_far ? near_count : 0, count };
}

/* Her forms are cut once and keep their triangles, so theirs are looked for once. */
static IndexRange eyes_within(const SolidMesh *hero, bool is_far) {
    static IndexRange known[2];
    IndexRange *eyes = &known[is_far];
    if (eyes->count > 0) {
        return *eyes;
    }
    int32_t count, end = 0;
    const uint32_t *index = forms_indices(is_far, &count);
    eyes->first = count;
    for (int32_t i = 0; i < count; i++) {
        if (hero->vertices[index[i]].stuff == STUFF_EYE) {
            eyes->first = i < eyes->first ? i : eyes->first;
            end = i + 1;
        }
    }
    eyes->count = end > eyes->first ? end - eyes->first : 0;
    return *eyes;
}
