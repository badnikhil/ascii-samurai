// Her: letters that lie in her clothes, finer than those of the ground. A letter belongs to its place in the cloth
// and takes its colour from what the pass before (her_under.glsl) saw at its middle; its size goes by how far away the camera is: walking never makes one jump.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
out vec3 vWeave, vPos;
out vec2 vPlace;
flat out int vStuff, vPart;
void main() {
    vPos = aPos; vPlace = aPlace; vWeave = aWeave; vStuff = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(eye_grown(vStuff, aPos), 1.0);
    gl_Position.z -= nearer_z(nearer_m(vStuff), gl_Position.w);
}
#else
uniform sampler2D uHerLight, uHerForm;
in vec3 vWeave, vPos;
in vec2 vPlace;
flat in int vStuff, vPart;
out vec4 outColour;
const float GAIN = 0.95;
const float FINER = 1.5;    // from one size of letters to the next
const float NOBODY = 0.5;

vec4 light_at(vec2 px) { return texelFetch(uHerLight, ivec2(px), 0); }
vec4 form_at(vec2 px) { return texelFetch(uHerForm, ivec2(px), 0); }
bool is_mine(vec4 form) { return abs(form.w - float(vPart)) < 0.5; }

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
struct Sheet { vec3 colour; float ink; };
// one size of letters; tall_m: how high they are
Sheet letters(vec3 weave, float tall_m, vec2 dWx, vec2 dWy) {
    float cols = cols_of(weave, tall_m);
    vec2 q = letters_at(weave, vPart, cols, tall_m);
    vec2 dx = vec2(dWx.x * cols, dWx.y / tall_m), dy = vec2(dWy.x * cols, dWy.y / tall_m);
    vec2 cell = floor(q), to_middle = cell + 0.5 - q;
    float turn = dx.x * dy.y - dx.y * dy.x;
    vec2 off = abs(turn) > 1e-6 ? vec2(dy.y * to_middle.x - dy.x * to_middle.y, dx.x * to_middle.y - dx.y * to_middle.x) / turn : vec2(0.0);
    off *= min(1.0, 14.0 / max(length(off), 1e-3));
    vec2 middle = gl_FragCoord.xy + off;
    if (!is_mine(form_at(middle))) middle = gl_FragCoord.xy;
    vec4 light = light_at(middle);
    float glyph = glyph_for(vStuff, cell, vPart);
    mat2 own = own_way(vStuff, cell, vPart);
    return Sheet(light.rgb, glyph_ink(glyph, own * (q - cell - 0.5) / vec2(1.0, 1.08) + 0.5, own * dx, own * dy, light.a));
}
void main() {
    if (is_under_water(vPos)) discard;
    vec3 weave = hung(vStuff, vWeave, vPart);
    vec2 dWx = dFdx(weave.xy), dWy = dFdy(weave.xy);
    vec2 px = gl_FragCoord.xy;
    vec4 form = form_at(px), light = light_at(px);
    for (int i = 0; i < 4 && !is_mine(form); i++) { // on her edge the pixel's middle is not hers
        vec2 by = vec2(i < 2 ? 1 - 2 * i : 0, i < 2 ? 0 : 5 - 2 * i);
        vec4 there = form_at(px + by);
        if (is_mine(there)) { form = there; light = light_at(px + by); px += by; }
    }
    if (!is_mine(form)) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
    float px_per_m = screen.z / form.z;

    // closer by nearly all of the gain goes into finer letters: they keep some 9 px
    float level = GAIN * log(USUAL_M / length(eye.xyz - her.xyz)) / log(FINER), whole = floor(level);
    float next = smoothstep(0.40, 0.60, level - whole);
    float tall_m = LETTER_M * pow(FINER, -whole) * finer_of(vStuff);
    Sheet sheet = letters(weave, next < 1.0 ? tall_m : tall_m / FINER, dWx, dWy);
    if (next > 0.0 && next < 1.0) {
        Sheet finer = letters(weave, tall_m / FINER, dWx, dWy);
        sheet = Sheet(mix(sheet.colour, finer.colour, next), mix(sheet.ink, finer.ink, next));
    }
    float near = close_by(px_per_m);
    vec3 seen = (has(FILL) ? light.rgb * ground_of(vStuff, light.a) : vec3(0.0));
    // where one colour meets another the border goes straight through the letters
    vec3 other = normalize(sheet.colour + 1e-3) - normalize(light.rgb + 1e-3);
    if (dot(other, other) > 0.10) sheet.colour = light.rgb;
    if (has(LETTERS)) seen = mix(seen, sheet.colour * ink_of(vStuff, light.a), sheet.ink);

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
    seen = min(seen, vec3(mix(2.4, 1.35, shade_rgb.w)));
    // An eye is one sign, bright, on a paler light that fills the lids; closed, the lids are a thin line.
    vec2 on_eye = (vPlace - 0.5) / vec2(0.62, 1.05) + 0.5, eye_dx = dFdx(on_eye), eye_dy = dFdy(on_eye);
    float inner = in_eye(vPlace, eyes[0].w), soft = clamp(fwidth(vPlace.y) * 1.2, 0.02, 0.5);
    float sign_ = glyph_ink(32.0, clamp(on_eye, 0.0, 1.0), eye_dx, eye_dy, 0.9); // @
    if (vStuff == EYE) {
        vec3 bright = EYE_LIGHT * 1.1 + vec3(1.0, 1.25, 1.2) * max(sign_, 1.3 - 1.3 * near);
        seen = mix(seen, bright, smoothstep(-soft, soft, inner));
    }
    outColour = vec4(seen * under_water(vPos), 1.0);
}
#endif
