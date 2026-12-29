/* glr_lamps: what the lamps near her see, as depth pictures, for their shadows; and the numbers of
 * lamps.glsl. Part of glr_look, which gives it its shader and its meshes. */
#ifndef GLR_LAMPS_H
#define GLR_LAMPS_H
#include <stdbool.h>
#include <stdint.h>

#include "glr_gl.h"
#include "look_scene.h"

typedef struct { /* triangles, on the card too, and where they lie from the origin */
    GLuint vao, indices;
    const SolidMesh *mesh;
    Vec3 from;
    int32_t first, count; /* of her: which of the indices there are drawn */
} LampMesh;

/* takes two texture units, from `unit` on */
MUST_CHECK bool glr_lamps_init(int32_t unit, int32_t texels);
void glr_lamps_shutdown(void);
MUST_CHECK bool glr_lamps_bind_block(GLuint program); /* in use */
void glr_lamps_upload(const LookScene *look);
typedef struct {
    LampMesh set, her, stands; /* stands: of the fires */
    LampMesh folk;             /* in the rooms of the village only */
} LampCasters;
/* Only what has changed since the last picture is drawn. */
void glr_lamps_draw(const LookScene *look, const LampCasters *casters);
/* Has the program keep what its vertices say instead of painting; once, before its first use. */
MUST_CHECK bool glr_lamps_keep_letters(GLuint program);
/* `vao`: letters, one each instance; `out` becomes their attribute 8 while lamps shine */
void glr_lamps_light_letters(const LookScene *look, GLuint program, GLuint vao, GLuint out,
                             int32_t count, Vec3 from);
/* `program`: lamp_ground.glsl; some vertex array has to be bound */
void glr_lamps_draw_ground(const LookScene *look, GLuint program);
#endif
