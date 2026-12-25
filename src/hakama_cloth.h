/* hakama_cloth: what her hakama does that no other cloth of hers does (hero_cloth.h): the shape it
 * is sewn to, standing and seated, its pressed pleats, and her legs that stay inside it. */
#ifndef HAKAMA_CLOTH_H
#define HAKAMA_CLOTH_H
#include <stdint.h>

#include "hero_body.h"
#include "hero_cloth.h"

#define HAKAMA_COLS 12
#define HAKAMA_ROWS 5
#define HAKAMA_FOLD 0.50f /* how wide its pleats are folded, against the open cloth */

/* Round the pelvis, forward the first column, then counter-clockwise. The pleats are sewn together
 * at the waist: from there the cloth opens at once, and then little by little to the hem. */
Vec3 hakama_cloth_open_place(int32_t col, int32_t row);
/* the same for one who sits on her heels */
Vec3 hakama_cloth_seated_place(int32_t col, int32_t row);
/* Pleats are pressed: the cloth goes back into them by itself, to the same A round her every time
 * she stands. The pull is weak, a third of its weight 15 cm off: a stride or a wind does not feel
 * it. */
void hakama_cloth_press_pleats(HeroCloth *outfit, const BodyPose *pose, float dt_s);
/* Cloth does not go through cloth: no column of the hakama gets past the next one round her. Where
 * one did, it hung from the wrong side of its neighbour for as long as she stood. */
void hakama_cloth_keep_in_order(HeroCloth *outfit, const BodyPose *pose);
/* A row stays round the places on her legs that it reaches when she stands: every column outside
 * both legs, as the hull of the two. So no leg can step out of it and it never gets into a
 * tangle. */
void hakama_cloth_keep_legs_inside(HeroCloth *outfit, const BodyPose *pose);
#endif
