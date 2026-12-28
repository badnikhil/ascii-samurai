// Her: letters that lie in her clothes, finer than those of the ground. A letter belongs to its place in the cloth
// and takes its colour from what the pass before (her_under.glsl) saw at its middle; its size goes by how far away the camera is: walking never makes one jump.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aPlace;
layout(location = 3) in uint aStuff;
layout(location = 4) in vec3 aWeave;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
out vec3 vWeave, vPos;
out vec2 vPlace;
flat out int vStuff, vPart;
void main() {
    vPos = carried(aPos, aPart, aShare); vPlace = aPlace; vWeave = aWeave; vStuff = int(aStuff); vPart = int(aPart);
    gl_Position = to_screen * vec4(eye_grown(vStuff, vPos), 1.0);
    gl_Position.z -= nearer_z(nearer_m(vStuff) + before_the_sea(vPos), gl_Position.w);
#ifdef WHOLE
    if (vStuff == EYE) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // it has holes (glr_people.c)
#endif
}
#else
uniform sampler2D uHerLight, uHerForm;
in vec3 vWeave, vPos;
in vec2 vPlace;
flat in int vStuff, vPart;
out vec4 outColour;
const float GAIN = 0.75;
const float FINER = 1.5;    // from one size of letters to the next
const float NOBODY = 0.5;

vec4 light_at(vec2 px) { return texelFetch(uHerLight, ivec2(px), 0); }
vec4 form_at(vec2 px) { return texelFetch(uHerForm, ivec2(px), 0); }
// how much of the light there is on water, 0..1. It is in the letters alone: the ground between them stays dark
float water_there(vec4 form) { return clamp((form.w - float(cloth_of(vStuff, vPart))) / WATER_SHARE, 0.0, 1.0); }
bool is_mine(vec4 form) { return abs(form.w - float(cloth_of(vStuff, vPart))) < 0.5; }

// what is over a place and takes its light: 0 nothing, 1 all round
float covered(vec2 px, float far, float reach_px) {
    const vec2 WAYS[8] = vec2[](vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1), vec2(0.7, 0.7), vec2(-0.7, 0.7), vec2(0.7, -0.7), vec2(-0.7, -0.7));
    vec3 lamp = mix(vec3(-0.78, 0.62, 0.0), vec3(dot(to_light.xyz, right.xyz), dot(to_light.xyz, cross(right.xyz, fwd.xyz)), 0.0), to_light.w);
    float sum = 0.0;
    for (int i = 0; i < 16; i++) { // the ring leans towards the light: the shade falls away from it
        vec4 there = form_at(px + (WAYS[i & 7] * (i < 8 ? 1.0 : 0.40) + 0.45 * lamp.xy) * reach_px);
        float over_m = far - there.z;
        sum += smoothstep(0.004, 0.030, over_m) * smoothstep(0.40, 0.16, over_m);
    }
    return sum / 16.0;
}
// Snow that has gathered on her: letters of its own, in the cells of the cloth that look up, so they go with it. 0..1
float snow_on_her(vec4 form, vec2 cell) {
    if (!holds_snow(vStuff, vPos)) return 0.0;
    float up_z = form.y * up.z - fwd.z * sqrt(max(1.0 - form.x * form.x - form.y * form.y, 0.0)); // how much it faces the sky
    return step(mix(0.96, is_robe(vStuff) ? 0.40 : 0.52, snow.w) + 0.34 * (unit(hash_at(ivec2(cell), 29u)) - 0.5), up_z);
}
#ifdef THROUGH
uniform sampler2DMS uDepth;
uniform vec2 uShown; // 0..1: how far the figure behind broad things has come, and what thin ones hide
// 1 where something stands before her that is no grass or kerb round her feet
float hides(vec2 px) {
    float deep_m = 2.0 * ORBIT_NEAR_M / max(1.0 - (texelFetch(uDepth, ivec2(px), 0).r * 2.0 - 1.0), 1e-5), hers_m = 1.0 / gl_FragCoord.w;
    float high_m = eye.z + (vPos.z - eye.z) * deep_m / hers_m - her.z;
    float over_m = hers_m - deep_m;
    if (over_m <= 0.12) return 0.0;
    float front_m = 1e3; // what of her is nearest there: her own sleeve before her breast hides nothing
    for (int i = 0; i < 5; i++) { // and at its edge one of the pixels beside it has the sleeve
        vec4 front = form_at(px + (i == 4 ? vec2(0.0) : vec2(i & 1, i >> 1) * 2.0 - 1.0));
        if (front.w > NOBODY) front_m = min(front_m, front.z);
    }
    if (front_m < 1e3) over_m = min(over_m, front_m * hers_m / length(eye.xyz - vPos) - deep_m);
    return smoothstep(0.12, 0.30, over_m) * smoothstep(0.55, 0.85, high_m);
}
// x: how much of this place is hidden, softly over a few pixels; y: by something thin, with the open on both sides of it
vec2 hidden_at(vec2 px, float px_per_m) {
    const vec2 WAYS[8] = vec2[](vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1), vec2(0.7, 0.7), vec2(-0.7, -0.7), vec2(-0.7, 0.7), vec2(0.7, -0.7));
    float here = hides(px), thin = 0.0;
    for (int i = 0; i < 8; i++) here += hides(px + WAYS[i] * 2.4);
    if (here <= 0.0) return vec2(0.0);
    for (int i = 0; i < 8; i += 2) {
        vec2 near = WAYS[i] * 0.22 * px_per_m, far = WAYS[i] * 0.32 * px_per_m;
        thin = max(thin, (1.0 - 0.5 * (hides(px + near) + hides(px + far))) * (1.0 - 0.5 * (hides(px - near) + hides(px - far))));
    }
    return vec2(here / 9.0, smoothstep(0.30, 0.65, thin));
}
// she in the shade behind it: her own colours, lower and cooler, the darkest a little less so
vec3 in_shade(vec3 seen, float rim) {
    float light = dot(seen, vec3(0.30, 0.55, 0.15));
    return seen * vec3(0.84, 0.96, 1.14) * (0.46 + 0.022 / (light + 0.04)) / (1.0 + 0.5 * light) + vec3(0.10, 0.13, 0.17) * rim;
}
#endif
struct Sheet { vec3 colour; float ink; };
// one size of letters; tall_m: how high they are
Sheet letters(vec3 weave, float tall_m, vec2 dWx, vec2 dWy) {
    float cols = vStuff == BLADE ? 2.0 : cols_of(weave, tall_m); // a blade: one column of signs on each face
    vec2 q = letters_at(weave, vStuff == HAT ? -1 : vPart, cols, tall_m);
    vec2 dx = vec2(dWx.x * cols, dWx.y / tall_m), dy = vec2(dWy.x * cols, dWy.y / tall_m);
    vec2 cell = floor(q), to_middle = cell + 0.5 - q;
    float turn = dx.x * dy.y - dx.y * dy.x;
    vec2 off = abs(turn) > 1e-6 ? vec2(dy.y * to_middle.x - dy.x * to_middle.y, dx.x * to_middle.y - dx.y * to_middle.x) / turn : vec2(0.0);
    off *= min(1.0, 14.0 / max(length(off), 1e-3));
    vec2 middle = gl_FragCoord.xy + off;
    if (!is_mine(form_at(middle))) middle = gl_FragCoord.xy;
    vec4 light = light_at(middle);
    float white = snow_on_her(form_at(middle), cell);
    float glyph = is_silk(vStuff) ? silk_sign(vec2((cell.x + 0.5) * weave.z / cols, (cell.y + 0.5) * tall_m)) : glyph_for(vStuff, cell, vPart);
    if (water_there(form_at(middle)) > 0.35) { // a drop, or a lamp in the film: signs that run down, beads on steel
        uint own = hash_at(ivec2(cell), 37u);
        glyph = is_hard(vStuff) && !is_skin(vStuff) ? one_of(FOUR(79, 10, 79, 7), own) : one_of(FOUR(92, 1, 73, 92), own); // o * o ' and | ! i |
        light.a = 1.0;
    }
    if (vStuff == HAT) light.rgb *= is_hat_ring(cell) ? 0.55 : 1.15;
    if (white > 0.0) { // small mounds, close to each other
        glyph = snow_sign(hash_at(ivec2(cell), 31u));
        light = vec4(mix(vec3(0.55, 0.66, 0.90), vec3(0.95, 0.98, 1.05), lit_rgb.w) * mix(0.75, 1.0, light.a), 1.0);
    }
    vec2 at = (q - cell - 0.5) / vec2(1.0, 1.08) + 0.5;
    if (vStuff == BLADE) { // a line of | along the edge that touch each other, twice as broad as in the font: steel. The back stays dark
        float from_edge = cell.x < 0.5 ? q.x : 2.0 - q.x;
        at = vec2(0.5 + 0.6 * (from_edge - 0.30), 0.5 + 0.80 * (q.y - cell.y - 0.5));
    }
    return Sheet(light.rgb, glyph_ink(glyph, at, dx, dy, light.a));
}
void main() {
#ifndef WHOLE
    if (is_lost_under_water(vPos) || is_in_glare(gl_FragCoord.xy)) discard;
    if (is_off_eye(vStuff, vPlace)) discard;
#endif
    vec3 weave = vWeave;
    vec2 dWx = dFdx(weave.xy), dWy = dFdy(weave.xy);
    vec2 px = gl_FragCoord.xy;
    vec4 form = form_at(px), light = light_at(px);
    for (int i = 0; i < 4 && !is_mine(form); i++) { // on her edge the pixel's middle is not hers
        vec2 by = vec2(i < 2 ? 1 - 2 * i : 0, i < 2 ? 0 : 5 - 2 * i);
        vec4 there = form_at(px + by);
        if (is_mine(there)) { form = there; light = light_at(px + by); px += by; }
    }
#ifdef THROUGH
    if (!is_mine(form)) discard; // another cloth of hers lies over it
#endif
    if (!is_mine(form) && vStuff != EYE) { outColour = vec4(0.0, 0.0, 0.0, 1.0); return; } // an eye smaller than a pixel is a light still, not a hole
    float px_per_m = screen.z / form.z;
#ifdef THROUGH
    if (abs(length(eye.xyz - vPos) - form.z) > 0.03) discard; // her own far side
    vec2 hidden = hidden_at(gl_FragCoord.xy, px_per_m);
    float shown_through = smoothstep(0.0, 0.35, hidden.x) * mix(uShown.x, uShown.y, hidden.y);
    if (shown_through <= 0.0) discard;
#endif

    // closer by nearly all of the gain goes into finer letters: they grow from 9 px to 13 at 7 m
    float level = GAIN * log(USUAL_M / length(eye.xyz - her.xyz)) / log(FINER), whole = floor(level);
    float next = smoothstep(0.40, 0.60, level - whole);
    float tall_m = LETTER_M * pow(FINER, -whole) * finer_of(vStuff);
    Sheet sheet = letters(weave, next < 1.0 ? tall_m : tall_m / FINER, dWx, dWy);
    if (next > 0.0 && next < 1.0) {
        Sheet finer = letters(weave, tall_m / FINER, dWx, dWy);
        sheet = Sheet(mix(sheet.colour, finer.colour, next), mix(sheet.ink, finer.ink, next));
    }
    float near = vStuff == EYE ? smoothstep(270.0, 540.0, px_per_m) : close_by(px_per_m); // an eye of few pixels is a light, no picture
    if (is_robe(vStuff)) { float lit = smoothstep(0.18, 0.60, light.a) * mix(1.0, smoothstep(0.55, 1.0, horizon.w), lit_rgb.w); light.rgb *= mix(mix(1.0, 1.5, lit), 1.0, near); sheet.colour *= mix(mix(1.1, 1.7, lit), 1.0, near); } // white silk: from afar it is she who is seen first
    float dark = 1.0 - water_there(form);
    vec3 seen = (has(FILL) ? light.rgb * dark * ground_of(vStuff, light.a * dark) * (1.0 - 0.5 * by_bolt()) : vec3(0.0));
    seen /= 1.0 + 2.0 * luminance(seen); // where all the light of a lamp falls the signs still stand out
    // where one colour meets another the border goes straight through the letters
    vec3 other = normalize(sheet.colour + 1e-3) - normalize(light.rgb + 1e-3);
    if (dot(other, other) > 0.10 && dark > 0.95) sheet.colour = light.rgb;
    if (has(LETTERS)) seen = mix(seen, sheet.colour * ink_of(vStuff, light.a), sheet.ink);

    // where one form lies over another: a soft shade, and close to the edge a dark line
    if (has(CONTACT)) seen *= 1.0 - (is_skin(vStuff) ? 0.42 : mix(0.80, 0.60, lit_rgb.w)) * smoothstep(0.05, 0.65, covered(px, form.z, 0.085 * px_per_m));
    float line = 0.0, rim = 0.0;
    for (int i = 0; i < 4; i++) {
        vec2 by = vec2(i < 2 ? 1 - 2 * i : 0, i < 2 ? 0 : 5 - 2 * i);
        vec4 there = form_at(px + by * 1.0);
        if (!is_mine(there) && there.w > NOBODY) line = max(line, smoothstep(0.002, 0.008, form.z - there.z));
        else if (is_silk(vStuff)) line = max(line, 0.6 * smoothstep(0.020, 0.060, form.z - there.z)); // her sleeve before her breast is the same cloth
    }
    if (has(OUTLINE)) seen *= 1.0 - 0.85 * line;
    // the thin edge of light on the side of the moon or the lamp: up and to the left
    const vec2 LIT[3] = vec2[](vec2(-1.5, 0), vec2(-1, 1), vec2(0, 1.5));
    for (int i = 0; i < 3; i++) {
        float there = form_at(px + LIT[i]).z;
        rim = max(rim, smoothstep(0.06, 0.16, there - form.z));
    }
    if (has(RIM) && vStuff != HAIR && vStuff != TAIL && vStuff != BLADE && !is_skin(vStuff)) seen += (light.rgb * 0.5 + mix(vec3(0.16, 0.21, 0.30), vec3(0.24, 0.21, 0.16), lit_rgb.w)) * rim * smoothstep(0.05, 0.35, light.a) * mix(1.7, 1.0, near) * (0.55 + 0.45 * horizon.w) * (is_folk(vStuff) ? 0.35 : 1.0);
    seen *= min(1.0, (is_steel(vStuff) ? 3.6 : mix(2.2, 1.35, shade_rgb.w)) / max(max(seen.r, max(seen.g, seen.b)), 1e-3)); // all of it, or orange light on white silk is cut to white. The glow begins at 2.3
    float glows = min(luminance(glow_rgb.rgb) / 0.030, 1.0);
    if (has(RIM) && glows > 0.0 && !is_folk(vStuff) && vStuff != EYE) { // a low sun burns along her edge on its side, and the sky there after it
        vec3 up_ = cross(right.xyz, fwd.xyz);
        vec2 way = vec2(dot(to_sun.xyz, right.xyz), dot(to_sun.xyz, up_));
        way *= clamp(0.020 * px_per_m, 2.2, 7.0) / max(length(way), 0.25);
        float edge = 0.0;
        for (int i = 1; i <= 3; i++) {
            vec4 there = form_at(px + way * float(i) / 3.0);
            edge += there.w < NOBODY ? 1.0 / 3.0 : 0.6 * smoothstep(0.10, 0.25, there.z - form.z) / 3.0;
        }
        if (edge > 0.0) {
            edge *= glows * (vStuff == BLADE ? 0.0 : vStuff == SHEATH || vStuff == HILT ? 0.12 : 1.0) * smoothstep(-0.80, 0.10, dot(to_sun.xyz, fwd.xyz));
            if (distance(to_light.xyz, to_sun.xyz) < 0.01) edge *= lit_at(vPos + to_light.xyz * 2.0, to_light.xyz, false);
            seen = mix(seen, vec3(2.15, 0.72, 0.13) * mix(vec3(1.0), light.rgb / max(max(light.r, max(light.g, light.b)), 1e-3), 0.25), edge);
        }
    }
    if (vStuff == EYE) { // white, iris, pupil and lashes; the iris is the light. From far off only that is left.
        float open = min(eyes[0].w, 1.0), inner = in_eye(vPlace, open), soft = clamp(fwidth(vPlace.y) * 2.0, 0.02, 0.6);
        float iris = iris_at(vPlace), round_ = clamp(fwidth(iris), 0.03, 0.5), day = lit_rgb.w;
        vec3 white = vec3(0.92, 0.90, 0.92) * light.rgb / max(max(light.r, max(light.g, light.b)), 1e-3) * min(luminance(light.rgb) * 1.25, 0.85) * mix(0.30, 1.0, smoothstep(0.0, 0.42, -eye_lids(vPlace, open).y)) * mix(0.55, 1.0, smoothstep(1.0, 0.62, abs(vPlace.x - 0.5) / 0.40));
        white *= mix(vec3(0.95, 1.35, 1.75), vec3(1.0), day); // in their own light
        vec3 blue = EYE_LIGHT * mix(2.3, 1.1, smoothstep(0.40, 0.90, iris)) + vec3(0.05, 0.14, 0.12) * smoothstep(0.9, 0.4, iris);
        blue *= 0.80 + 0.22 * sin(atan(1.0 - 2.0 * vPlace.y, vPlace.x - 0.5) * 17.0) * smoothstep(0.35, 0.6, iris);
        blue *= mix(0.30, 1.0, smoothstep(0.02, 0.44, -eye_lids(vPlace, open).y)); // in the shade of the lid
        blue *= mix(1.0, 0.16, smoothstep(0.80, 0.98, iris)); // its dark edge
        blue *= mix(0.02, 1.0, smoothstep(0.40 - round_, 0.40 + round_, iris)); // the pupil
        blue += 1.6 * smoothstep(0.17, 0.10, length(vec2((vPlace.x - 0.5) * 2.0 / 0.370 + 0.28, (0.95 - 2.0 * vPlace.y) / 0.61 - 0.30)));
        blue *= mix(vec3(0.62, 1.00, 1.20), vec3(1.0), day);
        blue *= mix(1.7, 0.80 * mix(1.0, 0.42 + 0.75 * luminance(light.rgb), 0.55), day); // it is a light of its own
        vec3 eye_ = mix(blue, white, smoothstep(1.0 - round_, 1.0 + round_, iris));
        vec3 point = (EYE_LIGHT * 2.2 + vec3(0.15, 0.55, 0.65)) * mix(2.0, 1.0, day);
        eye_ = near > 0.0 ? mix(point, eye_, near) : point; // so small a patch may have no light of its own (not a number): that made black holes of her eyes
        float is_eye = max(smoothstep(-soft, soft, inner), (1.0 - near) * smoothstep(0.05, 0.40, open)); // of few pixels all of it shines
        seen = is_eye < 1.0 ? mix(seen, eye_, is_eye) : eye_;
        seen = mix(seen, vec3(0.012, 0.010, 0.014), max(lashes(vPlace, open), 0.6 * under_lid(vPlace, open)) * mix(0.10, 1.0, near)); // far off only the light is left
    }
    float left = is_bandit(vStuff) || is_folk(vStuff) ? world_left() : 1.0; // only she stays when the world goes dark
    vec3 shown = seen * under_water(vPos) * left;
#ifndef WHOLE
    seen *= 1.0 - 0.88 * smoothstep(0.0, 0.45, swimmer.w);
    float sunk = swimmer.x > 0.0 ? her_depth(vPos) : 0.0;
    if (sunk > 0.0) {
        // deep things lose their colour in the water; rays.glsl lays its signs over them
        float clear = exp(-0.15 - 4.2 * sunk);
        shown = (seen * mix(vec3(0.30, 0.62, 0.72), vec3(1.0), clear) * clear + vec3(0.004, 0.010, 0.013) * (1.0 - clear)) * left;
    }
#endif
    outColour = vec4(shown, 1.0);
#ifdef THROUGH
    outColour = vec4(mix(shown, in_shade(shown, rim), smoothstep(0.15, 0.85, hidden.x) * (1.0 - hidden.y)), shown_through);
#endif
}
#endif
