// what stands on the land: one calm sheet of letters on black forms, no paint under them
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aGrain;
layout(location = 3) in vec2 aHalf;
layout(location = 4) in vec2 aPlace;
layout(location = 5) in uint aSeed;
layout(location = 6) in uint aStuff;
uniform vec3 uFrom;
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph; // below 0: a needle, and how long it is for its breadth
const int TILE = 17, RIDGE = 18, PLANK = 19, POST = 20, PAPER = 21, LAMP = 22, FIRE = 23, FLAG = 24, BARK = 25, NEEDLE = 26, ROCK = 27;

// code - 32, thin to dense
const int ROUGH[8] = int[](14, 26, 27, 13, 11, 88, 56, 5); // . : ; - + x X %
const int EVEN[8] = int[](14, 13, 94, 26, 29, 27, 11, 3); // . - ~ : = ; + #
const int GRAINY[8] = int[](7, 14, 26, 13, 29, 92, 1, 40); // ' . : - = | ! H

void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int stuff = int(aStuff);
    vec3 pos = aPos + uFrom, way = seen_from() - pos;
    float far = length(way), facing = dot(aNormal, way) / far;
    vec3 across = normalize(cross(aNormal, aGrain));
    float any = unit(aSeed), other = unit(hash_u(aSeed ^ 5u));
    vec3 stage = stage_of(pos + aNormal * 0.02, aNormal);
    stage += vec3(0.80, 0.90, 1.15) * 0.22 * max(facing, 0.0); // the side to the eye is never quite black
    float level = clamp(pow(luminance(stage), 0.6) * (0.55 + 0.45 * facing) + 0.24 * (any - 0.5), 0.0, 0.999);
    int step_ = int(level * 8.0);
    vec3 colour = vec3(0.36, 0.34, 0.50);
    float glyph = float(ROUGH[step_]);
    vec2 fill = vec2(0.92, 0.86); // of its cell: black stays between the rows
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
        colour = vec3(0.34, 0.25, 0.30);
        glyph = float(int[](93, 91, 7, 92)[aSeed & 3u]); // } { ' |
    } else if (stuff == NEEDLE) {
        colour = mix(vec3(0.05, 0.26, 0.22), vec3(0.16, 0.50, 0.42), any * any);
        colour *= 0.35 + 0.75 * clamp(aNormal.z, 0.0, 1.0);
    }
    vec3 seen = colour * stage * (0.75 + 0.5 * level);
    if (stuff == TILE || stuff == RIDGE) seen = colour * (0.30 * stage + 0.32 + 0.7 * lamp_light(pos, aNormal));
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
    if (stuff == PAPER || stuff == LAMP || stuff == FIRE) { // by day paper and stone, no longer a light
        bool is_lattice = stuff == PAPER && (glyph == 92.0 || glyph == 13.0);
        seen = mix(paper_by_day(stage) * (is_lattice ? 0.15 : 0.95), seen, lamps_left());
    }
    if (stuff >= SHOJI) { // the letter brings its sign and its brightness: set_build.h
        const vec3 MADE_OF[18] = vec3[](vec3(0.92, 0.88, 0.76), vec3(0.92, 0.86, 0.72), vec3(1.0), vec3(0.50, 0.33, 0.20), vec3(0.24, 0.17, 0.14),
            vec3(0.86, 0.82, 0.74), vec3(0.24, 0.30, 0.46), vec3(0.46, 0.46, 0.20), vec3(0.70, 0.54, 0.26), vec3(0.42, 0.43, 0.48), vec3(0.62, 0.07, 0.05), vec3(0.10, 0.14, 0.42),
            vec3(0.10, 0.26, 0.09), vec3(0.24, 0.34, 0.08), vec3(0.48, 0.50, 0.20), vec3(0.75, 0.16, 0.30), vec3(0.36, 0.22, 0.80), vec3(0.24, 0.40, 0.55));
        float tone = aPlace.y;
        glyph = aPlace.x;
        seen = MADE_OF[min(stuff - SHOJI, 17)] * stage * tone * 0.8;
        if (stuff == SHOJI) seen = mix(vec3(0.98, 0.90, 0.74) * (0.86 + 0.14 * stage), mix(vec3(0.95, 0.27, 0.045), vec3(1.60, 0.92, 0.38), clamp(tone - 0.2, 0.0, 1.0)) * tone, lamps_left());
        if (stuff == LANTERN) seen = mix(vec3(1.0, 0.94, 0.80) * (0.76 + 0.15 * stage), mix(vec3(0.95, 0.16, 0.02), vec3(2.0, 0.95, 0.32), pow(clamp(facing, 0.0, 1.0), 1.5)) * tone, lamps_left());
        // what the sky throws in under the eaves by day; and tiles that do not outshine her
        if (stuff == SET_WOOD || stuff == SET_TATAMI) seen *= mix(stuff == SET_WOOD ? 2.3 : 3.0, 1.0, lamps_left());
        if (stuff == SET_STONE) seen *= mix(0.55, 1.0, lamps_left());
        if (stuff == SET_TILE) seen *= mix(0.62, 1.0, lamps_left());
        if (stuff == FLAME) seen = vec3(2.0, 1.1, 0.35) * tone;
    }
    if (stuff == FLAG || stuff == ROCK) seen *= mix(1.0, 0.42, lit_rgb.w); // or they outshine her
    float size = facing < 0.04 ? 0.0 : 1.0;
    vAt = corner * 0.5 + 0.5;
    if (stuff == NEEDLE) {
        // a stroke in space, but never thinner than a pixel and a half
        vec3 look = way / far;
        across = normalize(cross(aGrain, look));
        float thick = max(aHalf.x, 1.0 * far / screen.z), reach = aHalf.y + thick;
        pos += (across * corner.x * thick * 1.6 - aGrain * corner.y * reach) * size;
        vAt = corner * vec2(1.6, reach / thick);
        glyph = -aHalf.y / thick;
    } else {
        pos += (across * corner.x * aHalf.x * fill.x + aGrain * corner.y * aHalf.y * fill.y) * size + aNormal * 0.006;
    }
    vGlyph = glyph;
    vColour = seen;
    gl_Position = to_screen * vec4(mirrored(pos), 1.0);
    gl_Position.z -= nearer_z(0.015, gl_Position.w);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float letter = ink_at(max(vGlyph, 0.0), vAt);
    float off = length(vec2(vAt.x, vAt.y - clamp(vAt.y, vGlyph, -vGlyph)));
    float soft = max(fwidth(vAt.x), 0.05);
    float ink = vGlyph < 0.0 ? smoothstep(1.0 + soft, 1.0 - soft, off) : letter;
    if (ink < 0.03) discard;
    outColour = vec4(vColour * in_water(), ink);
}
#endif
