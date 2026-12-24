// The ground and the fresh water of the wild land. Where people keep it, it is land.glsl.
#ifdef VERTEX
out vec3 vPos;
void main() {
    bool hole;
    vPos = land_point(hole);
    gl_Position = hole ? vec4(2.0, 2.0, 2.0, 1.0) : to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
out vec4 outColour;
// One look for each GroundMaterial: earth, sand, wet sand, rock, pebbles, litter, sheaths, mud,
// trodden. They are told apart by their signs, by how close these stand and by colour; all are dim.
const int LOOKS = 9, KINDS = 5; // of signs in each
const int SIGNS[LOOKS * KINDS] = int[]( // code - 32
    14, 12,  7, 14, 14,   // earth     . , ' . .
    94, 13, 94, 14, 94,   // sand      ~ - ~ . ~
    13, 63, 14, 13, 63,   // wet sand  - _ . - _
    15, 60, 63,  3, 15,   // rock      / \ _ # /   (the way it falls says which)
    79, 47, 16, 14, 79,   // pebbles   o O 0 . o
    12,  7, 94,  2, 10,   // litter    , ' ~ " *
    15, 60, 13, 29, 15,   // sheaths   / \ - = /
    94, 63, 14, 94, 13,   // mud       ~ _ . ~ -
    26, 13, 29, 14, 13);  // trodden   : - = . -
const float SHARE[LOOKS] = float[](0.13, 0.85, 0.30, 0.62, 0.72, 0.42, 0.46, 0.34, 0.62); // of the cells with a sign
const float LOOSE[LOOKS] = float[](0.45, 0.05, 0.10, 0.10, 0.35, 0.45, 0.25, 0.20, 0.08); // 0: in rows
const vec3 TINT[LOOKS] = vec3[](
    vec3(0.42, 0.25, 0.14), vec3(0.74, 0.53, 0.24), vec3(0.27, 0.26, 0.24),
    vec3(0.27, 0.29, 0.37), vec3(0.46, 0.50, 0.52), vec3(0.62, 0.20, 0.06),
    vec3(0.62, 0.52, 0.18), vec3(0.18, 0.20, 0.11), vec3(0.66, 0.40, 0.21));
const float COARSER_M = 30.0; // from so far away the signs are twice as large, or they could not be read

// The ink of a letter of the given size on the ground. Not ink_at: that goes by the differences between pixels, and
// at the edge of a letter those leap and leave a bare line. This may also be asked in a branch.
float ink_on_ground(float glyph, vec2 at, vec2 letter_m) {
    vec2 texels = length(eye.xyz - vPos) / screen.z / letter_m * vec2(textureSize(uGlyphs, 0).xy); // in one pixel
    float wide = max(texels.x, texels.y), sharp = clamp(wide * 0.12, 0.08, 0.5);
    return smoothstep(0.42 - sharp, 0.42 + sharp, textureLod(uGlyphs, vec3(at, glyph), log2(max(wide, 1.0))).r);
}
uint ground_at(vec2 xy) {
    return min(texelFetch(uGround, ivec2(clamp(xy + origin.xy + 0.5, vec2(0.0), vec2(textureSize(uGround, 0)) - 1.0)), 0).r, uint(LOOKS - 1));
}
float patches(vec2 at) { return 0.5 + 0.25 * sin(at.x * 1.9 + 1.7 * sin(at.y * 0.9)) + 0.25 * sin(at.y * 2.3 + 1.3 * sin(at.x * 1.1)); }
// The signs of one size. Each belongs to its cell of the land and to nothing else, so none ever changes.
vec3 wild_signs(vec2 xy, float size) {
    vec2 across = right.xy, ahead = normalize(fwd.xy);
    vec2 cell_m = vec2(COL_M, ROW_M / 0.75) * size, abs_xy = xy + mod(origin.xy, 1024.0);
    vec2 grid = vec2(dot(abs_xy, across), dot(abs_xy, ahead)) / cell_m, cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 77u + uint(size)), own = hash_u(seed), more = hash_u(own);
    vec2 aside = (0.5 - at) * cell_m, centre = xy + across * aside.x + ahead * aside.y;
    vec2 fray = vec2(unit(own), unit(more)) - 0.5; // of the borders: each sign takes its kind from half a metre round
    int kind = int(ground_at(centre + fray * 1.1));
    float share = SHARE[kind];
    vec2 place = centre + origin.xy;
    if (kind == 1) { // sand lies in ripples, some of them broken
        float ripple = dot(place, ahead) * 9.0 + 1.6 * sin(dot(place, across) * 1.3) + 0.9 * sin(dot(place, across) * 3.1 + place.y * 0.7);
        share *= smoothstep(-0.1, 0.7, sin(ripple));
    } else if (kind == 3) {
        share *= mix(0.45, 1.25, patches(place));
    }
    vec4 tuft = textureLod(uTuftMap, (centre + fray * 0.4 - map.xy) / map.zw, 0.0);
    float loose = LOOSE[kind];
    vec2 off = (vec2(unit(hash_u(more)), unit(hash_u(more ^ 9u))) - 0.5) * loose;
    vec2 letter = vec2(1.0, 0.75) * (1.0 - loose * vec2(1.0, 0.6)); // of its cell
    vec2 in_letter = (vec2(at.x, 1.0 - at.y) - 0.5 - off) / letter + 0.5;
    // PERF: most of the land is black, and nothing more is asked for there. The grass stands on black too.
    if (unit(hash_u(seed ^ 3u)) > share || tuft.r >= 0.35 || max(abs(in_letter.x - 0.5), abs(in_letter.y - 0.5)) > 0.5) return vec3(0.0);
    int nth = int(more >> 5) % KINDS, glyph = SIGNS[kind * KINDS + nth];
    vec3 normal = normal_at(centre, 0.7);
    if (kind == 3 && nth < 3) { // cracks run down the rock
        vec2 down = vec2(dot(normal.xy, across), dot(normal.xy, ahead));
        glyph = abs(down.x) < 0.5 * abs(down.y) ? (nth == 0 ? 92 : 13) : down.x * down.y > 0.0 ? 15 : 60;
    }
    float ink = ink_on_ground(float(glyph), in_letter, cell_m * letter);
    if (ink < 0.02) return vec3(0.0);
    vec3 stage = stage_of(vec3(centre, height_at(centre)), normal) * mix(0.25, 1.0, stand_shade(centre, 0.0));
    float own_light = 0.65 + 0.7 * unit(hash_u(seed ^ 17u));
    if (kind == 5 && (more & 7u) == 0u) own_light *= 2.0; // a leaf that is still bright
    return TINT[kind] * (stage + 0.10) * own_light * ink;
}
vec3 wild_ground(vec2 xy) {
    float coarse = smoothstep(COARSER_M - 2.0, COARSER_M + 2.0, length(eye.xyz - her.xyz));
    vec3 seen = coarse < 1.0 ? wild_signs(xy, 1.0) * (1.0 - coarse) : vec3(0.0);
    return coarse > 0.0 ? seen + wild_signs(xy, 2.0) * coarse : seen;
}

// Marks that ride on a current: each comes up somewhere in its square of a net, goes the way of the water
// there for a moment and is gone. x: ink, y: how bright.
// PERF: no mark comes farther than one square from the middle of its own (START, LIFE_S and FASTEST_MPS in
// look_land.c see to it), so that the four nearest squares are all that a pixel has to ask.
const vec2 NET_M = vec2(0.56, 0.48), MARK_M = vec2(0.058, 0.105);
const float LIFE_S = 0.6, START = 0.44; // START: of its square, where a mark may come up
const uint LAYERS = 3u; // of marks
vec2 current_marks(vec2 xy, float bank) {
    vec2 across = right.xy, ahead = normalize(fwd.xy), abs_xy = xy + mod(origin.xy, 1024.0);
    vec2 at_m = vec2(dot(abs_xy, across), dot(abs_xy, ahead)), seen = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        vec2 cell = floor(at_m / NET_M - 0.5) + vec2(i % 2, i / 2), to = (cell + 0.5) * NET_M - at_m;
        vec2 way = water_at(xy + across * to.x + ahead * to.y).yz;
        way = vec2(dot(way, across), dot(way, ahead));
        bool is_level = abs(way.x) > 1.6 * abs(way.y), is_upright = abs(way.y) > 2.4 * abs(way.x);
        for (uint layer = 0u; layer < LAYERS; layer++) {
            uint seed = hash_at(ivec2(cell), 300u + layer);
            float age = screen.w / LIFE_S + unit(seed), part = fract(age);
            uint now = hash_u(seed ^ hash_u(uint(age)));
            vec2 start = (vec2(unit(hash_u(now)), unit(hash_u(now ^ 5u))) - 0.5) * NET_M * START;
            vec2 in_ = (-to - start - way * LIFE_S * (part - 0.5)) / MARK_M + 0.5;
            float wide = is_level ? float(1u + (now >> 10) % 3u) : 1.0; // letters
            if (unit(now) > 0.95 + bank || any(lessThan(in_, vec2(0.0))) || in_.x > wide || in_.y > 1.0) continue;
            bool odd = (now & 256u) != 0u;
            float glyph = is_level ? (odd ? 94.0 : 13.0) : is_upright ? (odd ? 8.0 : 9.0) : way.x * way.y > 0.0 ? 15.0 : 60.0;
            float ink = ink_on_ground(glyph, vec2(fract(in_.x), 1.0 - in_.y), MARK_M);
            float bright = smoothstep(0.0, 0.25, part) * smoothstep(1.0, 0.7, part) * (0.45 + 1.1 * unit(now ^ 77u));
            if (ink * bright > seen.x * seen.y) seen = vec2(ink, bright);
        }
    }
    return seen;
}
// the marks of water that stands, as on the pond of the lane
vec2 still_marks(vec2 xy, float bank) {
    vec2 abs_xy = xy + mod(origin.xy, 1024.0), grid = vec2(dot(abs_xy, right.xy) / COL_M, dot(abs_xy, normalize(fwd.xy)) / (ROW_M / 0.75));
    float row = floor(grid.y), drift = grid.x * 0.8 + 0.35 * sin(screen.w * 0.6 + row);
    uint mark = hash_at(ivec2(floor(drift), row), 9u);
    float ink = ink_on_ground(94.0, vec2(fract(drift), clamp((1.0 - fract(grid.y) - 0.14) / 0.72, 0.0, 1.0)), vec2(COL_M, ROW_M));
    return vec2(ink * step(unit(mark), mix(0.055, 0.60, bank)), 0.8);
}
// Water over the ground at vPos: the eye meets its surface before the bed. One sees the marks on it, then the
// signs of a shallow bed, and else through a hole what is mirrored.
vec3 through_water(vec4 water, float mpers) {
    vec3 way = eye.xyz - vPos;
    vec2 top = vPos.xy + way.xy * max(water.x, 0.0) / way.z;
    float bank = 1.0 - smoothstep(0.03, 0.12, water.x);
    vec2 mark = mpers > 0.05 ? current_marks(top, bank * 0.1) : still_marks(top, bank);
    vec3 bed = wild_ground(vPos.xy) * (water.x > 0.0 ? vec3(0.22, 0.38, 0.52) * exp(-7.0 * water.x) : vec3(0.6));
    if (mark.x < 0.4 && water.x > 0.0 && max(bed.r, bed.g) < 0.004) discard;
    vec3 colour = mix(vec3(0.16, 0.30, 0.52), vec3(0.24, 0.52, 0.80), lit_rgb.w);
    vec3 light = stage_of(vec3(top, vPos.z + water.x), vec3(0.0, 0.0, 1.0));
    return mix(bed, colour * (0.45 + 0.75 * light) * mark.y, mark.x);
}

void main() {
    vec4 water = water_at(vPos.xy);
    bool is_wet = water.x > 0.0 && height_at(vPos.xy) + water.x > origin.w + 0.02;
    bool is_brook = water.w > 0.45 + 0.25 * sin(1.7 * (vPos.x + origin.x) + 2.0 * sin(1.3 * (vPos.y + origin.y)));
    if (!is_wet) water.x = 0.0;
    vec3 seen = is_wet || is_brook ? through_water(water, length(water.yz)) : wild_ground(vPos.xy);
    outColour = vec4(BLACK + seen * mix(GROUND_BY_DAY, 1.0, shade_rgb.w), 1.0);
}
#endif
