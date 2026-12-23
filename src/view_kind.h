/* view_kind: which projection draws the world. Shared by settings (parses it)
 * and view (dispatches on it). */
#ifndef VIEW_KIND_H
#define VIEW_KIND_H

typedef enum { VIEW_TOPDOWN, VIEW_SIDE, VIEW_WORLD, VIEW_KIND_COUNT } ViewKind;
#endif
