// the ground: letters that belong to places of the land
#ifdef VERTEX
uniform int uPass;
out vec3 vPos;
void main() {
    bool hole;
    vPos = land_point(hole);
    gl_Position = (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(vPos, 1.0);
    if (hole) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
#else
in vec3 vPos;
uniform int uPass;
out vec4 outColour;

// What colour the land is where people keep it (scene lane). The wild land goes by its material: wild_land.glsl.
// aside: the grass is looked up this far off, so that a field ends in single letters.
vec3 ground_albedo(vec2 xy, float height, vec3 normal, vec2 aside, out float grassy) {
    float above_sea = height - origin.w, slope = length(normal.xy) / normal.z;
    vec2 at = xy + origin.xy;
    float patch_ = 0.5 + 0.25 * sin(at.x * 0.9 + 1.7 * sin(at.y * 0.37)) + 0.25 * sin(at.y * 1.1 + 1.3 * sin(at.x * 0.53));
    vec2 uv = (xy + aside - map.xy) / map.zw;
    vec4 tuft = textureLod(uTuftMap, uv, 0.0);
    grassy = tuft.r;
    vec3 earth = vec3(0.115, 0.078, 0.048) * (0.8 + 0.4 * patch_);
    vec3 sand = vec3(0.50, 0.38, 0.235), wet = vec3(0.17, 0.135, 0.10), rock = vec3(0.19, 0.19, 0.205);
    vec3 colour = earth;
    colour = mix(colour, sand, 1.0 - smoothstep(0.9, 1.4, above_sea));
    colour = mix(colour, wet, 1.0 - smoothstep(0.15, 0.32, above_sea));
    colour = mix(colour, rock, smoothstep(0.5, 0.7, slope));
    vec3 meadow = mix(vec3(0.050, 0.120, 0.030), vec3(0.105, 0.165, 0.035), clamp(tuft.g * 1.1, 0.0, 1.0));
    return mix(colour, meadow, smoothstep(0.1, 0.6, grassy));
}

void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    // The rows run across the picture and lie on the land: the camera never turns, so they stand still
    // under her feet and are upright letters all the same.
    vec2 across = right.xy, ahead = normalize(fwd.xy);
    float size = exp2(max(ceil(log2(length(eye.xyz - her.xyz) * screen.y / screen.z / 9.0)), 0.0));
    vec2 cell_m = vec2(COL_M, ROW_M / max(-fwd.z, 0.2)) * size;
    vec2 abs_xy = vPos.xy + mod(origin.xy, 1024.0);
    vec2 grid = vec2(dot(abs_xy, across), dot(abs_xy, ahead)) / cell_m;
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 77u);
    vec2 aside = (0.5 - at) * cell_m;
    vec2 centre = vPos.xy + across * aside.x + ahead * aside.y;
    vec3 pos = vec3(centre, height_at(centre)), normal = normal_at(centre, 0.7);
    float grassy;
    vec3 earth = ground_albedo(centre, pos.z, normal, (vec2(unit(seed), unit(hash_u(seed))) - 0.5) * 0.4, grassy);
    // muted: a lavender grey with a breath of the earth's own colour
    vec3 colour = mix(vec3(0.40, 0.38, 0.52), earth / max(luminance(earth), 0.02) * 0.30, 0.22);
    vec3 stage = stage_of(pos, normal) * mix(0.25, 1.0, stand_shade(centre, 0.0));
    float lit = luminance(stage);
    vec2 patch_at = centre + origin.xy;
    float patch_ = 0.5 + 0.25 * sin(patch_at.x * 1.9 + 1.7 * sin(patch_at.y * 0.9)) + 0.25 * sin(patch_at.y * 2.3 + 1.3 * sin(patch_at.x * 1.1));
    float level = clamp(lit * (0.62 + 0.45 * patch_) + 0.30 * (unit(seed) - 0.5), 0.0, 0.999);
    const int MARKS[10] = int[](94, 27, 29, 94, 11, 29, 28, 30, 11, 29); // ~ ; = ~ + = < > + =
    float glyph = float(MARKS[int(level * 10.0)]); // every cell has its letter; the light dims it
    vec2 in_letter = vec2(at.x, (1.0 - at.y - 0.14) / 0.72); // black between the rows
    float ink = ink_at(glyph, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
    ink *= 1.0 - step(0.35, grassy); // the grass stands on black
    float shore = pond_at(vPos.xy);
    if (shore < 1.0) { // only the marks on the water are land; between them one looks through
        float row = floor(grid.y * 1.0), drift = grid.x * 0.8 + 0.35 * sin(screen.w * 0.6 + row);
        uint mark = hash_at(ivec2(floor(drift), row), 9u);
        float wet = ink_at(94.0, clamp(vec2(fract(drift), in_letter.y), 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
        bool is_edge = shore > 0.955;
        if (wet < 0.5 || unit(mark) > (is_edge ? 0.75 : 0.055)) discard;
        outColour = vec4(vec3(0.10, 0.17, 0.30) * (is_edge ? 0.9 : 0.6) + lamp_light(pos, normal) * 0.25, 1.0);
        return;
    }
    outColour = vec4(BLACK + colour * (stage * mix(0.75, 1.35, level) + 0.14) * ink * mix(GROUND_BY_DAY, 1.0, shade_rgb.w), 1.0);
}
#endif
