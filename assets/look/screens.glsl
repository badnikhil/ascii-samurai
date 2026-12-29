// Paper doors that a blade, an arrow, a stone or fire has gone through (screens.h): what is left of one at a place.
// Asked by the picture, by the light of the sun and by the lamp in the room, so the holes let through what one sees.
layout(std140) uniform Screens {
    vec4 screen_door[SCREENS_MAX];                 // how wide and how tall its paper is; how wet; how many tears
    vec4 screen_line[SCREENS_MAX * SCREEN_TEARS];  // from, to: metres across and down
    vec4 screen_tear[SCREENS_MAX * SCREEN_TEARS];  // how far it opens; a TearKind; a number of its own
};
const float TEAR_IS_HOLE = 0.5, TEAR_IS_FIRE = 1.5; // from here up it is one
const float GLUED_M = 0.11, KERF_M = 0.005; // so far from a bar a slit is as wide as it gets; what the blade takes of a bar
const float STONE_FROM_M = 0.04, BURNS_DOWN = 2.6; // a wider hole broke the bars too; fire is so much slower downwards

float off_bars(vec2 at, vec2 size) { // metres to the nearest bar of the lattice
    vec2 pane = size / vec2(SCREEN_PANES_X, SCREEN_PANES_Y), in_m = at - floor(at / pane) * pane, near = min(in_m, pane - in_m);
    return min(near.x, near.y);
}
struct Torn { float paper, bars; bool by_fire; }; // metres to the nearest hole in each, below 0 in it
Torn torn_at(int door, vec2 at) {
    Torn torn = Torn(9.0, 9.0, false);
    vec4 of = screen_door[door];
    for (int i = door * SCREEN_TEARS; i < door * SCREEN_TEARS + int(of.w); i++) {
        vec4 line = screen_line[i], tear = screen_tear[i];
        vec2 off = at - line.xy;
        if (tear.y > TEAR_IS_FIRE) {
            off.y *= off.y > 0.0 ? BURNS_DOWN : 1.0;
            float uneven = 0.05 * sin(at.x * 31.0 + tear.z * 9.0) + 0.04 * sin(at.y * 43.0 + at.x * 17.0) + 0.03 * sin(at.x * 97.0);
            float left = length(off) * (1.0 + uneven) - tear.x;
            if (left < torn.paper) torn = Torn(left, torn.bars, true);
        } else if (tear.y > TEAR_IS_HOLE) {
            float turn = atan(off.y, off.x), wide = tear.x * (1.0 + 0.30 * sin(5.0 * turn + tear.z * 6.0) + 0.18 * sin(9.0 * turn + tear.z * 23.0));
            float left = length(off) - wide;
            if (left < torn.paper) torn.paper = left, torn.by_fire = false;
            if (tear.x > STONE_FROM_M) torn.bars = min(torn.bars, length(off) - 0.75 * tear.x);
        } else {
            vec2 way = line.zw - line.xy;
            float long2 = max(dot(way, way), 1e-6), share = clamp(dot(off, way) / long2, 0.0, 1.0), end_m = min(share, 1.0 - share) * sqrt(long2);
            float away = length(off - way * share), held = smoothstep(0.0, GLUED_M, off_bars(line.xy + way * share, of.xy)); // glued to the bars, it parts between them
            float opens = max(tear.x * mix(held, 1.0, of.z * of.z) * smoothstep(0.0, 0.05, end_m), 0.0015);
            if (away - opens < torn.paper) torn.paper = away - opens, torn.by_fire = false;
            torn.bars = min(torn.bars, away - KERF_M);
        }
    }
    return torn;
}
bool is_on_bar(vec2 at, vec2 size, float half_m) { return off_bars(at, size) < half_m; }
bool is_through(int door, vec2 at) { // does light pass there?
    Torn torn = torn_at(door, at);
    return is_on_bar(at, screen_door[door].xy, 0.5 * SCREEN_BAR_WIDE_M) ? torn.bars < 0.0 : torn.paper < 0.0;
}
