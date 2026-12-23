// Her: letters that lie in her clothes, three times as fine as those of the ground. A letter is chosen by what
// the pass before (her_under.glsl) saw at its middle, so that all of it has one light. It keeps its place in the
// cloth, and its size goes by how far away the camera is: walking never makes one jump.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
out vec3 vWeave;
flat out int vStuff, vPart;
void main() {
    vWeave = aWeave; vStuff = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(aPos, 1.0);
}
#else
uniform sampler2D uHerLight, uHerForm;
in vec3 vWeave;
flat in int vStuff, vPart;
out vec4 outColour;
const float TALL_M = 0.043; // a letter at the usual distance, USUAL_M away: 6 px of 1080
const float USUAL_M = 24.0;
const float GAIN = 0.55;
const float FINER = 1.5;    // from one size of letters to the next
const float NOBODY = 0.5;

vec4 light_at(vec2 px) { return texelFetch(uHerLight, ivec2(px), 0); }
vec4 form_at(vec2 px) { return texelFetch(uHerForm, ivec2(px), 0); }
bool is_mine(vec4 form) { return abs(form.w - float(vPart)) < 0.5; }

bool is_smooth() { return vStuff == MASK || vStuff == THROAT || vStuff == SKIN || vStuff == BLADE; }
bool is_cloth() { return vStuff == SHIRT || vStuff == SLEEVE || vStuff == COLLAR || vStuff == HAKAMA || vStuff == UNDER || vStuff == LEGGINGS; }

// what is over a place and takes its light: 0 nothing, 1 all round
float covered(vec2 px, float far, float reach_px) {
    const vec2 WAYS[8] = vec2[](vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1), vec2(0.7, 0.7), vec2(-0.7, 0.7), vec2(0.7, -0.7), vec2(-0.7, -0.7));
    float sum = 0.0;
    for (int i = 0; i < 16; i++) {
        vec4 there = form_at(px + (WAYS[i & 7] * (i < 8 ? 1.0 : 0.45) + vec2(-0.25, 0.30)) * reach_px);
        float over_m = far - there.z;
        sum += smoothstep(0.004, 0.022, over_m) * smoothstep(0.22, 0.10, over_m);
    }
    return sum / 16.0;
}
// a stroke of the keyboard that runs along this way in the letter's own cell
float stroke_along(vec2 way) {
    float turn = atan(way.y, way.x) / 3.14159265; // -1..1; y runs down
    turn = fract(turn + 1.0);                     // 0 across, 0.25 \ , 0.5 upright, 0.75 /
    if (turn < 0.11 || turn > 0.89) return 13.0;
    if (turn < 0.39) return 60.0;
    return turn < 0.61 ? 92.0 : 15.0;
}
float glyph_ink(float glyph, vec2 at, vec2 dx, vec2 dy) {
    float ink = 0.0; // four looks into the pixel at a sharper picture of the letter: crisp, and it does not dance
    for (int i = 0; i < 4; i++) {
        vec2 off = vec2(i & 1, i >> 1) * 0.5 - 0.25;
        vec2 in_cell = clamp(at + dx * off.x + dy * off.y, 0.0, 1.0);
        ink += smoothstep(0.34, 0.62, textureGrad(uGlyphs, vec3(in_cell, glyph), dx * 0.35, dy * 0.35).r);
    }
    return ink * 0.25;
}
// Which sign for so much light; stroke: the one that runs along a fold here, 0 where there is none. White cloth in
// the light is calm: a few thin signs that fall with it. In the shade they are heavier, and none lies across: rows of x and = read as knitting.
float glyph_for(float light, float stroke, uint seed) {
    const float THIN[8] = float[](92.0, 15.0, 92.0, 26.0, 60.0, 92.0, 7.0, 0.0); // | / | : \ | ' and nothing
    const float FALLING[8] = float[](1.0, 92.0, 76.0, 73.0, 15.0, 60.0, 8.0, 9.0); // ! | l i / \\ ( )
    bool is_hair = vStuff == HAIR || vStuff == TAIL;
    if (stroke > 0.0) return stroke;
    if (is_hair && light < 0.6) return 92.0;
    if (is_cloth()) return light > 0.62 ? THIN[hash_u(seed) & 7u] : FALLING[hash_u(seed) & 7u];
    if (is_smooth()) return ramp_pick(2, light * 0.55, unit(seed) - 0.5).x; // lacquer, steel and skin: fine signs
    vec3 pick = ramp_pick(is_hair ? 1 : 0, light * 0.95, unit(seed) * 3.0 - 1.5);
    return pick.z < 0.5 ? pick.x : pick.y;
}
struct Sheet { vec3 colour; float ink; };
// one size of letters; tall_m: how high they are
Sheet letters(float tall_m, vec2 dWx, vec2 dWy) {
    float wide_m = tall_m * 0.5;
    // Letters of a row: by how long it is, in powers of two, so that the columns go on where the form gets
    // narrow. Each column starts somewhere else: rows in step would read as knitting.
    float cols = exp2(max(floor(log2(max(vWeave.z, 1e-3) / wide_m) + 0.5), 0.0));
    float column = floor(vWeave.x * cols);
    vec2 q = vec2(vWeave.x * cols, vWeave.y / tall_m + unit(hash_u(uint(column) + uint(vPart) * 977u)));
    vec2 dx = vec2(dWx.x * cols, dWx.y / tall_m), dy = vec2(dWy.x * cols, dWy.y / tall_m);
    vec2 cell = floor(q), to_middle = cell + 0.5 - q;
    float turn = dx.x * dy.y - dx.y * dy.x;
    vec2 off = abs(turn) > 1e-6 ? vec2(dy.y * to_middle.x - dy.x * to_middle.y, dx.x * to_middle.y - dx.y * to_middle.x) / turn : vec2(0.0);
    off *= min(1.0, 14.0 / max(length(off), 1e-3));
    vec2 middle = gl_FragCoord.xy + off;
    if (!is_mine(form_at(middle))) middle = gl_FragCoord.xy;
    vec4 light = light_at(middle);
    // which way the light falls off across it: a fold or an edge runs square to that
    float reach = clamp(0.35 * tall_m * screen.z / max(form_at(middle).z, 1.0), 1.0, 4.0);
    vec2 slope = vec2(light_at(middle + vec2(reach, 0)).a - light_at(middle - vec2(reach, 0)).a,
                      light_at(middle + vec2(0, reach)).a - light_at(middle - vec2(0, reach)).a);
    vec2 along = vec2(-slope.y, slope.x);
    vec2 way = vec2(dot(vec2(dx.x, dy.x), along) * 0.5, dot(vec2(dx.y, dy.y), along));
    uint seed = hash_at(ivec2(cell) + ivec2(0, vPart * 512), 77u);
    float glyph = glyph_for(light.a, length(slope) > (is_smooth() ? 0.09 : 0.22) ? stroke_along(way) : 0.0, hash_at(ivec2(cell) + ivec2(0, vPart * 512), 77u));
    return Sheet(light.rgb, glyph_ink(glyph, (q - cell - 0.5) / vec2(1.0, 1.08) + 0.5, dx, dy));
}
void main() {
    vec2 dWx = vec2(dFdx(vWeave.x), dFdx(vWeave.y)), dWy = vec2(dFdy(vWeave.x), dFdy(vWeave.y));
    vec2 px = gl_FragCoord.xy;
    vec4 form = form_at(px), light = light_at(px);
    for (int i = 0; i < 4 && !is_mine(form); i++) { // on her edge the pixel's middle is not hers
        vec2 by = vec2(i < 2 ? 1 - 2 * i : 0, i < 2 ? 0 : 5 - 2 * i);
        vec4 there = form_at(px + by);
        if (is_mine(there)) { form = there; light = light_at(px + by); px += by; }
    }
    if (!is_mine(form)) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
    float px_per_m = screen.z / form.z;

    // closer by, half of the gain goes into finer letters and half into larger ones that can be read
    float level = GAIN * log(USUAL_M / length(eye.xyz - her.xyz)) / log(FINER), whole = floor(level);
    float next = smoothstep(0.40, 0.60, level - whole);
    float tall_m = TALL_M * pow(FINER, -whole) * (vStuff == MASK || vStuff == THROAT || vStuff == SKIN ? 0.70 : 1.0);
    Sheet sheet = letters(next < 1.0 ? tall_m : tall_m / FINER, dWx, dWy);
    if (next > 0.0 && next < 1.0) {
        Sheet finer = letters(tall_m / FINER, dWx, dWy);
        sheet = Sheet(mix(sheet.colour, finer.colour, next), mix(sheet.ink, finer.ink, next));
    }
    float near = close_by(px_per_m);
    // cloth: the light lies on it as a whole, the shade is only letters
    float mass = is_smooth() ? 0.62 : is_cloth() ? mix(mix(0.40, 0.14, near), mix(2.20, 0.95, near), smoothstep(mix(0.25, 0.35, near), mix(0.70, 0.85, near), light.a)) : mix(0.14, 0.50, smoothstep(0.3, 0.9, light.a));
    vec3 seen = (has(FILL) ? light.rgb * mass : vec3(0.0));
    // where one colour meets another the border goes straight through the letters
    vec3 other = normalize(sheet.colour + 1e-3) - normalize(light.rgb + 1e-3);
    if (dot(other, other) > 0.10) sheet.colour = light.rgb;
    if (has(LETTERS)) seen = mix(seen, sheet.colour * (is_smooth() ? 1.9 : 2.3), sheet.ink);

    // where one form lies over another: a soft shade, and close to the edge a dark line
    if (has(CONTACT)) seen *= 1.0 - 0.80 * smoothstep(0.05, 0.55, covered(px, form.z, 0.050 * px_per_m));
    float line = 0.0, rim = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 by = vec2(i < 2 ? 1 - 2 * i : 0, i < 2 ? 0 : 5 - 2 * i);
        vec4 there = form_at(px + by * 1.0);
        if (!is_mine(there) && there.w > NOBODY) line = max(line, smoothstep(0.002, 0.008, form.z - there.z));
    }
    if (has(OUTLINE)) seen *= 1.0 - 0.85 * line;
    // the thin edge of light on the side of the moon or the lamp: up and to the left
    const vec2 LIT[3] = vec2[](vec2(-1.5, 0), vec2(-1, 1), vec2(0, 1.5));
    for (int i = 0; i < 3; i++) {
        float there = form_at(px + LIT[i]).z;
        rim = max(rim, smoothstep(0.06, 0.16, there - form.z));
    }
    if (has(RIM)) seen += (light.rgb * 0.5 + mix(vec3(0.16, 0.21, 0.30), vec3(0.24, 0.21, 0.16), lit_rgb.w)) * rim * smoothstep(0.05, 0.35, light.a) * mix(1.7, 1.0, near);
    outColour = vec4(min(seen, vec3(2.4)), 1.0);
}
#endif
