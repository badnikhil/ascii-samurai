// The village: flat faces of wood, thatch, paper and stone. A letter belongs to its place on its face; on every
// face they are counted so that whole ones fit. Farther away one letter stands where four stood.
const int DARK = 0, TIMBER = 1, BOARDS = 2, THATCH = 3, THATCH_END = 4, BUNDLE = 5, PLASTER = 6, PAPER = 7, DOOR = 8;
const int TILE = 9, BLOCK = 10, SOIL = 11, LEAF = 12, FISH = 13, RED = 14, CANE = 15, WHITE = 16, LOGS = 17, STEP = 18, ON_RIBS = 19, FRESH = 20, TORN = 21, TARGET = 22, CLAY = 23, GRAIN = 24, CUT_PAPER = 25, CUT_PAPER_BACK = 26, PAPER_STRIP = 27, ROPE = 28, BRONZE = 29; // as FaceStuff
#ifdef VERTEX
layout(location = 0) in vec3 aAboveLeft;
layout(location = 1) in vec3 aAboveRight;
layout(location = 2) in vec3 aBelowLeft;
layout(location = 3) in vec3 aBelowRight;
layout(location = 4) in uvec2 aCount; // letters across and down at the usual distance
layout(location = 5) in uvec4 aKind;  // stuff, glow, 1 + the lamp behind it; w: how far a tear is open
layout(location = 6) in uint aSeed;
layout(location = 7) in vec4 aAbovePart; // of a face that was cut: where its corners are now, two each,
layout(location = 8) in vec4 aBelowPart; // 0..1 across and down; the letters stay where they were
layout(location = 9) in vec2 aCharred; // how black from fire, 0..1, and up to which height
layout(location = 10) in vec4 aBurnt; // of a house on fire, at its corners: 0..1 of it is gone; 0 of all else
uniform vec3 uFrom; // the middle of the village
uniform int uPass;  // 0 the picture, 1 + n shadow map n
out vec3 vPos;
out vec2 vAt; // metres across and down
flat out vec3 vAcross, vDown, vNormal;
flat out vec2 vSize, vCount;
flat out float vGlow, vTorn;
flat out int vDoor; // of a door that is torn: its number in Screens
flat out vec2 vCharred;
flat out int vStuff;
flat out uint vSeed;
out vec2 vSides; // how far in from its left and its right end, metres
out float vBurnt;
float in_from(vec3 at, vec3 above, vec3 below, vec3 way) { // the ends of a roof slant
    vec3 end = normalize(below - above);
    return dot(at - above, normalize(way - end * dot(way, end)));
}
void main() {
    vec3 corner[4] = vec3[](aAboveLeft, aAboveRight, aBelowLeft, aBelowRight);
    const int WHICH[6] = int[](0, 2, 1, 1, 2, 3);
    vec3 above = corner[1] - corner[0], below = corner[3] - corner[2];
    vAcross = normalize(above + below);
    vec3 fall = 0.5 * (corner[2] - corner[0] + corner[3] - corner[1]);
    vec3 down = fall - vAcross * dot(fall, vAcross);
    vDown = normalize(down);
    vNormal = normalize(cross(vDown, vAcross));
    vec3 left = dot(above, above) > dot(below, below) ? corner[0] : corner[2]; // the end of the longer edge
    vec2 part[4] = vec2[](aAbovePart.xy, aAbovePart.zw, aBelowPart.xy, aBelowPart.zw), share = part[WHICH[gl_VertexID % 6]];
    vec3 at = mix(mix(corner[0], corner[1], share.x), mix(corner[2], corner[3], share.x), share.y);
    vAt = vec2(dot(at - left, vAcross), dot(at - corner[0], vDown));
    vSize = vec2(max(length(above), length(below)), length(down));
    vCount = vec2(aCount);
    vStuff = int(aKind.x);
    vGlow = float(aKind.y) / 255.0 * (aKind.z == 0u ? 1.0 : lamp_state[aKind.z - 1u].w);
    vTorn = float(aKind.w) / 255.0;
    vDoor = int(aKind.w) - 1;
    vCharred = vec2(aCharred.x, aCharred.y + uFrom.z);
    vSeed = aSeed;
    float burnt[4] = float[](aBurnt.x, aBurnt.y, aBurnt.z, aBurnt.w); // the RTX takes no moving index into an attribute
    vBurnt = burnt[WHICH[gl_VertexID % 6]];
    vSides = vec2(in_from(at, corner[0], corner[2], vAcross), in_from(at, corner[1], corner[3], -vAcross));
    vPos = at + uFrom;
    if (uPass == 0 && has_snow()) { // it lies on the roofs like a quilt, and its edge is seen at the eaves
        bool is_top = vNormal.z > 0.30 && (vStuff == THATCH || vStuff == TILE || vStuff == BUNDLE), is_end = vStuff == THATCH_END && WHICH[gl_VertexID % 6] < 2;
        float on = is_top ? snow_on_thing(vPos, vNormal, true) : is_end ? snow_lies.x : 0.0;
        vPos.z += on;
        if (is_end) vAt.y -= on;
    }
    gl_Position = (uPass == 0 ? to_screen : to_shadow[max(uPass, 1) - 1]) * vec4(vPos, 1.0);
    // a wall or roof that turns its back to the eye is behind its own house, unless that is on fire and has holes; small things are open, or have two sides
    if (uPass == 0 && aBurnt.x == 0.0 && vSize.x * vSize.y > 0.6 && dot(vNormal, eye.xyz - vPos) < 0.0) gl_Position = vec4(0.0, 0.0, -9.0, 1.0);
    if (uPass != 0 && dot(aBurnt, vec4(0.25)) > 0.6) gl_Position = vec4(0.0, 0.0, -9.0, 1.0); // more holes than straw: the sun comes through
    if (uPass != 0 && vStuff == STEP) gl_Position = vec4(0.0, 0.0, -9.0, 1.0); // its round form is cut out of a square, and that would be its shadow
}
#else
in vec3 vPos;
in vec2 vAt;
flat in vec3 vAcross, vDown, vNormal;
flat in vec2 vSize, vCount;
flat in float vGlow, vTorn;
flat in int vDoor;
flat in vec2 vCharred;
flat in int vStuff;
flat in uint vSeed;
in vec2 vSides;
in float vBurnt;
uniform int uPass;
uniform bool uOnlyDepth;
out vec4 outColour;
float charred = 0.0; // here: how black fire has made it, 0..1; set first in main
// the materials of the house in the lane (MADE_OF in things.glsl), so that all houses are of one country
const vec3 WOOD_IS = vec3(0.50, 0.33, 0.20), BEAM_IS = vec3(0.24, 0.17, 0.14), PLASTER_IS = vec3(0.86, 0.82, 0.74), TILE_IS = vec3(0.24, 0.30, 0.46);
const vec3 FRESH_IS = vec3(0.62, 0.45, 0.28); // wood that was cut just now: paler, and it read as a flame on the post
const vec3 STRAW_IS = vec3(0.78, 0.54, 0.19), STONE_IS = vec3(0.42, 0.43, 0.48), RED_IS = vec3(0.62, 0.07, 0.05), BAMBOO_IS = vec3(0.42, 0.53, 0.14);
const vec3 SHOJI_IS = vec3(0.92, 0.88, 0.76), SHOJI_DARK = vec3(0.95, 0.27, 0.045), SHOJI_HOT = vec3(1.60, 0.92, 0.38); // by day; lit from behind
const float THIN = 0.14; // straw with less than this left (left_by_fire) is only stalks
const float SOOT_FROM_M = 0.7, SOOT_MOST = 0.65;
const vec3 CLAY_IS = vec3(0.52, 0.25, 0.14), GLAZE_IS = vec3(0.50, 0.44, 0.22), RAW_IS = vec3(0.74, 0.46, 0.30), RICE_IS = vec3(0.95, 0.91, 0.78);
const vec3 BRONZE_IS = vec3(0.30, 0.27, 0.15), VERDIGRIS_IS = vec3(0.17, 0.33, 0.25); // rubbed bright where it stands out, green in the hollows
const vec3 NIGHT_BODY = vec3(0.0009, 0.0010, 0.0018);

// code - 32, four in a number (see FOUR); none of these can spell a word
float eight_of(uvec2 signs, uint pick) { return one_of((pick & 4u) == 0u ? signs.x : signs.y, pick); }
const uvec3 STRAW = uvec3(FOUR(7, 26, 1, 15), FOUR(92, 60, 1, 9), FOUR(92, 15, 8, 92)); // ' : ! / | \\ ! ) | / ( |
const uvec2 PLANED = uvec2(FOUR(29, 29, 3, 29), FOUR(40, 29, 3, 29)); // = = # = H = # =
const uvec2 OLD = uvec2(FOUR(92, 92, 76, 92), FOUR(1, 26, 92, 92));   // | | l | ! : | |
const uvec2 LIME = uvec2(FOUR(26, 26, 5, 26), FOUR(27, 26, 5, 14));   // : : % : ; : % .
const uvec2 BEAMS = uvec2(FOUR(29, 29, 13, 29), FOUR(29, 94, 29, 13));        // = = - = = ~
const uvec2 WORN = uvec2(FOUR(24, 6, 32, 22), FOUR(16, 3, 5, 24));    // 8 & @ 6 0 # % 8
const uvec2 CLODS = uvec2(FOUR(5, 67, 79, 26), FOUR(88, 11, 5, 67));  // % c o : x + % c
const uvec2 PANE = uvec2(FOUR(24, 6, 32, 3), FOUR(24, 6, 3, 32)); // 8 & @ #
const uvec2 POT = uvec2(FOUR(5, 79, 5, 24), FOUR(16, 5, 79, 5));   // % o % 8 0 % o %
const uvec2 CAST = uvec2(FOUR(26, 14, 26, 27), FOUR(13, 26, 14, 29)); // : . : ; - : . =
const uint KNOBS = FOUR(32, 16, 32, 47);  // @ 0 @ O
const uint KERNELS = FOUR(8, 79, 9, 16); // ( o ) 0
const uint LOG_ENDS = FOUR(16, 32, 16, 79);             // 0 @ 0 o
const uint GREEN = FOUR(86, 57, 9, 8);                  // v Y ) (

bool is_line(float cell, float step_m, float every_m) { return floor((cell + 0.5) * step_m / every_m) != floor((cell - 0.5) * step_m / every_m); }
struct Letter { float glyph; vec3 colour; float bright; }; // bright: of the letter against others of its kind

// straw that hangs down in courses, with moss on the old parts; cut off straight at the eaves
Letter thatch(vec2 at_m, float any, float other) {
    float old = 0.5 + 0.25 * sin(at_m.x * 0.8 + 1.9 * sin(at_m.y * 0.7 + unit(vSeed) * 6.0)) + 0.25 * sin(at_m.y * 1.3 + at_m.x * 0.45);
    vec3 colour = mix(STRAW_IS, vec3(0.25, 0.36, 0.14), 0.75 * smoothstep(0.60, 0.88, old));
    float course = fract(at_m.y / 0.62 + 0.05 * sin(at_m.x * 2.3) + 0.03 * sin(at_m.x * 7.1)); // each lies over the next one below
    float bright = mix(0.30, 1.05, smoothstep(0.0, 0.75, course)) * mix(0.60, 1.10, other);
    if (vSize.y - at_m.y < 0.16) bright = 1.35;
    return Letter(one_of(any < 0.3333 ? STRAW.x : any < 0.6667 ? STRAW.y : STRAW.z, uint(any * 12.0)), colour, bright);
}
// what stands or lies flat on a wall, a floor or a roof; the cell chooses the sign, the light only dims it
Letter letter_of(vec2 cell, vec2 count, vec2 at_m, uint seed) {
    float any = unit(seed), other = unit(hash_u(seed ^ 5u));
    bool is_long = vSize.x > vSize.y * 2.0, is_edge = cell.y < 0.5 || cell.y > count.y - 1.5;
    float uneven = mix(0.80, 1.20, other);
    if (vStuff == TIMBER) return Letter(is_long ? eight_of(BEAMS, seed) : (seed & 3u) == 0u ? 40.0 : eight_of(OLD, seed), mix(BEAM_IS, WOOD_IS, 0.35), 1.35 * uneven);
    if (vStuff == BOARDS && vGlow > 0.5) return Letter(eight_of(PLANED, seed), WOOD_IS, 1.25 * mix(0.85, 1.15, unit(hash_at(ivec2(cell.y, 3), vSeed)))); // each row a board
    if (vStuff == BOARDS && is_long && vSize.y < 0.2) return Letter(29.0, WOOD_IS, 1.4 * uneven);
    if (vStuff == BOARDS) return Letter(eight_of(OLD, seed), mix(BEAM_IS, WOOD_IS, 0.5 * unit(hash_at(ivec2(cell.x, 3), vSeed))), 1.1 * uneven);
    if (vStuff == DOOR) return is_line(cell.y, vSize.y / count.y, 0.47) || is_edge ? Letter(29.0, WOOD_IS, 1.5) : Letter(eight_of(OLD, seed), mix(BEAM_IS, WOOD_IS, 0.5), 0.9 * uneven);
    if (vStuff == THATCH) return thatch(at_m, any, other);
    if (vStuff == THATCH_END) return Letter(eight_of(CLODS, seed), STRAW_IS, 0.9 * uneven);
    if (vStuff == BUNDLE) return Letter(is_line(cell.x, vSize.x / count.x, 0.35) ? 92.0 : eight_of(BEAMS, seed), mix(BEAM_IS, STRAW_IS, 0.55), 1.0 * uneven);
    if (vStuff == PLASTER) return Letter(eight_of(LIME, seed), PLASTER_IS, 0.75 * uneven);
    if (vStuff == TILE) return vSize.y - at_m.y < 0.17 ? Letter(16.0, TILE_IS, 1.5) : Letter(53.0, TILE_IS, uneven); // 0 at the eaves, U
    if (vStuff == BLOCK) return is_edge && abs(vNormal.z) > 0.7 ? Letter(29.0, STONE_IS, 1.5) : Letter(eight_of(WORN, seed), STONE_IS, mix(0.45, 1.0, other * other));
    if (vStuff == FRESH) return Letter(eight_of(BEAMS, seed), FRESH_IS, 1.6 * uneven);
    if (vStuff == TARGET) { // each sign is of one ring; the middle is red
        float ring = length(at_m - 0.5 * vSize) / (0.5 * vSize.x);
        if (ring > 1.0) return Letter(eight_of(CLODS, seed), STRAW_IS, 0.5 * uneven);
        return ring < 0.27 ? Letter(32.0, RED_IS, 2.4) : ring < 0.62 ? Letter(3.0, vec3(0.05, 0.05, 0.08), uneven) : Letter(79.0, SHOJI_IS, uneven); // @ # o
    }
    if (vStuff == CLAY && vGlow > 0.5) return Letter(eight_of(LIME, seed), RAW_IS, 1.1 * uneven); // inside, and where it broke
    if (vStuff == CLAY) { // glaze has run down from the shoulder in tongues
        float runs = smoothstep(0.24, 0.32, vGlow + 0.09 * (unit(hash_at(ivec2(cell.x, 9), vSeed)) - 0.5));
        return Letter(eight_of(POT, seed), mix(CLAY_IS, GLAZE_IS, runs), mix(1.15, 1.5, runs) * uneven);
    }
    if (vStuff == BRONZE) { // as SEAT, BOSS and BAND in look_bell.c
        float ring = length(at_m - 0.5 * vSize) / (0.5 * vSize.x);
        if (vGlow > 0.8 && ring < 1.0) return Letter(ring < 0.35 ? 32.0 : ring < 0.75 ? 10.0 : 79.0, BRONZE_IS, ring < 0.35 ? 4.6 : 3.4); // @ * o: a lotus
        if (vGlow > 0.5 && vGlow < 0.8) return Letter(one_of(KNOBS, vSeed), BRONZE_IS, 5.0);
        if (vGlow > 0.2 && vGlow < 0.5) return Letter(is_long || vSize.y < 0.2 ? 29.0 : 40.0, BRONZE_IS, 3.0 * uneven);
        return Letter(eight_of(CAST, seed), mix(VERDIGRIS_IS, BRONZE_IS, 0.6 * other), 2.0 * uneven);
    }
    if (vStuff == GRAIN) return Letter(one_of(KERNELS, seed), RICE_IS, 1.25 * mix(0.55, 1.15, other));
    if (vStuff == SOIL) return Letter(eight_of(CLODS, seed), vec3(0.46, 0.27, 0.14), mix(0.45, 1.0, other));
    if (vStuff == LOGS) return Letter(one_of(LOG_ENDS, seed), WOOD_IS, 1.2 * uneven);
    if (vStuff == RED) return Letter(is_long ? 29.0 : (seed & 3u) == 0u ? 40.0 : 92.0, RED_IS, 1.35 * uneven);
    if (vStuff == ROPE) return Letter((int(cell.x + cell.y) & 1) == 0 ? 51.0 : 15.0, mix(STRAW_IS, WOOD_IS, 0.25), 1.8 * uneven); // S / S /: the strands of laid rope
    if (vStuff == CANE) return Letter(is_long ? 29.0 : 92.0, mix(BAMBOO_IS, STRAW_IS, 0.6 * unit(vSeed)), 1.0);
    if (vStuff == LEAF) return Letter(one_of(GREEN, vSeed), mix(vec3(0.16, 0.38, 0.10), vec3(0.36, 0.62, 0.20), unit(hash_u(vSeed))), 1.0);
    if (vStuff == FISH) return Letter((seed & 1u) == 0u ? 8.0 : 9.0, vec3(0.74, 0.78, 0.84), 1.5 * uneven); // ( ) : scales
    if (vStuff == WHITE) return Letter((vSeed & 1u) == 0u ? 28.0 : 30.0, vec3(0.95, 0.95, 0.92), 1.2); // < >: folded paper
    return Letter(0.0, vec3(0.10, 0.10, 0.13), 0.5);
}

// a sheet of paper behind thin bars; the light stands low in the room
vec3 paper(vec2 at_m, vec2 dx_m, vec2 dy_m, vec3 stage) { // at_m: so that its letters stand upright
    float px_m = length(dy_m) + 1e-5, day = 1.0 - paper_lit(0u);
    vec2 panes = max(floor(vSize / max(vec2(0.42, 0.36), 13.0 * px_m) + 0.5), 1.0), pane_m = vSize / panes;
    vec2 pane = floor(at_m / pane_m), in_m = at_m - pane * pane_m, bar_m = vec2(max(0.018, 0.9 * px_m));
    vec2 clear_m = pane_m - 2.0 * bar_m, letters = max(floor(clear_m / max(vec2(0.066, 0.100), vec2(4.5, 8.0) * px_m) + 0.5), 1.0);
    vec2 q = (in_m - bar_m) / clear_m * letters, cell = floor(q);
    vec3 fill = mix(max(vec3(0.110, 0.032, 0.006) * vGlow, NIGHT_BODY), vec3(0.20, 0.18, 0.14) * 0.8, day);
    if (any(lessThan(in_m, bar_m)) || any(greaterThan(in_m, pane_m - bar_m))) return BEAM_IS * stage * 0.10;
    uint seed = hash_at(ivec2(cell + pane * 8.0), vSeed);
    vec2 share = (pane * pane_m + (cell + 0.5) / letters * clear_m) / vSize - vec2(0.5, 0.65);
    float tone = 0.35 + 0.85 * exp(-1.6 * dot(share, share));
    vec3 lit = mix(SHOJI_DARK, SHOJI_HOT, clamp(tone - 0.2, 0.0, 1.0)) * tone * 0.80 * vGlow;
    vec3 sign = mix(max(lit, SHOJI_IS * stage * 0.25), SHOJI_IS * (0.86 + 0.14 * stage) * 0.42, day);
    float ink = glyph_ink(eight_of(PANE, seed), q - cell, dx_m / clear_m * letters, dy_m / clear_m * letters, 0.5); // 8 & @ #
    return mix(fill, sign, ink);
}

// Paper on ribs of bamboo: rows of = and -, and on it, painted dark, a crest: three leaves in a ring. The signs are too
// small and too even to be read as text.
vec3 paper_on_ribs(vec2 dx_m, vec2 dy_m, vec3 stage) {
    float px_m = length(dy_m) + 1e-5, day = 1.0 - paper_lit(0u);
    vec2 cells = max(floor(vSize / max(vec2(0.0165, 0.0230), vec2(4.0, 6.0) * px_m) + 0.5), 1.0), q = vAt / vSize * cells, cell = floor(q);
    vec2 at = ((cell + 0.5) / cells - 0.5) * vSize;
    float r = length(at), leaf = cos(1.5 * atan(at.x, at.y)), big = 0.115 * step(12.0, cells.x);
    bool is_ring = r < big && r > big * 0.80, is_leaf = r > big * 0.10 && r < big * 0.68 * abs(leaf);
    bool is_rib = mod(cell.y, 3.0) < 0.5;
    float tone = 0.45 + 0.75 * exp(-14.0 * dot(at, at)); // the flame is behind the middle
    vec3 hot = mix(SHOJI_DARK, SHOJI_HOT, clamp(tone - 0.2, 0.0, 1.0)) * tone * 1.10 * vGlow;
    vec3 fill = mix(max(max(hot * 0.42, NIGHT_BODY), SHOJI_IS * stage * 0.16), vec3(0.20, 0.18, 0.14) * 0.8, day); // out, it is still pale paper
    vec3 plain = mix(max(hot, SHOJI_IS * stage * 0.55), SHOJI_IS * 0.40, day) * (is_rib ? 0.55 : 1.0);
    vec3 paint = mix(max(vec3(0.30, 0.035, 0.012) * vGlow, RED_IS * stage * 0.16), RED_IS * 0.25, day);
    bool is_crest = is_ring || is_leaf;
    float sign = is_crest ? (is_ring ? 79.0 : 10.0) : is_rib ? 29.0 : 13.0; // o * = -
    float ink = glyph_ink(sign, q - cell, dx_m / vSize * cells, dy_m / vSize * cells, 0.5);
    vec3 seen = mix(is_crest ? paint * 0.35 : fill, is_crest ? paint : plain, ink);
    if (vStuff != TORN) return seen;
    // a tear runs up from the lower edge, in rags; a few ribs still cross it
    float along = floor(q.x / 2.0), beside = abs((q.x / cells.x) - mix(0.25, 0.75, unit(vSeed)));
    float rag = 1.1 * vTorn - 0.15 - 3.2 * beside + 0.25 * (unit(hash_at(ivec2(along, 7), vSeed)) - 0.5);
    rag += 4.0 * charred * charred; // fire eats on from the tear, black and glowing along its rim, until only the ribs are left
    float over_hole = 1.0 - (cell.y + 0.5) / cells.y - rag;
    if (over_hole < 0.0) return NIGHT_BODY + (is_rib ? BEAM_IS * stage * 0.6 * ink : vec3(0.0));
    return charred <= 0.0 ? seen : over_hole < 0.06 ? GLOWING * max(ink, 0.2) : seen * smoothstep(0.0, 0.5, over_hole);
}

// a flat stone, worn: a line of signs along its rim, a few thrown inside
vec4 flat_stone(vec2 dx_m, vec2 dy_m, vec3 stage) {
    vec2 at = (vAt / vSize - 0.5) * 2.0;
    float turn = atan(at.y, at.x), own = unit(vSeed), px = length(dy_m) / vSize.y * 2.0;
    float reach = 0.90 + 0.06 * sin(2.0 * turn + own * 6.3) + 0.04 * sin(3.0 * turn + own * 21.0);
    float out_ = length(at) / reach;
    if (out_ > 1.0) return vec4(0.0);
    vec3 paint = mix(STONE_IS, vec3(0.50, 0.42, 0.33), step(0.6, unit(hash_u(vSeed)))) * stage * mix(0.55, 1.0, lamps_left());
    if (vGlow < 0.5) return vec4(paint * 0.035, 1.0); // its side
    float mean_m = 0.25 * (vSize.x + vSize.y), rim = max(0.075, 5.0 * px * mean_m) / mean_m;
    float around = max(floor(6.2832 * mean_m / max(0.085, 9.0 * px * mean_m)), 8.0);
    if (out_ > 1.0 - rim) {
        vec2 q = vec2((turn / 6.2832 + 0.5) * around, (1.0 - out_) / rim);
        return vec4(mix(paint * 0.10, paint * 1.5, ink_at(29.0, vec2(fract(q.x), clamp(q.y, 0.0, 1.0)))), 1.0);
    }
    vec2 step_m = max(vec2(0.075, 0.100), vec2(5.0, 8.0) * length(dy_m)), q = vAt / step_m;
    q.x += unit(hash_at(ivec2(floor(q.y), 5), vSeed));
    uint seed = hash_at(ivec2(floor(q)), vSeed);
    float any = unit(seed), moss = smoothstep(0.55, 0.8, 0.5 + 0.5 * sin(at.x * 3.0 + own * 9.0) * sin(at.y * 2.6 + own * 17.0));
    float ink = glyph_ink(eight_of(WORN, seed >> 8u), fract(q), dx_m / step_m, dy_m / step_m, 0.3);
    vec3 sign = mix(paint, vec3(0.19, 0.36, 0.05) * stage, moss) * mix(0.30, 1.0, any * any);
    return vec4(mix(paint * 0.10, sign, ink), 1.0);
}

// Snow on a roof. x: how far a place lies inside the edge of the snow, metres, below 0 where it is bare; y: how high
// the snow is there. It breaks off at the eaves in an uneven rim, some of it has slid off, and it is thick low down.
float along_eaves(vec2 at_m) { return dot(vPos.xy + origin.xy - vAcross.xy * (vAt.x - at_m.x), normalize(vAcross.xy)); } // the same for the roof and its cut edge
uniform vec4 uSlabs[2 * ROOF_SLABS]; // two each: the middle of its eaves and the way along them; half its breadth (below 0: on the other side), from eaves to ridge, so far down, how bare
uniform int uSlabCount;
struct Slid { float free, down; }; // how far a place lies inside the snow, metres, below 0 where it has slid off; how far that which lies there has come down
// level: metres; faces: the way the slope looks
Slid beside_slid(vec2 xy, vec2 faces) {
    float left = sheltered(xy).w; // what slid long ago, and what a hearth or a fire has melted
    Slid here = Slid(left > 0.97 ? 3.0 : 0.95 * (left - 0.5) + 0.30 * (rough_at(to_world(xy), 3.1) - 0.5), 0.0);
    for (int i = 0; i < uSlabCount; i++) {
        vec4 at = uSlabs[2 * i], is = uSlabs[2 * i + 1];
        vec2 off = xy - at.xy, up_roof = sign(is.x) * vec2(-at.w, at.z), on = vec2(dot(off, at.zw), dot(off, up_roof));
        float aside = abs(on.x) - abs(is.x) - 0.26 * (rough_at(on + float(i) * 3.0, 2.9) - 0.5);
        if (dot(faces, up_roof) > -0.1 || aside > 1.0 || is.w < 0.3) continue;
        float over = is.y - is.z - on.y; // so far under the upper edge of the slab now
        if (is.z >= is.y) over = -9.0;
        here.free = min(here.free, max(aside, over));
        if (aside < 0.0 && over > 0.0) here.down = is.z;
        if (over > 0.0) here.free = min(here.free, abs(aside)); // it has torn off there
    }
    return here;
}
float broken_off(float along) { return 0.42 * smoothstep(0.60, 0.72, rough_at(vec2(along, 3.7), 34.0) + 0.10 * (rough_at(vec2(along, 9.1), 5.0) - 0.5)); } // here and there the rim itself is gone
vec2 roof_snow(vec2 at_m, float deep) {
    vec2 to = at_m - vAt;
    Slid slid = beside_slid(vPos.xy + vAcross.xy * to.x + vDown.xy * to.y, vNormal.xy);
    float along = along_eaves(at_m), low = vSize.y - at_m.y, free = slid.free;
    if (vStuff == TILE || vSides.x + vSides.y < vSize.x - 0.3) free = min(free, low - broken_off(along) + 0.12); // the upper part of a slope is a rectangle and has no eaves
    float ends = min(vSides.x + to.x, vSides.y - to.x), thick = deep * mix(0.75, 1.35, smoothstep(vSize.y, 0.0, low));
    vec2 on_roof = vec2(along, low + slid.down * 1.4); // its lumps come down with it
    float high = thick * (1.0 - exp(-max(free, 0.0) / 0.09)) * (1.0 - 0.55 * exp(-max(ends, 0.0) / 0.16)); // blown thin over the edges
    high += 0.26 * rough_at(on_roof, 23.0) + 0.055 * rough_at(on_roof + 4.0, 6.3) + 0.012 * sin(at_m.y * 10.1 + 5.0 * rough_at(on_roof, 13.0)); // and the old straw under it is not even
    return vec2(free, high);
}
// Fire takes a house letter by letter. x: how much of this one is left, below 0 it is gone; y: how much of the thing is
// burnt here. Paper goes at once, straw soon, the canes under it and boards late; posts, plaster and stone stay.
vec2 left_by_fire(vec2 cell, vec2 to_middle) {
    mat2 on_screen = mat2(dFdx(vAt), dFdy(vAt)); // from there to the middle of the letter: all of it burns alike
    vec2 off = abs(determinant(on_screen)) > 1e-10 ? inverse(on_screen) * to_middle : vec2(0.0);
    float burnt = clamp(vBurnt + clamp(dot(off, vec2(dFdx(vBurnt), dFdy(vBurnt))), -0.15, 0.15), 0.0, 1.0);
    vec2 goes = vStuff == PAPER ? vec2(0.04, 0.22) : vStuff == THATCH || vStuff == THATCH_END || vStuff == BUNDLE ? vec2(0.25, 0.80)
              : vStuff == CANE ? vec2(0.60, 0.98) : vStuff == BOARDS || vStuff == DOOR || vStuff == LOGS ? vec2(0.35, 0.95) : vec2(9.0);
    return vec2(mix(goes.x, goes.y, unit(hash_at(ivec2(cell), vSeed ^ 13u))) - burnt, burnt);
}
vec2 on_door() { return vStuff == CUT_PAPER_BACK ? vec2(vAt.x, vSize.y - vAt.y) : vAt; }
// A paper door that something went through: the same letters, with holes in them. The light behind shows brightest
// where the paper is cut, and a bar that was cut shows pale wood.
const float EDGE_M = 0.022, CUT_END_M = 0.016;
vec4 torn_paper(vec2 dx_m, vec2 dy_m, vec3 stage) {
    vec2 at = on_door();
    Torn torn = torn_at(vDoor, at);
    bool is_bar = is_on_bar(at, vSize, max(0.5 * SCREEN_BAR_WIDE_M, 0.9 * length(dy_m)));
    if (is_bar ? torn.bars < 0.0 : torn.paper < 0.0) return vec4(0.0);
    vec3 seen = paper(vStuff == CUT_PAPER_BACK ? vSize - vAt : vAt, dx_m, dy_m, stage) * (1.0 - 0.45 * screen_door[vDoor].z);
    if (is_bar && torn.bars < CUT_END_M) { // pale wood where the blade went, in small signs
        vec2 q = at / vec2(0.010, 0.015);
        float ink = glyph_ink(eight_of(BEAMS, hash_at(ivec2(floor(q)), vSeed)), fract(q), dx_m / vec2(0.010, 0.015), dy_m / vec2(0.010, 0.015), 0.4);
        return vec4(FRESH_IS * (stage + 0.25) * mix(0.25, 1.3, ink), 1.0);
    }
    if (torn.by_fire) { // black towards the edge, and the edge itself glows, all in small signs
        vec2 step_m = max(vec2(0.017, 0.026), vec2(3.0, 5.0) * length(dy_m)), q = at / step_m;
        uint own = hash_at(ivec2(floor(q)), vSeed);
        float ink = glyph_ink(eight_of(WORN, own), fract(q), dx_m / step_m, dy_m / step_m, 0.3), glows = smoothstep(0.045, 0.0, torn.paper) * mix(0.5, 1.6, unit(own));
        return vec4(seen * (is_bar ? 0.35 : smoothstep(0.02, 0.14, torn.paper)) + (is_bar ? 0.3 : 1.2) * GLOWING * glows * ink, 1.0);
    }
    return vec4(seen * (1.0 + 1.6 * smoothstep(EDGE_M, 0.0, torn.paper) * paper_lit(0u)), 1.0);
}
// a strip that hangs from the edge of a slit: a letter for each
vec3 paper_strip(vec2 dx_m, vec2 dy_m, vec3 stage) {
    float day = 1.0 - paper_lit(0u);
    vec3 lit = mix(max(SHOJI_HOT * 1.15 * vGlow, SHOJI_IS * stage * 0.35), SHOJI_IS * stage * 0.5, day);
    float ink = glyph_ink(eight_of(PANE, vSeed), vAt / vSize, dx_m / vSize, dy_m / vSize, 0.5);
    return mix(lit * 0.45, lit, ink);
}
// No `discard`: with it the card could not leave out what is behind something. What is cut out has alpha 0.
#ifdef DEPTH_ONLY
void main() {
    if ((vStuff == CUT_PAPER || vStuff == CUT_PAPER_BACK) && is_through(vDoor, on_door())) discard;
    outColour = vec4(1.0);
}
#else
void main() {
    float size = exp2(clamp(0.5 * ceil(2.0 * log2(eye.w * screen.y / screen.z / 9.0)), -1.5, 5.0));
    if (vStuff == TARGET) size = min(size, 1.5); // larger signs could not write the rings
    vec2 count = max(floor(vCount / size + 0.5), 1.0), step_m = vSize / count;
    vec2 q = vAt / step_m, dx_m = dFdx(vAt), dy_m = dFdy(vAt);
    if (vStuff == THATCH || vStuff == THATCH_END || vStuff == SOIL || vStuff == BLOCK) q.x += unit(hash_at(ivec2(floor(q.y), 5), vSeed)); // no columns
    vec2 cell = floor(q), to_middle = (cell + 0.5 - q) * step_m;
    vec2 left = vBurnt > 0.0 ? left_by_fire(cell, to_middle) : vec2(1.0, 0.0);
    if (left.x < 0.0) { outColour = vec4(0.0); return; } // PERF: before its light is worked out
    bool is_torn = vStuff == CUT_PAPER || vStuff == CUT_PAPER_BACK;
    if (is_torn && uOnlyDepth) {
        outColour = vec4(is_through(vDoor, on_door()) ? 0.0 : 1.0);
        return;
    }
    if (uOnlyDepth) { // what is closed; the rest has holes
        outColour = vec4(left.x < THIN || vStuff == LEAF || vStuff == WHITE || vStuff == STEP ? 0.0 : 1.0);
        return;
    }
    vec3 middle = vPos + vAcross * to_middle.x + vDown * to_middle.y;
    vec3 normal = dot(vNormal, eye.xyz - vPos) < 0.0 ? -vNormal : vNormal;
    vec3 stage = stage_of(middle + normal * 0.03, normal);
    stage += mix(vec3(0.10, 0.12, 0.16), vec3(0.62, 0.60, 0.57) * horizon.w, lit_rgb.w) * (0.35 + 0.65 * abs(dot(normal, fwd.xyz))); // the side to the eye is never quite black
    charred = vCharred.x * (1.0 - smoothstep(-0.15, 0.10, middle.z - vCharred.y + 0.15 * (unit(hash_at(ivec2(cell), vSeed ^ 9u)) - 0.5)));
    if (abs(vNormal.z) < 0.7) { // what stands beside ground that burnt is black with soot below
        float up_m = middle.z - height_at(middle.xy);
        charred = max(charred, burnt_at(middle.xy + SOOT_FROM_M * normal.xy).x * (1.0 - smoothstep(0.1, 1.2, up_m + 0.5 * unit(hash_at(ivec2(cell), vSeed ^ 11u)))) * step(vCharred.x, 0.0) * SOOT_MOST);
    }
    charred = max(charred, smoothstep(0.02, 0.25, left.y) * (left.x > 1.0 ? SOOT_MOST : 1.0));
    if (vStuff == ON_RIBS || vStuff == TORN) { outColour = vec4(paper_on_ribs(dx_m, dy_m, stage) * world_left(true), 1.0); return; }
    if (is_torn) {
        vec4 seen = torn_paper(dx_m, dy_m, stage);
        outColour = vec4(seen.rgb * light_behind(vPos, vStuff == CUT_PAPER ? vNormal : -vNormal) * world_left(true), seen.a);
        return;
    }
    if (vStuff == PAPER_STRIP) { outColour = vec4(paper_strip(dx_m, dy_m, stage) * world_left(true), 1.0); return; }
    if (vStuff == PAPER) { outColour = vec4((paper(vAt, dx_m, dy_m, stage) * light_behind(vPos, vNormal) * (1.0 - 0.9 * charred) + GLOWING * smoothstep(0.05, 0.0, left.x)) * world_left(true), 1.0); return; }
    if (vStuff == STEP) {
        outColour = flat_stone(dx_m, dy_m, stage) * vec4(vec3(world_left()), 1.0);
        outColour.rgb = water_on_thing(false, outColour.rgb, vPos, normal, unit(hash_at(ivec2(floor(vAt / 0.08)), vSeed)));
        return;
    }
    uint flake = hash_at(ivec2(cell), vSeed ^ 77u);
    bool is_roof = (vStuff == THATCH || vStuff == TILE) && vNormal.z > 0.30;
    float on = vStuff == LEAF || vStuff == FISH || vStuff == DARK || vStuff == THATCH_END ? 0.0 : snow_on_thing(vPos, normal, is_roof || vStuff == BUNDLE), slid = 1.0;
    bool is_white = on > 0.0 && snow_white(on, to_world(vPos.xy)) > 0.5;
    if (is_white && is_roof) {
        const float STEP_M = 0.05;
        vec2 at_m = vAt + to_middle, here = roof_snow(at_m, on), aside = roof_snow(at_m + vec2(STEP_M, 0.0), on), below = roof_snow(at_m + vec2(0.0, STEP_M), on); // one light for each sign
        is_white = here.x > 0.0;
        normal = normalize(vNormal - (vAcross * (aside.y - here.y) + vDown * (below.y - here.y)) / STEP_M);
        if (!is_white) slid = 0.42 - 0.17 * smoothstep(0.30, 0.0, -here.x); // bare straw, wet and dark, darker in the shade of the slab beside it
    }
    if (vStuff == THATCH_END && has_snow() && vNormal.z > -0.7) { // a cushion that hangs over the edge, thick here and thin there
        float along = along_eaves(vAt), gone = max(broken_off(along) * 4.0, smoothstep(0.10, -0.05, beside_slid(vPos.xy, vNormal.xy).free));
        float hangs = mix(min(snow_lies.x, 0.20) * (0.15 + 1.1 * smoothstep(0.30, 0.70, rough_at(vec2(along, 5.7), 11.0)) + 0.25 * (rough_at(vec2(along, 1.7), 2.7) - 0.5)), -1.0, min(gone, 1.0));
        is_white = vAt.y < hangs;
        normal = normalize(mix(normal, vec3(0.0, 0.0, 1.0), smoothstep(hangs, hangs - 0.10, vAt.y)));
    }
    Letter letter = letter_of(cell, count, (cell + 0.5) * step_m, hash_at(ivec2(cell), vSeed));
    if (is_white) letter.glyph = snow_sign(flake);
    vec2 in_cell = q - cell;
    if (vStuff == THATCH) in_cell.y = (in_cell.y - 0.5) * 0.80 + 0.5; // straw runs on
    float ink = glyph_ink(letter.glyph, in_cell, dx_m / step_m, dy_m / step_m, 0.35);
    vec3 seen = letter.colour * letter.bright * stage * mix(1.0, 0.62, lit_rgb.w) * slid;
    if (vStuff == THATCH || vStuff == TILE || vStuff == BUNDLE) seen *= mix(0.50, 0.80, lit_rgb.w); // wide surfaces: they outshine neither her nor the windows
    seen = water_on_thing(vStuff != TILE && vStuff != BLOCK && vStuff != PLASTER, seen, middle, normal, unit(hash_u(flake)));
    if (vStuff == LEAF || vStuff == WHITE) {
        outColour = vec4(seen * world_left(), ink < 0.05 ? 0.0 : ink);
        return;
    }
    if (is_white) {
        if (!is_roof) { // signs of its own size, whatever they lie on
            vec2 small = vec2(0.050, 0.080) * size, on_it = vec2(vAt.x, vAt.y) / small, dx = dx_m / small, dy = dy_m / small;
            flake = hash_at(ivec2(floor(on_it)), vSeed ^ 79u);
            ink = glyph_ink(snow_sign(flake), fract(on_it), dx, dy, 0.35);
        }
        outColour = vec4(snow_seen(snow_light(stage_of(middle + vNormal * 0.03, normal), 1.0, normal), vec2(ink, unit(hash_u(flake)))) * world_left(), 1.0);
        return;
    }
    // closed: the thing itself, dark, light above and darker at its sides
    vec3 body = letter.colour * stage * mix(0.042, 0.022, lit_rgb.w) * mix(0.55, 1.0, abs(normal.z));
    if (vStuff == TARGET) body = letter.colour * stage * 0.22;
    if (vStuff == CLAY) body = letter.colour * stage * 0.08;
    if (vStuff == BRONZE) body = letter.colour * stage * 0.13;
    if (vStuff == GRAIN) body = letter.colour * stage * 0.05;
    if (vStuff == FRESH) body = letter.colour * stage * 0.14;
    if (vStuff == ROPE) body = letter.colour * stage * 0.17; // thin: between its signs it has to hold together
    if (vStuff == FISH) body = letter.colour * stage * 0.10; // pale: it is told from the grass by its form
    float black = 1.0 - 0.93 * smoothstep(0.0, 0.7, charred), still_glows = vCharred.x > 0.0 ? 4.0 * charred * (1.0 - charred) : 0.0;
    seen = seen * black + GLOWING * 0.8 * step(1.0 - 0.3 * still_glows, unit(flake));
    body *= black;
    seen += GLOWING * smoothstep(0.09, 0.0, left.x) * mix(0.3, 1.0, unit(hash_u(flake ^ 3u))); // just before it goes
    float closed = left.x < THIN ? ink : 1.0; // of thin straw only the stalks are there, and fire shows between them
    outColour = vec4(mix(max(body, NIGHT_BODY), seen, ink) * world_left(), closed);
}
#endif
#endif
