/* hero_head: her face, her eyes, the hair on her head and the bow in it, as rigid forms
 * round the middle of the skull. The scarf before her face is hero_scarf.h. */
#ifndef HERO_HEAD_H
#define HERO_HEAD_H
#include "hero_form.h"

/* where the hair is tied, (forward, left, up) from the middle of the skull */
static const Vec3 HEAD_TIE_M = { -0.118f, 0, 0.056f };
/* the middle of the bow that ties it */
static const Vec3 HEAD_BOW_M = { -0.134f, 0, 0.052f };

/* the middle of her left eye, and half the size of the patch it is painted on: across, up */
static const Vec3 HEAD_EYE_M = { 0.0830f, 0.0300f, 0.0030f };
static const Vec2 HEAD_EYE_HALF_M = { 0.0205f, 0.0128f };

void hero_head_cut(void);
/* `loose`: where the ends of the strands at her temples would be, if they were a head */
void hero_head_put(FormFitting *fit, const FormFrame *head, const FormFrame *loose,
                   bool has_hat); /* then there is no bow */
#endif
