/* glr_trees: what the card holds of the trees (look_trees.h) and the calls that draw them. Part of
 * glr_look, which chooses the target. The shadows are drawn with the program in use. */
#ifndef GLR_TREES_H
#define GLR_TREES_H
#include <stdbool.h>
#include <stdint.h>

#include "look_trees.h"
#include "must_check.h"

MUST_CHECK bool glr_trees_init(void);
void glr_trees_shutdown(void); /* safe without glr_trees_init */
void glr_trees_upload(const LookTrees *look);
void glr_trees_draw(const LookTrees *look); /* the picture */
void glr_trees_draw_mirrored(const LookTrees *look); /* what a canal shows of them */
void glr_trees_draw_shadows(uint32_t program, const LookTrees *look, int32_t map);
#endif
