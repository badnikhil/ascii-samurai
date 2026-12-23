// letters that lie in a surface: one light for each, narrow where the surface turns away
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aGrain;
layout(location = 3) in vec2 aHalf;
layout(location = 4) in vec2 aPlace;
layout(location = 5) in uint aSeed;
layout(location = 6) in uint aStuff;
uniform int uSheet; // -1 the deep one, 0 the letters, 1 the lights
out vec2 vAt;
flat out vec4 vColour;
flat out vec3 vGlyph;
const float KNEE = 0.75;
int ramp_of(int stuff) {
    if (stuff == HAIR || stuff == TAIL) return 1;
    if (stuff == SKIN || stuff == FACE) return 2;
    return 0;
}
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int stuff = int(aStuff);
    vec3 way = eye.xyz - aPos;
    float far = length(way), facing = dot(aNormal, way) / far;
    vec3 across = normalize(cross(aNormal, aGrain));
    // farther off, a quarter of the letters at twice the size, so that they stay letters
    float tall_px = 2.0 * aHalf.y * screen.z / far;
    float size = 1.0;
    uint kind = aSeed & 15u;
    float coarse = smoothstep(9.0, 5.0, tall_px);
    if (kind < 4u) size = 1.0 + coarse;
    else size = 1.0 - coarse;
    vec3 colour = stuff_colour(stuff, aPlace);
    float open = contact_at(aPos, aNormal) * 0.5 + 0.5;
    vec3 light = light_on(aPos + aNormal * 0.01, aNormal, open) * fold_open(stuff, aPlace);
    float level = luminance(light) / max(luminance(direct.rgb + sky.rgb), 1e-4);
    light *= stage_light(stuff < WOOD);
    vec3 half_way = normalize(to_light.xyz + way / far);
    float gloss = stuff == BLADE || stuff == GUARD || stuff == SHEATH ? 40.0 : stuff == HAIR || stuff == TAIL ? 18.0 : 0.0;
    float shine = gloss > 0.0 ? pow(max(dot(aNormal, half_way), 0.0), gloss) * luminance(direct.rgb) * lit_at(aPos, aNormal) : 0.0;
    if (stuff == HAIR || stuff == TAIL) shine *= 0.16;
    float rim = has(RIM) ? pow(1.0 - clamp(facing, 0.0, 1.0), 3.0) : 0.0;
    vec3 hue = colour / max(max(colour.r, colour.g), max(colour.b, 0.02));
    if (stuff == HAIR || stuff == TAIL) hue = vec3(0.15, 0.12, 0.17);
    // the sun behind her draws a line of light round her
    float behind = max(dot(-way / far, to_light.xyz), 0.0);
    float edge = (has(RIM) ? pow(1.0 - clamp(facing, 0.0, 1.0), 1.5) : 0.0) * smoothstep(-0.6, 0.2, dot(aNormal, to_light.xyz)) * (0.05 + 2.4 * behind);
    vec3 seen = mix(colour, hue * 0.55, 0.55) * light + (colour * 0.5 + 0.25) * direct.rgb * edge;
    level += edge * 0.8;
    level = pow(max(level, 0.0), 0.72); // more letters for the shade
    bool is_skin = stuff == FACE || stuff == SKIN;
    float step_out = 0.004;
    float jitter = unit(aSeed) * 0.7 - 0.35;
    if (uSheet < 0) {
        seen *= 0.20;
        level = level * 0.55 + 0.12;
        step_out = 0.0015;
        size *= 1.15;
    } else if (uSheet == 0) {
        seen = seen * (is_skin ? 1.30 : 1.05 + 0.5 * rim) + sky.rgb * rim * 0.30 + direct.rgb * shine * 0.4;
    } else {
        float bright = max(level * 1.15 - 0.62, 0.0) * 1.3 + shine * 0.5 + rim * 0.45 * (0.35 + level);
        if (bright < 0.16 || unit(hash_u(aSeed)) > 0.25 + bright) size = 0.0;
        seen = (colour * 0.75 + 0.20) * light * (0.95 + 0.6 * bright) + direct.rgb * shine * 0.8 + sky.rgb * rim * 0.5;
        level = 0.25 + bright * 0.6;
        step_out = stuff == FACE || stuff == SKIN ? 0.005 : 0.017;
        size *= 0.8;
    }
    // white cloth in the sun keeps its letters: no denser than an S, and never glaring
    if (!is_skin) level = min(level, 0.74);
    float peak = max(max(seen.r, seen.g), max(seen.b, 1e-4));
    if (peak > KNEE) seen *= (KNEE + (peak - KNEE) * 0.22) / peak;
    if (is_skin && uSheet != 0) size = 0.0;
    // the lights float over the surface: at the outline they would stick out like frayed thread
    if (facing < (uSheet > 0 ? 0.50 : 0.02) || !has(SURFACE)) size = 0.0;
    vGlyph = ramp_pick(ramp_of(stuff), level, jitter);
    vColour = vec4(haze(seen, aPos), 1.0);
    vec3 pos = aPos + aNormal * step_out;
    // the deep sheet is shifted by half a letter: it shows between the others
    if (uSheet < 0) pos += across * aHalf.x + aGrain * aHalf.y * 0.6;
    // taller than their cell, which a glyph does not fill, and each a little up or down: no stripes
    float slip = stuff == FACE || stuff == SKIN ? 0.0 : unit(hash_u(aSeed ^ 77u)) * 0.7 - 0.35;
    pos += (across * corner.x * aHalf.x * 1.16 + aGrain * (corner.y * 1.34 + slip) * aHalf.y) * size;
    vAt = corner * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= 0.0002 * gl_Position.w / far + 2.0 * NEAR_M * nearer_m(stuff) / max(gl_Position.w, NEAR_M);
}
#else
uniform int uSheet;
const float SHADE = 0.62; // the part of the light it takes from the sheet below
in vec2 vAt;
flat in vec4 vColour;
flat in vec3 vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_of(vGlyph, vAt);
    // a soft dark edge: every sheet darkens the one under it, or they run into one another
    float near_ink = textureLod(uGlyphs, vec3(vAt, vGlyph.z < 0.5 ? vGlyph.x : vGlyph.y), 3.6).r;
    float shade = uSheet < 0 ? 0.0 : SHADE * smoothstep(0.04, 0.34, near_ink);
    float cover = max(ink, shade);
    if (cover < 0.03) discard;
    outColour = vec4(vColour.rgb * ink / cover, cover);
}
#endif
