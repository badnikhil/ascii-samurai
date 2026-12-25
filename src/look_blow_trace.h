/* look_blow_trace: where a mark of the blade lies on what is seen. What is solid is simpler than
 * its picture, so rays look for the faces of the scenery. */
#ifndef LOOK_BLOW_TRACE_H
#define LOOK_BLOW_TRACE_H
#include "look_scene.h"

/* Along the solid thing, and from there inwards to the first face of the scenery; if there is none
 * so near, to the nearest one about that way. Without any there is nothing to see a mark on. */
const BlowTrace *look_blow_trace(LookScene *look, const BlowMark *mark, int32_t nth);
/* it goes all the way round the thing */
bool look_blow_is_whole(const BlowMark *mark);
/* `share` of the way along the mark; one that is whole is at least least_m wide */
Vec3 look_blow_stroke_place(const BlowMark *mark, const BlowTrace *trace, float share,
                            float least_m);
#endif
