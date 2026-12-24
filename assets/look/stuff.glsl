// what she and things are made of; the numbers are hero_body.h's BodyStuff, then things, then her armour
const int SKIN = 0, SHIRT = 1, SLEEVE = 2, LEGGINGS = 3, SHOE = 4, HAIR = 5, TAIL = 6, SASH = 7;
const int SHEATH = 8, HILT = 9, COLLAR = 10, HAKAMA = 11, GUARD = 12, BLADE = 13; // 14 was her bare face
const int WOOD = 15, STONE = 16, MASK = 28, THROAT = 29, HOOD = 30, UNDER = 31, EYE = 32; // from 15 to 27 it is a thing
const int SHOJI = 40, LANTERN = 41, FLAME = 42, SET_WOOD = 43, SET_TILE = 46, SET_TATAMI = 47, SET_STONE = 49, SET_LEAF = 52, WARM_STONE = 57; // from 40 on: SET_ of look_set.h
// paper of a lantern and what burns in it: they throw no shadow by lamplight
bool lets_light_through(int stuff) { return stuff == 22 || stuff == 23 || stuff == LANTERN || stuff == FLAME; }
bool is_thing(int stuff) { return stuff >= WOOD && stuff < MASK || stuff >= SHOJI; }
const vec3 STUFF[17] = vec3[](
    vec3(240, 188, 156), vec3(222, 214, 199), vec3(222, 214, 199), vec3(32, 36, 86),
    vec3(128, 92, 72), vec3(50, 38, 50), vec3(50, 38, 50), vec3(236, 40, 44), vec3(120, 24, 34),
    vec3(92, 96, 128), vec3(236, 40, 44), vec3(74, 86, 176), vec3(224, 176, 84),
    vec3(226, 240, 255), vec3(240, 188, 156), vec3(150, 112, 74), vec3(142, 142, 150));
vec3 linear(vec3 srgb) { return pow(srgb / 255.0, vec3(2.2)); }

// Her half mask, painted in metres from the middle of the skull: x to her left, y up. edge: 0 on its edge, 1 a
// finger's breadth inside. One smooth plate of dark red lacquer: a rim of gold, a groove from each wing of the
// nose out to the jaw where two plates meet, and a small gold crest on the chin.
vec4 mask_paint(vec2 place, float edge) { // a: how much it gleams
    vec2 at = vec2(place.x - 0.5, 0.5 - place.y) * FACE_SQUARE_M, side = vec2(abs(at.x), at.y);
    float soft = clamp(fwidth(at.y), 0.0003, 0.0016);
    vec4 paint = vec4(linear(vec3(176, 20, 28)), 1.0);
    float groove = side.x - 0.0175 - 0.50 * max(-0.050 - side.y, 0.0), low = step(side.y, -0.044); // plates meet here
    paint.rgb *= mix(1.0, 0.12, low * smoothstep(soft, -soft, abs(groove) - 0.0012));
    paint.rgb *= mix(1.0, 1.9, low * smoothstep(soft, -soft, abs(groove - 0.0024) - 0.0010)); // the edge of the outer one
    paint.rgb *= mix(1.0, 0.10, smoothstep(0.74, 0.86, edge) * smoothstep(1.02, 0.90, edge)); // a shade inside the rim
    vec3 gold = linear(vec3(232, 178, 84));
    float crest = side.x / 0.0075 + abs(side.y + 0.0930) / 0.0105 - 1.0;
    paint = mix(paint, vec4(gold, 0.8), smoothstep(0.1, -0.1, crest));
    return mix(paint, vec4(gold, 0.8), smoothstep(0.78, 0.66, edge));
}

// far off they are drawn higher, or they would be less than a pixel high
vec3 eye_grown(int stuff, vec3 pos) {
    if (stuff != EYE) return pos;
    vec3 middle = distance(pos, eyes[0].xyz) < distance(pos, eyes[1].xyz) ? eyes[0].xyz : eyes[1].xyz;
    vec3 off = pos - middle; // higher, not broader: they stay two
    float far = 1.0 - close_by(screen.z / length(eye.xyz - middle));
    return middle + off * (1.0 - 0.28 * far) + up.xyz * dot(off, up.xyz) * 0.9 * far;
}
// how far a place on the patch is inside the lids: above 0 in the eye. place.x: 0 at the nose .. 1
float in_eye(vec2 place, float open) {
    float across = (place.x - 0.5) / 0.44, down = (place.y - 0.5) * 2.0;
    float lid = 0.62 * pow(max(1.0 - across * across, 0.0), 0.75);
    return min(lid * (2.0 * open - 1.0) + down, lid - down); // the upper lid comes down to the lower one
}
// what they throw on hair and mask close by
vec3 eye_light(vec3 pos, vec3 normal) {
    float sum = 0.0;
    for (int i = 0; i < 2; i++) {
        vec3 way = eyes[i].xyz - pos;
        float far2 = dot(way, way);
        sum += eyes[i].w * max(0.35 + 0.65 * dot(way, normal) / sqrt(far2 + 1e-6), 0.0) * exp(-far2 / 0.0011);
    }
    return EYE_LIGHT * sum;
}
// for things that lie so close to the cloth that it would swallow them
float nearer_m(int stuff) { return stuff == EYE ? 0.012 : 0.0; }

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
vec3 stuff_colour(int stuff, vec2 place) {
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
    if (stuff == MASK) { // outside its rim the net goes back to the skin: 25 mm above and 21 beside
        float down_m = weave.y - 0.0252;
        return inside ? vec4(0.01, 0.004, 0.005, 0.0) : mask_paint(place, min(min(weave.x, 1.0 - weave.x) * weave.z - 0.021, min(down_m, 0.20 * (MASK_DEEP_M - down_m))) / 0.010);
    }
    if (stuff == THROAT) { // pairs of red cord hold each plate to the one above
        if (inside) return vec4(linear(vec3(44, 38, 50)), 0.2);
        float down = weave.y / 0.0415, pair = abs(abs(fract(weave.x * 5.0) - 0.5) - 0.075);
        vec3 colour = mix(linear(vec3(40, 38, 54)), RED, smoothstep(0.045, 0.025, pair) * step(down, 0.62));
        return vec4(mix(colour, gold * 0.35, smoothstep(0.80, 0.84, down)), 0.4);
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
bool is_cloth(int stuff) { return stuff == SHIRT || stuff == SLEEVE || stuff == COLLAR || stuff == HAKAMA || stuff == UNDER || stuff == LEGGINGS; }
float finer_of(int stuff) { return stuff == MASK || stuff == THROAT ? 0.75 : stuff == SKIN ? 0.80 : 1.0; }
float ground_of(int stuff, float light) {
    if (stuff == MASK) return 0.85; // lacquer: a closed coat
    return mix(0.08, stuff == MASK || stuff == THROAT ? 0.55 : 0.34, smoothstep(0.35, 0.95, light));
}
// on the mask they are fine and quiet, as if under the lacquer
float ink_of(int stuff, float light) { return stuff == MASK ? 1.35 : stuff == THROAT ? 1.9 : mix(1.5, 5.5, smoothstep(0.12, 0.50, light)); }
// Letters of a row: by how long it is, in powers of two, so that the columns go on where the form gets narrow.
float cols_of(vec3 weave, float tall_m) { return exp2(max(floor(log2(max(weave.z, 1e-3) / (0.48 * tall_m)) + 0.5), 0.0)); }
// Each column starts somewhere else: rows in step would read as knitting.
vec2 letters_at(vec3 weave, int part, float cols, float tall_m) {
    float across = clamp(weave.x, 0.0, 1.0) * cols;
    return vec2(across, weave.y / tall_m + unit(hash_u(uint(across) + uint(part) * 977u)));
}
// The robe hangs: its columns sway along the folds, or they would stand in line like knitting.
bool is_robe(int stuff) { return stuff == SHIRT || stuff == SLEEVE || stuff == COLLAR; }
vec3 hung(int stuff, vec3 weave, int part) {
    if (!is_robe(stuff)) return weave;
    float sway_m = 0.022 * sin(weave.y * 17.0 + float(part)) + 0.012 * sin(weave.y * 41.0 + weave.x * 9.0);
    weave.x += clamp(sway_m / max(weave.z, 0.05), -0.12, 0.12) * 4.0 * weave.x * (1.0 - weave.x);
    return weave;
}
// and each of its letters has its own size and leans its own way; cell: which letter, at: 0..1 in it
mat2 own_way(int stuff, vec2 cell, int part) {
    if (!is_robe(stuff)) return mat2(1.0);
    uint seed = hash_at(ivec2(cell) + ivec2(0, part * 512), 191u);
    float lean = 1.1 * (unit(seed) - 0.5), size = mix(0.80, 1.35, unit(hash_u(seed)));
    return mat2(cos(lean), sin(lean), -sin(lean), cos(lean)) * size;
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
    if (is_cloth(stuff) || stuff == HAIR || stuff == TAIL || stuff == BLADE) return FALLING[seed & 7u];
    return is_smooth(stuff) || stuff == HOOD ? SMOOTH[seed & 7u] : ROUGH[seed & 7u];
}
