/* hero_head: her mask, the hood under it, the hair on her head and the bow in it, as rigid forms
 * round the middle of the skull. The mask is painted by assets/look/stuff.glsl. */
#ifndef HERO_HEAD_H
#define HERO_HEAD_H
#include "hero_form.h"

/* where the hair is tied, (forward, left, up) from the middle of the skull */
static const Vec3 HEAD_TIE_M = { -0.118f, 0, 0.056f };
/* the middle of the bow that ties it */
static const Vec3 HEAD_BOW_M = { -0.124f, 0, 0.082f };

void hero_head_cut(void);
/* `loose`: where the ends of the strands at her temples would be, if they were a head */
void hero_head_put(FormFitting *fit, const FormFrame *head, const FormFrame *loose);
#endif
