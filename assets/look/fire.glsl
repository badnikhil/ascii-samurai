// What flies from a fire or a blade, as fire_step.glsl left it. Colours are multiplied already: with alpha 0 they are light.
#ifdef VERTEX
layout(location = 0) in vec4 aAt;
layout(location = 1) in vec4 aGoes;
uniform vec4 uFire[FIRES_SHOWN], uFireIs[FIRES_SHOWN];
uniform vec4 uSpot[GRASS_SPOTS]; // of a fire in the grass, as in fire_step.glsl
uniform float uSpotSteams;
uniform int uSpots;
uniform vec4 uSpotIs[GRASS_SPOTS / 2]; // two in each: how much it burns, how far from its middle flames stand
vec2 spot_is(int spot) { return (spot & 1) == 0 ? uSpotIs[spot >> 1].xy : uSpotIs[spot >> 1].zw; }
uniform float uBack; // the picture is so long before the last step
out vec2 vOff;       // -1 .. 1 to the right and up
flat out vec4 vColour;
flat out float vGlyph; // below 0: a soft puff
flat out float vNear; // 1: so close that each sign of a flame must be read
flat out vec3 vToFire; // of smoke: which way its fire lies, right, up and towards the eye; 0: it is light itself
const int SMOKES = 0, FLAMES = 1, EMBERS = 2, SPARKS = 3;
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
vec3 flame_colour(float heat) { // yellow-white, orange, dark red
    return mix(mix(vec3(0.75, 0.07, 0.01), vec3(1.9, 0.55, 0.06), smoothstep(0.05, 0.45, heat)), vec3(2.3, 1.45, 0.50), smoothstep(0.45, 0.95, heat));
}
void main() {
    int id = gl_InstanceID, f = id & (FIRES_SHOWN - 1);
    uint own = hash_u(uint(id));
    float mine = unit(own), left = aAt.w, px_m = length(aAt.xyz - eye.xyz) / screen.z;
    vec3 at = aAt.xyz - aGoes.xyz * uBack;
    vec4 fire = uFire[f], is = uFireIs[f];
    int kind = id < FIRE_SMOKE ? SMOKES : id < FIRE_SMOKE + FIRE_FLAME ? FLAMES : id < FIRE_SMOKE + FIRE_FLAME + FIRE_EMBER ? EMBERS : SPARKS;
    bool of_grass = id >= FIRE_PARTICLES;
    float tall = (0.22 + 2.2 * fire.w) * sqrt(is.x); // of the flames
    uint again = of_grass ? uint(screen.w * 14.0) : 0u; // its signs change as they fly
    if (of_grass) {
        int nth = id - FIRE_PARTICLES;
        kind = nth < GRASS_SMOKE ? SMOKES : nth < GRASS_SMOKE + GRASS_FLAME ? FLAMES : EMBERS;
        f = int(abs(aGoes.w));
        fire = uSpot[f];
        is = vec4(spot_is(f).x, uSpotSteams, 0.0, 0.0);
        tall = max(fire.w, 0.0) * is.x;
    }
    vec2 half_m; // of the sign
    vec3 along = right.xyz, over = up.xyz;
    vToFire = vec3(0.0);
    vNear = 0.0;
    vGlyph = -1.0;
    vColour = vec4(0.0);
    if (left <= 0.0 || mine > mix(0.35, 1.0, quality[QUALITY_SMALL])) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }
    if (kind >= EMBERS) { // embers and sparks: streaks along their way
        bool is_spark = kind == SPARKS, is_splinter = is_spark && aGoes.w > 0.5;
        vec3 way = aGoes.xyz - fwd.xyz * dot(aGoes.xyz, fwd.xyz);
        float mps = length(way);
        if (mps > 0.05) { along = way / mps; over = cross(along, fwd.xyz); }
        float thick = max(is_spark ? 0.011 : 0.014, (is_spark ? 2.0 : 2.4) * px_m);
        half_m = vec2(max(mps / 90.0, thick), thick);
        vGlyph = is_spark || mps > 0.6 ? 13.0 : 10.0; // - *
        if (of_grass) { half_m = vec2(max(0.022, 5.0 * px_m)); vGlyph = one_of(FOUR(14, 12, 10, 14), own >> 3); } // . , * .
        float glows = left * (0.75 + 0.25 * sin(screen.w * 23.0 + 60.0 * mine));
        vColour = vec4(flame_colour(is_spark ? left : 0.75 * left) * (is_spark ? 2.6 : 2.0) * glows * world_left(true), 0.0);
        if (is_splinter) { half_m = vec2(0.030, 0.012); vColour = vec4(vec3(0.95, 0.66, 0.36) * world_left(), 1.0) * min(3.0 * left, 1.0); }
    } else if (kind == FLAMES) {
        bool is_puff = (id >> 5 & 7) == 0 && !of_grass; // a hundred of them side by side would be a wash of light
        float h = clamp((at.z - fire.z) / max(tall, 0.01), 0.0, 1.0), heat = left * (1.0 - 0.35 * h);
        if (of_grass) heat = 0.95 - 1.7 * h * (1.0 - 0.4 * h) + 0.3 * (left - 0.5) - 0.25 * mine; // or it would be as yellow as the straw
        vec3 colour = flame_colour(heat) * world_left(true);
        float near = smoothstep(200.0, 420.0, 1.0 / px_m);
        if (is_puff) {
            half_m = vec2(0.10, 0.16) * tall * mix(1.0, 0.6, h);
            vColour = vec4(colour * 0.075 * (1.0 - 0.75 * near), 0.0); // close by the signs are the flame
        } else {
            vNear = near;
            if (unit(hash_u(own ^ 5u)) < (of_grass ? 0.25 : 0.72) * vNear) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }
            float most_m = mix(0.058, 0.066, smoothstep(8.0, 60.0, float(uSpots))); // the more places burn the fewer signs has each: then larger ones
            float size = max(of_grass ? min(0.012 + 0.030 * tall, most_m) : 0.030 + 0.022 * tall, (of_grass ? 3.5 : 6.5) * px_m) * mix(1.1, 0.8, h);
            half_m = vec2(0.6, 1.0) * size;
            vColour = vec4(colour * mix(0.45, 1.25, unit(hash_u(own))) * (of_grass ? 0.6 : 1.0), 0.85); // one sign covers the next, or they would add up to paint
            vGlyph = of_grass && tall < 0.45 ? one_of(FOUR(7, 94, 14, 1), own >> 3) : one_of(left > 0.62 ? FOUR(3, 6, 32, 5) : left > 0.3 ? FOUR(8, 9, 4, 83) : FOUR(62, 7, 94, 1), (own >> 3) + again); // # & @ % then ( ) $ s then ^ ' ~ !
        }
    } else {
        bool is_puff = (id >> 5 & 15) == 0 && !of_grass; // on black ground they are grey discs
        float old = 1.0 - left, wide = 0.05 + 0.10 * old;
        // Far off small signs and puffs would run together to paint: there it is fewer and larger signs.
        float is_far = 1.0 - smoothstep(130.0, 260.0, 1.0 / px_m);
        if (!is_puff && unit(hash_u(own ^ 5u)) < 0.80 * is_far) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0); return; }
        vec3 way = fire.xyz + vec3(0.0, 0.0, 0.3) - at;
        float far2 = dot(way, way);
        vec3 lit = vec3(0.92, 0.98, 1.10) * luminance(lit_rgb.rgb) * mix(0.35, 0.8, lit_rgb.w) + vec3(0.16, 0.18, 0.20) * is.y + WARM * 2.2 * is.x * (0.85 + 0.15 * sin(screen.w * 13.0 + float(f))) / (far2 + 0.35);
        float thick = smoothstep(0.0, 0.12, old) * left * sqrt(left);
        half_m = is_puff ? vec2(0.22 + 0.55 * old) * min(0.35 + 1.6 * fire.w, 1.0) : vec2(0.6, 1.0) * max(wide, mix(6.0, 13.0, is_far) * px_m) * (is.z > 0.0 ? 0.4 : 0.7);
        vColour = vec4(mix(vec3(0.42, 0.42, 0.45), vec3(0.75), is.y) * lit * world_left(), 1.0) * thick * (1.0 + 0.8 * is.y) * (is_puff ? 0.13 * (1.0 - is_far) : is.z > 0.0 ? 0.20 : mix(0.34, 1.10, is_far));
        if (!is_puff) vGlyph = one_of(FOUR(94, 8, 9, 83), own >> 3); // ~ ( ) s
        if (of_grass) { // dark smoke, each sign another grey or they would run together, red from below; or a thin pale thread of steam
            bool is_steam = aGoes.w < 0.0;
            vec3 from_below = WARM * 1.5 * max(is.x, 0.25) * (1.0 - is.y) * exp(-0.9 * max(at.z - fire.z - 0.5 * tall, 0.0));
            vec3 by_night = vec3(0.92, 0.98, 1.10) * luminance(lit_rgb.rgb) * mix(0.35, 0.8, lit_rgb.w);
            half_m = vec2(0.6, 1.0) * max(is_steam ? 0.022 + 0.10 * old : 0.04 + 0.11 * old, mix(5.0, 11.0, is_far) * px_m);
            vColour = vec4(is_steam ? by_night + 0.20 : (0.16 * by_night + 0.12 * from_below) * mix(0.25, 1.7, unit(hash_u(own ^ 9u))), 1.0) * world_left() * thick * (is_steam ? 0.7 : 0.95);
        }
        vToFire = vec3(dot(way, right.xyz), dot(way, up.xyz), -dot(way, fwd.xyz)) / sqrt(far2);
    }
    vOff = CORNER[gl_VertexID % 6];
    gl_Position = to_screen * vec4(at + along * half_m.x * vOff.x + over * half_m.y * vOff.y, 1.0);
}
#else
in vec2 vOff;
flat in vec4 vColour;
flat in float vGlyph;
flat in float vNear;
flat in vec3 vToFire;
out vec4 outColour;
const float PUFF_WIDE = 6.0; // of the letters of a soft puff
void main() {
    float ink = ink_at(max(vGlyph, 0.0), vec2(vOff.x, -vOff.y) * 0.5 + 0.5);
    ink = mix(ink, smoothstep(0.35, 0.65, ink), vNear); // large signs have a clean edge
    vec3 colour = vColour.rgb;
    if (vGlyph < 0.0) { // a ball of smoke is bright on the side of the fire
        vec2 cell = letter_cell(PUFF_WIDE), off = gl_FragCoord.xy - cell_middle(gl_FragCoord.xy, cell);
        vec2 there = vOff - dFdx(vOff) * off.x - dFdy(vOff) * off.y; // in the middle of the cell
        float round_ = max(1.0 - dot(there, there), 0.0);
        ink = round_ * round_ * mix(PAPER_LIGHT, 3.0, letter_ink(round_, LETTERS_GLOW, off, cell));
        colour *= 1.0 + 0.9 * dot(vec3(there, sqrt(round_)), vToFire);
    }
    if (vNear > 0.0) { // a dark red edge round the sign parts it from those behind it
        float round_it = smoothstep(0.08, 0.22, textureLod(uGlyphs, vec3(vec2(vOff.x, -vOff.y) * 0.5 + 0.5, vGlyph), 2.0).r) * vNear;
        colour = mix(vec3(0.16, 0.020, 0.0) * world_left(true), colour, ink);
        ink = max(ink, round_it);
    }
    if (ink < 0.01) discard;
    outColour = vec4(colour, mix(vColour.a, 1.0, vNear)) * ink;
}
#endif
