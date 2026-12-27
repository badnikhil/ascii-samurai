// what stands on the land: one calm sheet of letters on black forms, no paint under them
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aGrain;
layout(location = 3) in vec2 aHalf;
layout(location = 4) in vec2 aPlace;
layout(location = 5) in uint aSeed;
layout(location = 6) in uint aStuff;
layout(location = 7) in uint aLamp;
layout(location = 8) in vec2 aLamps; // letter_lamps.glsl
uniform vec3 uFrom;
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
flat out float vEdge; // 1: a dark edge round it, so that it stands before the one behind; 2: nothing but dark
const int TILE = 17, RIDGE = 18, PLANK = 19, POST = 20, PAPER = 21, LAMP = 22, FIRE = 23, FLAG = 24, BARK = 25, NEEDLE = 26, ROCK = 27;

// code - 32, thin to dense
const int ROUGH[8] = int[](14, 26, 27, 13, 11, 88, 56, 5); // . : ; - + x X %
const int EVEN[8] = int[](14, 13, 94, 26, 29, 27, 11, 3); // . - ~ : = ; + #
const int GRAINY[8] = int[](7, 14, 26, 13, 29, 92, 1, 40); // ' . : - = | ! H

// the colour of what it is made of, and its sign by how light it is there: 0 .. 7
void choose_sign(int stuff, int step_, float any, float other, out vec3 colour, out float glyph) {
    colour = vec3(0.36, 0.34, 0.50);
    glyph = float(ROUGH[step_]);
    if (stuff == TILE) {
        colour = mix(vec3(0.17, 0.23, 0.46), vec3(0.27, 0.32, 0.58), other);
        glyph = float(EVEN[step_]);
        if (other > 0.93) glyph = 78.0; // an n: a tile that catches the light
    } else if (stuff == RIDGE) {
        colour = vec3(0.42, 0.42, 0.62);
        glyph = (aSeed & 1u) == 0u ? 29.0 : 3.0; // = #
    } else if (stuff == PLANK) {
        colour = vec3(0.30, 0.21, 0.19);
        glyph = float(GRAINY[step_]);
    } else if (stuff == POST) {
        colour = vec3(0.34, 0.26, 0.30);
        glyph = (aSeed & 1u) == 0u ? 92.0 : 40.0; // | H
    } else if (stuff == FLAG) {
        colour = vec3(0.46, 0.44, 0.58);
        glyph = float(EVEN[min(step_ + 1, 7)]);
    } else if (stuff == ROCK) {
        colour = vec3(0.40, 0.42, 0.66);
        glyph = float(ROUGH[step_]);
    } else if (stuff == BARK) {
        colour = vec3(0.46, 0.31, 0.36);
        glyph = aPlace.x;
        colour *= aPlace.y;
    } else if (stuff == NEEDLE) {
        glyph = aPlace.x;
        colour = mix(vec3(0.025, 0.300, 0.170), vec3(0.160, 0.800, 0.430), any * any);
        colour *= aPlace.y * 4.6;
    }
}

// paper, lamps and fire: a light by night, by day paper and stone
vec3 glowing(int stuff, float any, float facing, vec3 stage, inout float glyph) {
    vec3 seen;
    if (stuff == PAPER) {
        // a lattice in front of the paper; the light stands low behind it and to one side
        vec2 bar = abs(fract(aPlace * vec2(4.0, 5.0) - 0.02) - 0.5);
        float hot = exp(-2.2 * dot((aPlace - vec2(0.45, 0.62)) * vec2(1.0, 1.1), (aPlace - vec2(0.45, 0.62)) * vec2(1.0, 1.1)));
        seen = mix(vec3(0.62, 0.15, 0.022), vec3(1.35, 0.62, 0.16), hot * (0.7 + 0.5 * any));
        glyph = float(int[](3, 40, 29, 46, 11, 5, 3, 58)[aSeed & 7u]); // # H = N + % # Z
        if (bar.x > 0.43 || bar.y > 0.44) { seen = vec3(0.17, 0.055, 0.03); glyph = bar.x > 0.43 ? 92.0 : 13.0; }
    } else if (stuff == LAMP) {
        float hot = clamp(facing, 0.0, 1.0);
        seen = mix(vec3(0.90, 0.08, 0.015), vec3(1.9, 0.55, 0.12), hot * hot);
        glyph = float(int[](8, 29, 9, 29)[aSeed & 3u]); // ( = ) =
    } else if (stuff == FIRE) {
        seen = mix(vec3(1.0, 0.30, 0.05), vec3(2.0, 1.1, 0.35), any);
        glyph = float(int[](10, 3, 56, 32)[aSeed & 3u]); // * # X @
    }
    bool is_lattice = stuff == PAPER && (glyph == 92.0 || glyph == 13.0);
    return mix(paper_dark(stage) * (is_lattice ? 0.15 : 0.95), seen, paper_lit(aLamp));
}

// what set_build.h has laid: its letters bring their brightness
vec3 seen_in_set(int stuff, float facing, vec3 stage, float by_fire) {
    const vec3 MADE_OF[19] = vec3[](vec3(0.92, 0.88, 0.76), vec3(0.92, 0.86, 0.72), vec3(1.0), vec3(0.50, 0.33, 0.20), vec3(0.24, 0.17, 0.14),
        vec3(0.86, 0.82, 0.74), vec3(0.24, 0.30, 0.46), vec3(0.46, 0.46, 0.20), vec3(0.78, 0.54, 0.19), vec3(0.42, 0.43, 0.48), vec3(0.62, 0.07, 0.05), vec3(0.10, 0.14, 0.42),
        vec3(0.10, 0.26, 0.09), vec3(0.19, 0.36, 0.05), vec3(0.42, 0.53, 0.14), vec3(0.75, 0.16, 0.30), vec3(0.36, 0.22, 0.80), vec3(0.50, 0.42, 0.33), vec3(0.62, 0.78, 0.92));
    float tone = aPlace.y, burns = paper_lit(aLamp);
    vec3 seen = MADE_OF[min(stuff - SHOJI, 18)] * stage * tone * 0.8;
    if (stuff == SHOJI) seen = mix(vec3(0.98, 0.90, 0.74) * (0.86 + 0.14 * stage) * no_light_behind(), mix(vec3(0.95, 0.27, 0.045), vec3(1.60, 0.92, 0.38), clamp(tone - 0.2, 0.0, 1.0)) * tone * mix(0.06, 1.0, aLamps.x), burns) * mix(0.29, 0.72, burns);
    if (stuff == LANTERN) seen = mix(vec3(1.0, 0.94, 0.80) * (0.76 + 0.15 * stage) * no_light_behind(), mix(vec3(0.95, 0.16, 0.02), vec3(2.0, 0.95, 0.32), pow(clamp(facing, 0.0, 1.0), 1.5)) * tone, burns) * mix(0.29, 1.15, burns);
    // what the sky throws in under the eaves by day; and tiles that do not outshine her
    if (stuff == SET_WOOD || stuff == SET_TATAMI) seen *= mix(stuff == SET_WOOD ? 2.3 : 3.0, stuff == SET_WOOD ? 0.80 : 1.0, lamps_left());
    if (stuff == SET_BAMBOO || stuff == SET_WATER) seen *= min(1.0, mix(9.0, 0.30, lamps_left()) / max(luminance(seen), 1e-3)); // beside a lamp it would glow as lit paper does
    if (stuff == SET_BAMBOO || stuff == SET_WOOD || stuff == SET_STRAW) seen *= min(1.0, mix(0.50, 9.0, lamps_left()) / max(luminance(seen), 1e-3)); // nor by day: the glow begins at 0.55
    if (stuff == SET_STONE || stuff == WARM_STONE) seen *= mix(0.55, 1.0, lamps_left()) * min(1.0, mix(0.24, 0.80, by_fire) / max(luminance(seen), 1e-3)); // the sill beside a flame outshone her
    if (stuff == SET_TILE) seen *= mix(0.40, 0.65, lamps_left());
    if (stuff == FLAME) seen = vec3(2.0, 1.1 * min(tone, 1.0), 0.35 * tone * tone) * tone; // the cooler the redder
    return seen;
}

vec3 when_wet(vec3 seen, vec3 pos, float other) {
    // wet boards and stones: darker, and here and there a sign that the sky or a lamp lights up
    float wet = wet_at(pos.xy), glint = smoothstep(0.72, 1.0, other);
    if (wet <= 0.0) return seen;
    return seen * (1.0 - 0.38 * wet) + wet * (lamps_mirrored(pos, 0.3) * (0.10 + 0.9 * glint) + mix(vec3(0.05, 0.07, 0.12), vec3(0.26, 0.29, 0.32), lit_rgb.w) * glint);
}

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int stuff = int(aStuff);
    vec3 pos = swung(aPos + uFrom, aLamp), way = seen_from() - pos;
    float far = length(way), facing = dot(aNormal, way) / far;
    vec3 grain_ = swing_way(aGrain, aLamp), across = normalize(cross(swing_way(aNormal, aLamp), grain_)); // the light goes by where it hangs at rest: that chooses its signs
    float any = unit(aSeed), other = unit(hash_u(aSeed ^ 5u));
    float open;
    vec3 unlit = stage_unlit(pos + aNormal * 0.02, aNormal, open), lamps = lamp_seen(stuff == SHOJI ? 0.0 : aLamps.x);
    unlit += vec3(0.80, 0.90, 1.15) * 0.22 * max(horizon.w, 0.4) * max(facing, 0.0); // the side to the eye is never quite black
    if (under_sky(pos) < 1.0) unlit = unlit * under_sky(pos) + BOUNCED * WARM; // what walls and floor throw back: in her shadow the boards still have their signs
    float by_fire = fire_on(pos, vec3(0.0)).y;
    unlit *= 1.0 - by_fire * mix(0.70, 0.0, lit_rgb.w);
    vec3 stage = unlit + (lamps + fly_lit(pos)) * mix(0.35, 1.0, open);
    vec3 still = unlit + lamp_seen_still(aLamps.y) * mix(0.35, 1.0, open); // chooses the sign
    float level = clamp(pow(luminance(still), 0.6) * (0.55 + 0.45 * facing) + 0.24 * (any - 0.5), 0.0, 0.999);
    int step_ = int(level * 8.0);
    vec3 colour;
    float glyph;
    choose_sign(stuff, step_, any, other, colour, glyph);
    vec2 fill = vec2(0.92, 0.86); // of its cell: black stays between the rows
    vec3 seen = colour * stage * (0.75 + 0.5 * level);
    if (stuff == TILE || stuff == RIDGE) seen = colour * (0.30 * stage + 0.32 * max(horizon.w, 0.4) + 0.7 * lamps);
    if (stuff == PAPER || stuff == LAMP || stuff == FIRE) seen = glowing(stuff, any, facing, stage, glyph);
    if (stuff >= SHOJI) { // the letter brings its sign and its brightness: set_build.h
        glyph = aPlace.x;
        seen = seen_in_set(stuff, facing, stage, by_fire);
    }
    if (aNormal.z > 0.3 && (stuff == FLAG || stuff == ROCK || stuff == PLANK || (stuff >= SHOJI && stuff != LANTERN && stuff != FLAME && stuff != SET_TILE))) {
        seen = when_wet(seen, pos, other);
    }
    bool is_laden = has_snow() && stuff == NEEDLE && aNormal.z > 0.30 + 0.30 * other - 2.0 * min(snow_lies.y, 0.12); // a cushion on the spray
    if (has_snow() && stuff != PAPER && stuff != LAMP && stuff != FIRE && stuff != SHOJI && stuff != FLAME) {
        bool is_open = stuff == TILE || stuff == RIDGE || stuff == SET_TILE || stuff == NEEDLE || stuff == LANTERN;
        float on = stuff == NEEDLE ? float(is_laden && any > 0.35) : snow_on_thing(pos, aNormal, is_open);
        if (stuff == SET_LEAF + 3 || stuff == SET_LEAF + 4) on = 1.0; // blossom and iris: buried
        if (on > 0.003 + 0.030 * other) {
            if (stuff != NEEDLE) glyph = snow_sign(aSeed);
            if (!is_open && aNormal.z > 0.7) lamps = max(lamps, lamp_seen(lamp_sum(pos + vec3(0.0, 0.0, 0.05), aNormal, ON_SOIL))); // as bright as the snow of the ground beside it
            seen = snow_light(unlit + lamps * mix(0.35, 1.0, open), open, aNormal) * mix(0.85, 1.20, any);
            stuff = ROCK + 100; // nothing below is for it
        }
    }
    if (stuff == NEEDLE) seen += luminance(colour) * lamps * 1.6; // so red a light finds little in their green, more in their wax
    if (stuff == NEEDLE) seen *= min(1.0, mix(0.70, 0.33, lit_rgb.w) / max(luminance(seen), 1e-3)); // no single needle glows, by day none outshines her
    if (stuff == FLAG || stuff == ROCK) seen *= mix(1.0, 0.42, lit_rgb.w); // or they outshine her
    stuff = int(aStuff);
    bool is_sign = stuff == NEEDLE || stuff == BARK; // it turns to the eye
    float size = is_sign ? 1.0 - uMirror : facing < 0.04 || house_moves(pos, aLamp) > ROOF_GONE_M ? 0.0 : 1.0; // the pine is left out of the water
    vAt = corner * 0.5 + 0.5;
    if (is_sign) { // in the plane of the picture, or it is squeezed
        across = normalize(cross(way, aGrain));
        fill = vec2(1.0);
    }
    pos.z += house_moves(pos, aLamp);
    pos += (across * corner.x * aHalf.x * fill.x + grain_ * corner.y * aHalf.y * fill.y) * size + aNormal * 0.006;
    vEdge = stuff != NEEDLE ? 0.0 : glyph == 0.0 ? (is_laden ? 3.0 : 2.0) : 1.0;
    vGlyph = glyph;
    vColour = seen * world_left(stuff == PAPER || stuff == LAMP || stuff == FIRE || stuff == SHOJI || stuff == LANTERN || stuff == FLAME);
    gl_Position = mirrored_on_screen(pos);
    gl_Position.z -= nearer_z(0.015, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph, vEdge;
out vec4 outColour;
const float SPIKES = 11.0;
const vec3 DARK = vec3(0.0009, 0.0010, 0.0018); // as in land.glsl
void main() {
    if (is_torn(0.0)) discard;
    if (vEdge > 1.5) { // the inside of a spray, ragged as needles are: one does not look through a crown
        vec2 off = vAt * 2.0 - 1.0;
        float spike = abs(fract(atan(off.y, off.x) / 6.2831853 * SPIKES) - 0.5) * 2.0;
        if (length(off) > mix(0.60, 1.0, spike)) discard;
        outColour = vec4(vEdge > 2.5 ? vColour * 0.62 : DARK * world_left(), 1.0);
        return;
    }
    float ink = ink_at(vGlyph, vAt);
    float cover = max(ink, vEdge * smoothstep(0.04, 0.22, texture(uGlyphs, vec3(vAt, vGlyph), 1.5).r));
    if (cover < 0.03) discard;
    outColour = vec4(vColour * in_water() * ink / cover, cover);
}
#endif
