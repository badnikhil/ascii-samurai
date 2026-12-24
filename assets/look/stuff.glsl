// what she and things are made of; the numbers are hero_body.h's BodyStuff, then things, then her armour
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13; // 14 was her bare face
const int WOOD = 15, STONE = 16, MASK = 28, THROAT = 29, HOOD = 30, UNDER = 31; // from 15 to 27 it is a thing
const int SHOJI = 40, LANTERN = 41, FLAME = 42, SET_WOOD = 43, SET_TILE = 46, SET_TATAMI = 47, SET_STONE = 49, SET_LEAF = 52, WARM_STONE = 57; // from 40 on: SET_ of look_set.h
bool is_thing(int stuff) { return stuff >= WOOD && stuff < MASK || stuff >= SHOJI && stuff < 64; } // from 64 on: people
const vec3 STUFF[17] = vec3[](
    vec3(240, 188, 156), vec3(222, 214, 199), vec3(222, 214, 199), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(236, 40, 44), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(236, 40, 44), vec3(74, 86, 176), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(240, 188, 156), vec3(150, 112, 74), vec3(142, 142, 150));
// the villagers: villager_mesh.h's FolkStuff, colours of earth
const int FOLK = 64, FOLK_FACE = 65, FOLK_HAIR = 66, FOLK_WHITE_HAIR = 67, FOLK_STRAW = 68, FOLK_ASH = 69, FOLK_OCHRE = 70, FOLK_HEMP = 71;
const int FOLK_WOOD = 75, FOLK_WICKER = 76, FOLK_LEAVES = 77, FOLK_FOOT = 78; // 79 is linen
const vec3 FOLK_STUFF[16] = vec3[](
    vec3(206, 156, 122), vec3(214, 164, 130), vec3(44, 38, 38), vec3(158, 154, 148), vec3(158, 130, 80),
    vec3(112, 112, 102), vec3(136, 100, 56), vec3(146, 132, 108), vec3(58, 56, 66), vec3(52, 42, 38),
    vec3(98, 114, 140), vec3(120, 88, 56), vec3(138, 104, 60), vec3(80, 92, 50), vec3(134, 110, 68), vec3(188, 178, 156));
bool is_folk(int stuff) { return stuff >= FOLK; }
bool is_folk_cloth(int stuff) { return stuff > FOLK_STRAW && stuff < FOLK_WOOD || stuff > FOLK_FOOT; }
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// Her mask, painted in metres from the middle of the skull: x to her left, y up; hero_head.c spreads a square of
// this side over it. edge: 0 on its edge, 1 a finger's breadth inside. Two plates of dark lacquer
// with a line of gold along the edge and the seam (MASK_SEAM_UP_M), slits for the eyes, and one red
// stroke from each inner corner out and up over the brow. No mouth: a mask that shows nothing.
vec4 mask_paint(vec2 place, float edge) { // a: how much it gleams
    vec2 at = vec2(place.x - 0.5, 0.5 - place.y) * FACE_SQUARE_M, side = vec2(abs(at.x), at.y);
    float soft = clamp(fwidth(at.x), 0.0003, 0.0016);
    const vec3 RED = vec3(0.62, 0.018, 0.022);
    vec4 gold = vec4(linear(vec3(232, 178, 84)), 0.7), black = vec4(0.0);
    vec4 paint = vec4(linear(vec3(72, 64, 84)), 1.0);
    float seam = side.y - MASK_SEAM_UP_M - MASK_SEAM_RISE * max(side.x - 0.014, 0.0);
    if (seam < 0.0) paint.rgb = linear(vec3(44, 38, 50));
    // three cuts to breathe through, on each side of the keel
    float cut = abs(fract((side.x - 0.0105) / 0.0075) - 0.5) * 0.0075;
    float is_cut = step(0.0105, side.x) * step(side.x, 0.033) * smoothstep(0.0115, 0.0100, abs(side.y + 0.0700 - 0.30 * side.x));
    paint = mix(paint, black, smoothstep(0.0011 + soft, 0.0011 - soft, cut) * is_cut);
    float w = (side.x - 0.009) / 0.050, stroke = 0.0036 * smoothstep(0.0, 0.25, w) * smoothstep(1.0, 0.4, w);
    paint = mix(paint, vec4(RED, 0.6), smoothstep(soft, -soft, abs(side.y - 0.0110 - 0.36 * side.x) - stroke));
    float u = (side.x - 0.0330) / 0.0215, slit = 0.0042 * sqrt(max(1.0 - u * u, 0.0));
    float y = side.y + 0.0035 - 0.0065 * u;
    paint = mix(paint, gold, 0.8 * smoothstep(soft, -soft, abs(y) - slit - 0.0022) * step(y, 0.0));
    paint = mix(paint, black, smoothstep(soft, -soft, abs(y) - slit - 0.0009));
    paint = mix(paint, vec4(0.20, 0.26, 0.34, 0.0), 0.6 * smoothstep(0.0020 + soft, 0.0020 - soft, length(vec2(u * 0.0215 + 0.002, y))));
    paint = mix(paint, gold, smoothstep(0.0010 + soft, 0.0010 - soft, abs(seam)));
    return mix(paint, gold, smoothstep(0.55, 0.35, edge));
}
// for things that lie so close to the cloth that it would swallow them
float nearer_m(int stuff) { return 0.0; }

// How open a place on the hakama is: dark in the depth of its pleats. The same pleats as PLEATS in
// hero_drape.c: five in front, two behind.
float pleat_open(float turn_deg) {
    float from_front = turn_deg > 180.0 ? turn_deg - 360.0 : turn_deg;
    float out_ = abs(from_front), t = -1.0;
    if (out_ < 12.0) return 1.0 - smoothstep(0.62, 1.0, out_ / 12.0);
    if (out_ < 60.0) t = fract((out_ - 12.0) / 24.0);
    if (out_ > 150.0) t = (180.0 - out_) / 30.0;
    if (t < 0.0) return 0.62;
    return t < 1.0 - PLEAT_STEEP ? t / (1.0 - PLEAT_STEEP) : (1.0 - t) / PLEAT_STEEP;
}
float fold_open(int stuff, vec2 place) {
    if (stuff == SLEEVE && place.y > 1.0) return 0.45; // the lining
    if (stuff != HAKAMA) return 1.0;
    if (place.y > 1.0) return 0.25;
    return mix(1.0, 0.30 + 0.95 * pleat_open(place.x * 360.0), smoothstep(0.02, 0.35, place.y));
}
// The wrapping of the hilt: bands that cross, and between them diamonds of white ray skin.
vec3 hilt_colour(vec2 place) {
    vec2 at = vec2(place.x * 4.0, place.y * 11.0);
    float cross_ = min(abs(fract(at.x + at.y) - 0.5), abs(fract(at.x - at.y) - 0.5));
    return linear(mix(vec3(214, 206, 190), STUFF[HILT], smoothstep(0.30, 0.20, cross_)));
}
// A bare face on an egg, its front at place.x 0.25: brows, eyes, a mouth.
vec3 folk_face(vec2 place, vec3 skin) {
    vec2 at = vec2(abs(place.x - 0.25), place.y);
    float eye = smoothstep(0.036, 0.022, abs(at.y - 0.50)) * smoothstep(0.024, 0.034, at.x) * smoothstep(0.106, 0.094, at.x);
    float brow = smoothstep(0.022, 0.012, abs(at.y - 0.40 - 0.15 * at.x)) * smoothstep(0.018, 0.028, at.x) * smoothstep(0.118, 0.106, at.x);
    float mouth = smoothstep(0.018, 0.009, abs(at.y - 0.71)) * smoothstep(0.050, 0.038, at.x);
    return skin * (1.0 - 0.96 * max(max(eye, 0.85 * brow), 0.7 * mouth));
}
// A robe crossed left over right: the bare chest between its collars, the edge of the upper side down to the hem,
// and over it her apron. place as in villager_mesh.h.
vec3 folk_robe(int stuff, vec2 place, vec3 cloth) {
    float turn = place.x * 6.2831853, left_m = -0.16 * cos(turn), front = sin(turn);
    if (place.y > 2.0) return place.y > 2.93 ? cloth * 0.5 : cloth;
    if (place.y < 1.0) { // 0.44 m from the neck to the belt
        if (stuff == FOLK_ASH) cloth = linear(vec3(130, 84, 54)); // his vest
        return front > 0.0 && abs(left_m) < 0.060 - 0.62 * (0.44 * place.y - 0.03) ? linear(FOLK_STUFF[0]) * 0.8 : cloth;
    }
    float down = place.y - 1.0;
    if (stuff == FOLK_OCHRE && front > 0.0 && abs(left_m) < 0.118 && down < 0.74)
        return linear(vec3(66, 82, 118)) * (down > 0.70 || abs(left_m) > 0.108 ? 0.4 : 1.0);
    if (front > 0.0) cloth *= mix(0.15, 1.0, smoothstep(0.002, 0.009, abs(left_m + 0.075)));
    return down > 0.95 ? cloth * 0.45 : cloth;
}
vec3 folk_foot(vec2 place, vec3 straw) {
    float turn = place.x * 6.2831853, out_ = abs(cos(turn));
    bool strap = abs(0.5 * out_ - (0.86 - place.y)) < 0.055 || abs(place.y - 0.24) < 0.04;
    return sin(turn) < 0.25 || strap ? straw * 0.6 : linear(FOLK_STUFF[0]) * 0.55;
}
vec3 folk_colour(int stuff, vec2 place) {
    vec3 colour = linear(FOLK_STUFF[clamp(stuff - FOLK, 0, 15)]);
    if (stuff == FOLK_FACE) return folk_face(place, colour);
    if (stuff >= FOLK_ASH && stuff <= FOLK_HEMP) return folk_robe(stuff, place, colour);
    if (stuff == FOLK_FOOT) return folk_foot(place, colour);
    if (stuff == FOLK_STRAW) // plaited in rounds
        colour *= mix(0.55, 1.0, smoothstep(0.05, 0.20, abs(fract(place.y * 5.0) - 0.5)));
    return colour;
}
vec3 stuff_colour(int stuff, vec2 place) {
    if (is_folk(stuff)) return folk_colour(stuff, place);
    vec3 colour = linear(STUFF[stuff]);
    if (stuff == HILT) colour = hilt_colour(place);
    if (stuff == SHEATH) colour *= 1.4;
    if (stuff == HAKAMA && place.y > 0.955) colour = linear(vec3(196, 164, 92)); // a border
    if (stuff == SLEEVE && place.y > 0.945) colour = linear(vec3(236, 40, 44));
    // the inner collar is red, the outer one of the cloth of the robe, with a seam along its edge
    if (stuff == COLLAR && place.x > 1.0)
        colour = linear(STUFF[SHIRT]) * (place.x > 1.85 ? 0.30 : 0.82);
    return colour;
}
// Her head and its armour: colour, and how much it gleams. weave: see MeshVertex; inside: seen from within,
// where a plate is bare lacquer.
vec4 armour_paint(int stuff, vec2 place, vec3 weave, bool inside) {
    const vec3 RED = vec3(0.62, 0.018, 0.022);
    vec3 gold = linear(vec3(232, 178, 84)), hood = linear(vec3(40, 40, 62));
    if (stuff == MASK) { // from its rim, metres: MASK_TOP_M and MASK_FOOT_M; beside the ears the rim is 13 mm of the net
        float up_m = (0.5 - place.y) * FACE_SQUARE_M;
        return mask_paint(place, min(min(weave.x, 1.0 - weave.x) * weave.z - 0.013, min(0.069 - up_m, up_m + 0.115)) / 0.009);
    }
    if (stuff == THROAT) { // pairs of red cord hold each plate to the one above
        if (inside) return vec4(linear(vec3(44, 38, 50)), 0.2);
        float down = weave.y / 0.0415, pair = abs(abs(fract(weave.x * 5.0) - 0.5) - 0.075);
        vec3 colour = mix(linear(vec3(58, 50, 66)), RED, smoothstep(0.045, 0.025, pair) * step(down, 0.62));
        return vec4(mix(colour, gold, smoothstep(0.76, 0.80, down)), 0.6);
    }
    if (stuff == UNDER) { // NECK in hero_dress.c: from 0.606 m down to 0.330
        float up_m = 0.606 - 0.276 * place.y, left_m = 0.075 * sin(place.x * 6.2831853);
        float soft = clamp(fwidth(up_m), 0.0003, 0.002);
        // two white edges that cross, the left one over the right one
        float over_ = left_m - 0.80 * (up_m - 0.470), under_ = -left_m - 0.80 * (up_m - 0.470);
        float open_ = min(over_, under_); // above both of them the hood shows
        if (cos(place.x * 6.2831853) < 0.0) open_ = 0.505 - up_m;
        vec3 white = linear(vec3(232, 230, 224)) * mix(0.35, 1.0, smoothstep(0.0, 0.003, abs(over_)));
        return vec4(mix(hood, white, smoothstep(-soft, soft, min(max(open_, max(over_, under_) * step(up_m, 0.470)), 0.505 - up_m))), 0.0);
    }
    return vec4(hood, 0.0);
}

// HER SIGNS: a dark ground closes her outline and carries the folds, the signs on it carry the light.
const float LETTER_M = 0.064; // THE size of her letters at the usual distance, USUAL_M away: 9 px of 1080
const float USUAL_M = 24.0;
bool is_smooth(int stuff) { return stuff == MASK || stuff == THROAT || stuff == SKIN || stuff == BLADE; }
bool is_cloth(int stuff) { return stuff == SHIRT || stuff == SLEEVE || stuff == COLLAR || stuff == HAKAMA || stuff == UNDER || stuff == LEGGINGS || is_folk_cloth(stuff); }
float finer_of(int stuff) { return stuff == FOLK_FACE ? 0.55 : is_folk(stuff) ? 1.10 : stuff == MASK || stuff == THROAT ? 0.50 : stuff == SKIN ? 0.70 : 1.0; }
float ground_of(int stuff, float light) { if (is_folk(stuff)) return mix(0.07, stuff == FOLK_FACE ? 0.70 : 0.30, smoothstep(0.25, 0.80, light));
    return mix(0.08, stuff == MASK || stuff == THROAT ? 0.55 : 0.34, smoothstep(0.35, 0.95, light)); }
// on the mask they are fine and quiet: its slits and its seam must show through them
float ink_of(int stuff, float light) { if (is_folk(stuff)) return stuff == FOLK_FACE ? 1.5 : mix(1.4, 4.2, smoothstep(0.12, 0.50, light));
    return stuff == MASK || stuff == THROAT ? 1.9 : mix(1.5, 5.5, smoothstep(0.12, 0.50, light)); }
// Letters of a row: by how long it is, in powers of two, so that the columns go on where the form gets narrow.
float cols_of(vec3 weave, float tall_m) { return exp2(max(floor(log2(max(weave.z, 1e-3) / (0.48 * tall_m)) + 0.5), 0.0)); }
// Each column starts somewhere else: rows in step would read as knitting.
vec2 letters_at(vec3 weave, int part, float cols, float tall_m) {
    float across = clamp(weave.x, 0.0, 1.0) * cols;
    return vec2(across, weave.y / tall_m + unit(hash_u(uint(across) + uint(part) * 977u)));
}
// bold: 0 thin .. 1 heavy; light makes a letter heavier, not another one
float glyph_ink(float glyph, vec2 at, vec2 dx, vec2 dy, float bold) {
    float ink = 0.0; // four looks into the pixel at a sharper picture of the letter: crisp, and it does not dance
    for (int i = 0; i < 4; i++) {
        vec2 off = vec2(i & 1, i >> 1) * 0.5 - 0.25;
        vec2 in_cell = clamp(at + dx * off.x + dy * off.y, 0.0, 1.0);
        ink += smoothstep(mix(0.34, 0.04, bold), mix(0.62, 0.30, bold), textureGrad(uGlyphs, vec3(in_cell, glyph), dx * 0.35, dy * 0.35).r);
    }
    return ink * 0.25;
}
// Which sign stands in a cell: by its place in the cloth and nothing else, so that it stays the same letter while she
// moves and the light goes over it. What falls has signs that fall with it: rows of x and = read as knitting.
float glyph_for(int stuff, vec2 cell, int part) {
    uint seed = hash_at(ivec2(cell) + ivec2(0, part * 512), 77u);
    const float FALLING[8] = float[](15.0, 60.0, 1.0, 8.0, 9.0, 73.0, 17.0, 92.0); // / \ ! ( ) i 1 |
    const float SMOOTH[8] = float[](13.0, 29.0, 26.0, 13.0, 29.0, 94.0, 11.0, 13.0); // - = : - = ~ + -
    const float ROUGH[8] = float[](88.0, 11.0, 29.0, 3.0, 5.0, 10.0, 40.0, 79.0); // x + = # % * H o
    if (is_cloth(stuff) || stuff == HAIR || stuff == TAIL || stuff == BLADE || stuff == FOLK_HAIR || stuff == FOLK_WHITE_HAIR) return FALLING[seed & 7u];
    return is_smooth(stuff) || stuff == HOOD || stuff == FOLK || stuff == FOLK_FACE || stuff == FOLK_WOOD ? SMOOTH[seed & 7u] : ROUGH[seed & 7u];
}
