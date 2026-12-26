/* glr_trees: what the card holds of the trees (look_trees.h) and the calls that draw them. Part of
 * glr_look, which has the shaders and chooses the target; each of these draws with the program in
 * use, tree_body.glsl or tree_signs.glsl. */
#ifndef GLR_TREES_H
#define GLR_TREES_H
#include <stdbool.h>
#include <stdint.h>

#include "look_trees.h"
#include "must_check.h"

MUST_CHECK bool glr_trees_init(void);
void glr_trees_shutdown(void); /* safe without glr_trees_init */
void glr_trees_upload(const LookTrees *look);
void glr_trees_draw_near(uint32_t program, const LookTrees *look);   /* the clouds near the eye */
void glr_trees_draw_bodies(uint32_t program, const LookTrees *look); /* wood and far clouds */
void glr_trees_draw_shadows(uint32_t program, const LookTrees *look, int32_t map);
void glr_trees_draw_signs(uint32_t program, const LookTrees *look);
#endif
