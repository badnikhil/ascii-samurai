/* glr_people: draws her and the men, who are drawn as she is, by any of the programs for them. Part
 * of the 3D picture (glr_look.c). */
#ifndef GLR_PEOPLE_H
#define GLR_PEOPLE_H
#include "glr_mesh.h"
#include "glr_programs.h"
#include "look_scene.h"

typedef struct {
    const MeshBuffers *hero, *folk; /* no bones carry the men */
    float px_per_m;                 /* of the picture, at 1 m from the eye */
} GlrPeople;

/* What PROGRAM_HER_UNDER draws into: her light and her forms (UNIT_HER_LIGHT, UNIT_HER_FORM). They
 * belong to the caller. */
MUST_CHECK bool glr_people_target_init(GLuint *out_fbo, GLuint *out_depth, int32_t width,
                                       int32_t height);
void glr_people_draw(const LookScene *look, const GlrPeople *people, ProgramId id, LookPass pass);
#endif
