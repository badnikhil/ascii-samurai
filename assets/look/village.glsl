// The village: flat faces of wood, thatch, paper and stone. A letter belongs to its place on its face; on every
// face they are counted so that whole ones fit. Farther away one letter stands where four stood.
#ifdef VERTEX
layout(location = 0) in vec3 aAboveLeft;
layout(location = 1) in vec3 aAboveRight;
layout(location = 2) in vec3 aBelowLeft;
layout(location = 3) in vec3 aBelowRight;
layout(location = 4) in uvec2 aCount; // letters across and down at the usual distance
layout(location = 5) in uvec2 aKind;  // stuff, glow
layout(location = 6) in uint aSeed;
uniform vec3 uFrom; // the middle of the village
uniform int uPass;  // 0 the picture, 1 + n shadow map n
out vec3 vPos;
out vec2 vAt; // metres across and down
flat out vec3 vAcross, vDown, vNormal;
flat out vec2 vSize, vCount;
flat out float vGlow;
flat out int vStuff;
flat out uint vSeed;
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
    vec3 at = corner[WHICH[gl_VertexID % 6]];
    vAt = vec2(dot(at - left, vAcross), dot(at - corner[0], vDown));
    vSize = vec2(max(length(above), length(below)), length(down));
    vCount = vec2(aCount);
    vStuff = int(aKind.x);
    vGlow = float(aKind.y) / 255.0;
    vSeed = aSeed;
    vPos = at + uFrom;
    gl_Position = (uPass == 0 ? to_screen : to_shadow[max(uPass, 1) - 1]) * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec2 vAt;
flat in vec3 vAcross, vDown, vNormal;
flat in vec2 vSize, vCount;
flat in float vGlow;
flat in int vStuff;
flat in uint vSeed;
uniform int uPass;
out vec4 outColour;
const int DARK = 0, TIMBER = 1, BOARDS = 2, THATCH = 3, THATCH_END = 4, BUNDLE = 5, PLASTER = 6, PAPER = 7, DOOR = 8;
const int TILE = 9, BLOCK = 10, SOIL = 11, LEAF = 12, FISH = 13, RED = 14, CANE = 15, WHITE = 16, LOGS = 17; // as FaceStuff
// the materials of the house in the lane (MADE_OF in things.glsl), so that all houses are of one country
const vec3 WOOD_IS = vec3(0.50, 0.33, 0.20), BEAM_IS = vec3(0.24, 0.17, 0.14), PLASTER_IS = vec3(0.86, 0.82, 0.74), TILE_IS = vec3(0.24, 0.30, 0.46);
const vec3 STRAW_IS = vec3(0.70, 0.54, 0.26), STONE_IS = vec3(0.42, 0.43, 0.48), RED_IS = vec3(0.62, 0.07, 0.05), BAMBOO_IS = vec3(0.48, 0.50, 0.20);
const vec3 SHOJI_IS = vec3(0.92, 0.88, 0.76), SHOJI_DARK = vec3(0.95, 0.27, 0.045), SHOJI_HOT = vec3(1.60, 0.92, 0.38); // by day; lit from behind
const vec3 NIGHT_BODY = vec3(0.0009, 0.0010, 0.0018);

// code - 32; none of these can spell a word
const int STRAW[12] = int[](7, 26, 1, 15, 92, 60, 1, 9, 92, 15, 8, 92); // ' : ! / | \ ! ) | / ( |
const int GRAIN[8] = int[](7, 26, 1, 92, 1, 92, 61, 40);  // ' : ! | ! | ] H
const int CALM[8] = int[](14, 14, 7, 26, 13, 26, 94, 29); // . . ' : - : ~ =
const int FLAT[8] = int[](13, 94, 13, 29, 94, 29, 11, 3); // - ~ - = ~ = + #
const int ROUND[8] = int[](14, 26, 27, 67, 11, 88, 56, 5); // . : ; c + x X %

struct Letter { float glyph; vec3 colour; float bright; }; // bright: of the letter against others of its kind

// straw that hangs down in courses, with moss on the old parts
Letter thatch(vec2 cell, vec2 at_m, float any, float other, int light) {
    float old = 0.5 + 0.25 * sin(at_m.x * 0.8 + 1.9 * sin(at_m.y * 0.7 + unit(vSeed) * 6.0)) + 0.25 * sin(at_m.y * 1.3 + at_m.x * 0.45);
    vec3 colour = STRAW_IS * mix(0.60, 0.95, other);
    colour = mix(colour, vec3(0.25, 0.33, 0.15), 0.75 * smoothstep(0.60, 0.88, old));
    float course = fract(at_m.y / 0.62 + 0.05 * sin(at_m.x * 2.3) + 0.03 * sin(at_m.x * 7.1)); // each lies over the next one below
    float bright = mix(0.22, 1.25, smoothstep(0.0, 0.75, course));
    return Letter(float(STRAW[clamp(int(any * 12.0) + (light > 1 ? 1 : -1), 0, 11)]), colour, bright * mix(0.55, 1.25, other * other));
}
// boards stand side by side, a dark joint between two
Letter boards(vec2 cell, float any, float other, int light) {
    float board = floor(cell.x / 3.0), own = unit(hash_at(ivec2(board, 3), vSeed));
    vec3 colour = mix(BEAM_IS * 1.3, WOOD_IS, own);
    bool is_joint = mod(cell.x, 3.0) < 0.5;
    return Letter(is_joint ? 92.0 : float(GRAIN[clamp(light + int(any * 4.0) - 2, 0, 7)]), colour, is_joint ? 0.28 : mix(0.65, 1.1, own));
}
bool is_line(float cell, float step_m, float every_m) { return floor((cell + 0.5) * step_m / every_m) != floor((cell - 0.5) * step_m / every_m); }

void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    float size = exp2(clamp(0.5 * ceil(2.0 * log2(length(eye.xyz - her.xyz) * screen.y / screen.z / 9.0)), -1.5, 5.0));
    vec2 count = max(floor(vCount / size + 0.5), 1.0), step_m = vSize / count;
    vec2 q = vAt / step_m;
    if (vStuff == THATCH || vStuff == THATCH_END || vStuff == SOIL || vStuff == BLOCK) q.x += unit(hash_at(ivec2(floor(q.y), 5), vSeed)); // no columns
    vec2 cell = floor(q);
    vec2 dx = dFdx(vAt) / step_m, dy = dFdy(vAt) / step_m;
    vec2 to_middle = (cell + 0.5 - q) * step_m;
    vec3 middle = vPos + vAcross * to_middle.x + vDown * to_middle.y;
    vec2 at_m = (cell + 0.5) * step_m;
    uint seed = hash_at(ivec2(cell), vSeed);
    float any = unit(seed), other = unit(hash_u(seed ^ 5u));
    vec3 normal = dot(vNormal, eye.xyz - vPos) < 0.0 ? -vNormal : vNormal;
    vec3 stage = stage_of(middle + normal * 0.03, normal);
    stage += mix(vec3(0.10, 0.12, 0.16), vec3(0.62, 0.60, 0.57), lit_rgb.w) * (0.35 + 0.65 * abs(dot(normal, fwd.xyz))); // the side to the eye is never quite black
    float lit = luminance(stage), bold = 0.35;
    int light = clamp(int(lit * 5.0), 0, 7);
    Letter letter = Letter(float(CALM[clamp(light + int(any * 4.0) - 1, 0, 7)]), vec3(0.45), 1.0);
    vec3 body = NIGHT_BODY, own_light = vec3(0.0);

    if (vStuff == DARK) {
        letter = Letter(any > 0.85 ? 14.0 : 0.0, vec3(0.16, 0.15, 0.20), 0.5);
    } else if (vStuff == TIMBER) {
        bool is_flat = vSize.x > vSize.y * 2.0;
        letter = Letter(is_flat ? float(FLAT[clamp(2 + int(any * 5.0), 0, 7)]) : (seed & 3u) == 0u ? 40.0 : 92.0, mix(BEAM_IS * 1.7, WOOD_IS * 1.1, other), 1.0);
    } else if (vStuff == BOARDS) {
        letter = boards(cell, any, other, light);
        if (abs(vNormal.z) > 0.7) letter.bright *= 1.5; // a floor that is walked on is polished
    } else if (vStuff == DOOR) {
        letter = boards(cell, any, other, light);
        if (is_line(cell.y, step_m.y, 0.47)) letter = Letter(29.0, WOOD_IS, 1.0);
    } else if (vStuff == THATCH) {
        letter = thatch(cell, at_m, any, other, light);
    } else if (vStuff == THATCH_END) {
        letter = Letter(float(ROUND[int(any * 5.0)]), STRAW_IS * mix(0.55, 0.95, other), 0.9);
    } else if (vStuff == BUNDLE) {
        letter = Letter(is_line(cell.x, step_m.x, 0.35) ? 92.0 : float(FLAT[int(any * 7.0)]), mix(BEAM_IS * 1.4, STRAW_IS * 0.8, other), 1.0);
    } else if (vStuff == PLASTER) {
        letter = Letter(float(CALM[clamp(2 + int(any * 6.0), 0, 7)]), PLASTER_IS, 0.85);
    } else if (vStuff == TILE) {
        letter = Letter(53.0, TILE_IS, mix(0.75, 1.35, other)); // U
    } else if (vStuff == BLOCK) {
        letter = Letter(float(ROUND[clamp(1 + int(any * 7.0), 0, 7)]), STONE_IS * mix(0.9, 1.2, other), 0.85);
    } else if (vStuff == SOIL) {
        letter = Letter(float(ROUND[int(any * 5.0)]), mix(vec3(0.26, 0.17, 0.11), vec3(0.38, 0.26, 0.17), other), 0.75);
    } else if (vStuff == LOGS) {
        const int ENDS[4] = int[](16, 32, 16, 79); // 0 @ 0 o
        letter = Letter(float(ENDS[seed & 3u]), WOOD_IS * mix(0.8, 1.35, other), 1.0);
    } else if (vStuff == RED) {
        letter = Letter((seed & 3u) == 0u ? 40.0 : vSize.x > vSize.y * 2.0 ? 29.0 : 92.0, RED_IS * mix(1.1, 1.5, other), 1.0);
    } else if (vStuff == CANE) {
        letter = Letter(vSize.x > vSize.y * 2.0 ? 29.0 : 92.0, mix(BAMBOO_IS, STRAW_IS, 0.6 * unit(vSeed)), 0.9);
    } else if (vStuff == LEAF) {
        const int GREEN[4] = int[](86, 57, 9, 8); // v Y ) (
        letter = Letter(float(GREEN[vSeed & 3u]), mix(vec3(0.16, 0.38, 0.10), vec3(0.36, 0.62, 0.20), unit(hash_u(vSeed))), 1.0);
    } else if (vStuff == FISH) {
        letter = Letter(cell.y < 0.5 ? 88.0 : cell.y > count.y - 1.5 ? 54.0 : 40.0, vec3(0.62, 0.66, 0.72), 1.0); // x H V
    } else if (vStuff == WHITE) {
        letter = Letter(58.0, vec3(0.95, 0.95, 0.92), 1.2); // Z
    }
    vec3 seen = letter.colour * letter.bright * stage * mix(0.80, 1.15, any) * mix(1.0, 0.62, lit_rgb.w);
    if (vStuff == PAPER) {
        vec2 pane_m = max(vec2(0.30, 0.33), 3.6 * step_m); // from afar fewer bars, or there would be nothing between them
        bool is_bar = is_line(cell.x, step_m.x, pane_m.x), is_rung = is_line(cell.y, step_m.y, pane_m.y);
        vec2 share = at_m / vSize;
        float hot = exp(-1.6 * dot(share - vec2(0.5, 0.65), share - vec2(0.5, 0.65)));
        vec3 warm = mix(SHOJI_DARK, SHOJI_HOT, hot * (0.55 + 0.6 * any)) * vGlow;
        vec3 pale = SHOJI_IS * (stage + 0.20) * mix(1.0, 0.62, lit_rgb.w);
        letter.glyph = float(int[](3, 11, 29, 3, 88, 11, 3, 5)[seed & 7u]); // # + = # x + # %
        seen = mix(pale, max(warm, pale * 0.35), lamps_left());
        if (is_bar || is_rung) {
            letter.glyph = is_bar && is_rung ? 11.0 : is_bar ? 92.0 : 13.0;
            seen *= 0.22;
        }
        body = mix(NIGHT_BODY, vec3(0.014, 0.0032, 0.0006) * vGlow, lamps_left());
    }
    vec2 in_cell = vStuff == THATCH ? vec2(q.x - cell.x, (q.y - cell.y - 0.5) * 0.80 + 0.5) : q - cell; // straw runs on
    float ink = glyph_ink(letter.glyph, in_cell, dx, dy, bold);
    if (vStuff == LEAF || vStuff == WHITE || vStuff == FISH) {
        outColour = vec4(seen, ink);
        if (ink < 0.05) discard;
        return;
    }
    outColour = vec4(mix(max(body, NIGHT_BODY), seen, ink), 1.0);
}
#endif
