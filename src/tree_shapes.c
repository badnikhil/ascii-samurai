#include "tree_shapes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ponytail: the shapes of all trees at once, some 20 MB for an island; keep only those of the
 * squares round her when an island has ten times as many. */
bool tree_shapes_make(TreeShapes *shapes, const Trees *trees) {
    tree_shapes_free(shapes);
    TreeForm *form = malloc(sizeof *form);
    const size_t firsts = (size_t)trees->count + 1;
    shapes->first_cloud = malloc(firsts * sizeof *shapes->first_cloud);
    shapes->first_wood = malloc(firsts * sizeof *shapes->first_wood);
    bool ok = form && shapes->first_cloud && shapes->first_wood;
    int32_t clouds = 0, wood = 0, room_clouds = 0, room_wood = 0;
    for (int32_t i = 0; ok && i < trees->count; i++) {
        tree_form(&trees->items[i], form);
        if (clouds + form->cloud_count > room_clouds) {
            room_clouds = 2 * room_clouds + TREE_CLOUDS_MAX;
            TreeCloud *more = realloc(shapes->clouds, (size_t)room_clouds * sizeof *more);
            shapes->clouds = more ? more : shapes->clouds;
            ok = more != NULL;
        }
        if (ok && wood + form->wood_count > room_wood) {
            room_wood = 2 * room_wood + TREE_WOOD_MAX;
            TreeWood *more = realloc(shapes->wood, (size_t)room_wood * sizeof *more);
            shapes->wood = more ? more : shapes->wood;
            ok = more != NULL;
        }
        if (ok) {
            memcpy(&shapes->clouds[clouds], form->clouds,
                   (size_t)form->cloud_count * sizeof form->clouds[0]);
            memcpy(&shapes->wood[wood], form->wood,
                   (size_t)form->wood_count * sizeof form->wood[0]);
            shapes->first_cloud[i] = clouds;
            shapes->first_wood[i] = wood;
            clouds += form->cloud_count;
            wood += form->wood_count;
        }
    }
    free(form);
    if (!ok) {
        fprintf(stderr, "look: no memory for the shapes of %d trees\n", trees->count);
        tree_shapes_free(shapes);
        return false;
    }
    shapes->first_cloud[trees->count] = clouds;
    shapes->first_wood[trees->count] = wood;
    shapes->made_from = trees->items;
    shapes->made_count = trees->count;
    return true;
}

void tree_shapes_free(TreeShapes *shapes) {
    free(shapes->first_cloud);
    free(shapes->first_wood);
    free(shapes->clouds);
    free(shapes->wood);
    *shapes = (TreeShapes){ 0 };
}
