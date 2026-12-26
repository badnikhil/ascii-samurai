#include "villager_draw.h"

#include "villager_day.h"

#define BRIGHTNESS 0.7f /* less than she */

static FigureBox box_of(const Villager *v, float alpha) {
    return (FigureBox){
        entity_at(&v->body, alpha), v->body.radius_m, v->body.height_m, BRIGHTNESS, 0, FIGURE_PERSON
    };
}

void villagers_draw_topdown(const Villagers *folk, const ViewFrame *frame, ViewOut *out) {
    for (int32_t i = 0; i < folk->count; i++) {
        if (villager_is_in(&folk->all[i])) {
            continue;
        }
        draw_figure_box(&out->fine, frame, box_of(&folk->all[i], frame->alpha));
    }
}

void villagers_draw_side(const Villagers *folk, const ViewFrame *frame, ViewOut *out) {
    for (int32_t i = 0; i < folk->count; i++) {
        if (villager_is_in(&folk->all[i])) {
            continue;
        }
        draw_figure_box_in_slab(&out->fine, frame, box_of(&folk->all[i], frame->alpha));
    }
}

void villagers_cast_shadows(const Villagers *folk, float alpha, Shadows *out) {
    for (int32_t i = 0; i < folk->count; i++) {
        if (villager_is_in(&folk->all[i])) {
            continue;
        }
        const FigureBox box = box_of(&folk->all[i], alpha);
        Vec3 low = box.feet, high = box.feet;
        low.z += box.radius_m;
        high.z += box.height_m - box.radius_m;
        shadow_add_rod(out, low, box.radius_m, high, box.radius_m);
    }
}
