/* look_whet: what stands before her while she sharpens her sword: the stone on a plank over a low
 * tub, water that darkens it and shows the lamps, the grey slurry that the blade pushes along, the
 * bucket with its ladle, and the drops. */
#ifndef LOOK_WHET_H
#define LOOK_WHET_H
struct LookFrom;
struct LookScene;
void look_whet_collect(struct LookScene *look, const struct LookFrom *from);
#endif
