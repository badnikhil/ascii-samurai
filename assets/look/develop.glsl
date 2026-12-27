// light to colours of the screen
// not dimmed: it works on the finished picture
#ifdef VERTEX
uniform sampler2D uPicture;
out vec2 vUv;
flat out vec4 vEyes[2]; // w: how bright the eye is in the picture, 0 when something covers it
void main() {
    for (int i = 0; i < 2; i++) {
        vec3 at = eye_on_screen(i), sum = vec3(0.0);
        for (int tap = 0; tap < 9; tap++)
            sum += textureLod(uPicture, (at.xy + (vec2(tap % 3, tap / 3) - 1.0) * 0.12 * at.z) / screen.xy, 0.0).rgb;
        vEyes[i] = vec4(at, clamp((sum.b - sum.r) / 9.0, 0.0, 1.0) * eyes[i].w);
    }
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
// Dim ink sinks into black and bright ink stays, else the picture is one even carpet. What is as bright as the toe
// (x) keeps half of its light, what is as bright as y all of it. Under a high sun the ground is bright, else it is not.
const vec2 TOE_BY_DAY = vec2(0.016, 0.10), TOE_BY_NIGHT = vec2(0.013, 0.040);
vec3 with_toe(vec3 seen) {
    vec2 toe = mix(TOE_BY_NIGHT, TOE_BY_DAY, smoothstep(0.10, 0.60, to_sun.z));
    float level = luminance(seen) / toe.x, kept = toe.y / toe.x;
    level *= sqrt(level);
    return seen * level / (level + 1.0) * (1.0 + 1.0 / (kept * sqrt(kept)));
}
// The colours of the hour (look_light.c). What is warm keeps its own colour among cool shadows, and white stays white.
vec3 graded(vec3 seen) {
    float level = luminance(seen), most = max(max(seen.r, max(seen.g, seen.b)), 1e-5), least = min(seen.r, min(seen.g, seen.b));
    float warm = clamp((seen.r - seen.b) / most, 0.0, 1.0), white = smoothstep(0.25, 0.80, level) * (1.0 - smoothstep(0.15, 0.50, (most - least) / most));
    vec3 tint = mix(mix(dims.rgb, vec3(1.0), 0.75 * warm), brights.rgb, smoothstep(0.03, 0.35, level));
    // never less than 0.6 of what it was: a weak blue in strong green would be the small rest of two like numbers, all
    // rounding, and could grow while the world goes dark
    return max(mix(vec3(level), seen, dims.w), 0.6 * seen) * mix(tint, vec3(1.0), white) * exp2(-brights.w * (1.0 - smoothstep(0.10, 0.70, level)));
}
in vec2 vUv;
flat in vec4 vEyes[2];
uniform sampler2D uPicture, uGlow, uHerForm;
uniform sampler2DMS uDepth;
const float GLOW_ON_HER = 0.35; // the rest would veil her: she stands clear before a glow
out vec4 outColour;
vec3 halo_at(vec2 px) { // of lamps and all that is bright
    vec2 uv = px / screen.xy, half_texel = 0.5 / vec2(textureSize(uGlow, 0));
    vec3 glow = vec3(0.0);
    for (int tap = 0; tap < 4; tap++)
        glow += textureLod(uGlow, uv + (vec2(tap & 1, tap >> 1) * 2.0 - 1.0) * half_texel, 0.0).rgb * 0.26 / 4.0;
    return has(GRADE) ? glow * brights.rgb : glow;
}
vec3 eye_light_at(vec2 px) {
    vec3 glow = vec3(0.0);
    for (int i = 0; i < 2; i++) {
        float z = vEyes[i].z, off = distance(px, vEyes[i].xy) / z, off2 = off * off;
        vec3 far = EYE_LIGHT * 0.34 * exp(-7.0 * off2); // a point: with a halo her whole face shone from afar
        vec3 between = EYE_LIGHT * vec3(0.55, 0.90, 1.0) * (0.24 * exp(-5.5 * off2) + 0.006 * exp(-0.9 * off2)); // the eyes are 1.8 z apart: two lights, not one
        vec3 near = EYE_LIGHT * (0.110 * exp(-3.4 * off2) + 0.008 * exp(-0.8 * off2));
        glow += vEyes[i].w * mix(mix(far, between, smoothstep(5.0, 7.0, z)), near, smoothstep(7.0, 22.0, z));
    }
    return glow;
}
const float HALO_WIDE = 6.0, EYE_WIDE = 5.0; // of the letters
// The eye itself is no halo: what shines on it stays, and so does a glow no wider than a letter.
vec3 eye_glow(vec2 px) {
    float off = min(distance(px, vEyes[0].xy) / vEyes[0].z, distance(px, vEyes[1].xy) / vEyes[1].z);
    if (off > 3.0) return vec3(0.0); // PERF: nothing of it can be seen so far away
    vec2 cell = letter_cell(EYE_WIDE);
    vec3 here = eye_light_at(px);
    float halo = smoothstep(0.20, 0.27, off) * smoothstep(1.0, 2.0, vEyes[0].z / cell.x);
    return mix(here, in_letters(eye_light_at(cell_middle(px, cell)), LETTERS_GLOW, px, cell), halo);
}
void main() {
    vec2 px = vUv * screen.xy, off = (vUv - 0.5) * vec2(1.0, 0.8);
    float shown = 1.25 * (1.0 - 0.45 * dot(off, off));
    vec3 seen = max(texture(uPicture, vUv).rgb * shown, 0.0);
    // Before any glow is added: a world that goes dark under a glow that stays would else turn towards the glow's
    // colour, and that one would get brighter.
    if (has(GRADE)) seen = graded(seen);
    if (has(GLOW)) {
        // The signs round a light take it on by how bright they are, so the paper between them stays dark: laid evenly over
        // both it was a veil. Where there is little to take it, on dark paper, signs of its own carry it.
        vec2 cell = letter_cell(HALO_WIDE), middle = cell_middle(px, cell);
        // Round a bolt it is nearly all in the sparks.
        vec3 glow = 1.6 * (1.0 - 0.85 * strike.w) * halo_at(px) * min(luminance(seen) / 0.12, 1.0);
        bool is_hers = is_somebody(uHerForm, uDepth, px);
        if (!is_hers && unit(hash_at(ivec2(middle / cell), 91u)) < mix(0.30, 0.70, strike.w)) {
            vec3 there = halo_at(middle);
            glow += 2.5 * smoothstep(0.10, 0.02, luminance(seen)) * there * letter_ink(letter_level(there), LETTERS_GLOW, px - middle, cell);
        }
        if (is_hers) glow *= GLOW_ON_HER;
        glow /= 1.0 + 1.5 * luminance(seen) / shown; // round a light, not over its own letters
        seen += shown * (glow + eye_glow(px)) * mix(1.0, 1.4, lit_rgb.w);
    }
    if (has(TOE)) seen = with_toe(max(seen, 0.0));
    seen = seen * (1.0 + seen / 9.0) / (1.0 + seen * 0.85);
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    outColour = vec4(pow(max(seen, 0.0), vec3(1.0 / 2.2)) + (noise - 0.5) / 255.0, 1.0);
}
#endif
