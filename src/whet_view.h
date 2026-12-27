/* whet_view: the camera while she kneels at her whetstone. */
#ifndef WHET_VIEW_H
#define WHET_VIEW_H
#include "scene.h"

/* While she sharpens her sword it goes close to her hands and looks from the usual side, or the
 * things round her would show their open backs; as she rises it goes back to where it was. */
bool whet_view_step(Scene *s); /* true: the picture is its own */
#endif
