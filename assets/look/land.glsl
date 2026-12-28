// the ground: letters that belong to places of the land
#ifdef VERTEX
uniform int uPass;
out vec3 vPos;
out float vUnder; // so far under the finer ring
out float vSnow;  // how deep it lies there
void main() {
    bool hole;
    vPos = land_point(hole, vUnder);
    vSnow = uPass == 0 && has_snow() ? snow_depth(vPos.xy, normal_at(vPos.xy, 0.7)) * smoothstep(1.0, 1.15, pond_at(vPos.xy)) : 0.0;
    vPos.z += vSnow;
    gl_Position = (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(vPos, 1.0);
    if (hole) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
#elif defined DEPTH_ONLY
void main() {} // its depth is all: for the shadow maps
#else
in vec3 vPos;
in float vUnder, vSnow;
out vec4 outColour;
const float FAR_BY_NIGHT = 0.45; // by eye: as dim as the last blades before it
vec3 snow_over(vec3 seen, vec2 at, vec3 stage, float open, float mark, uint seed) { // at: a place of the world
    return vSnow <= 0.0 ? seen : mix(seen, snow_seen(snow_light(stage, open, vec3(0.0, 0.0, 1.0)), vec2(mark, unit(hash_u(seed)))), snow_white(vSnow, at));
}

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
    if (vUnder > 0.0 && (flood.y > 0.0 || pond.z > 0.0)) { // seen through a hole of the ring above, where the water belongs
        vec3 up_ = eye.xyz - vPos;
        vec2 over = vPos.xy + up_.xy * (vUnder / up_.z);
        if (pond_at(over) < 1.0 || puddle_at(over) > 0.0) discard;
    }
    vec2 water = rain_on(vPos.xy), along = vPos.xy + mod(origin.xy, 1024.0);
    float puddle = water.y, px_m = length(vPos - eye.xyz) / screen.z;
    float in_m = puddle / max(length(vec2(dFdx(puddle), dFdy(puddle))), 1e-5) * px_m; // so far from the edge
    // the rim catches the light in some places and is lost in others
    float caught = smoothstep(0.40, 0.85, 0.5 + 0.3 * sin(dot(along, vec2(3.1, 1.7)) + 1.3 * sin(along.y * 2.3)) + 0.2 * sin(dot(along, vec2(-2.3, 4.9))));
    if (puddle > 0.0) { // a hole too, for pond.glsl
        float rim = caught * (1.0 - smoothstep(0.0, 0.06, in_m));
        if (rim < 0.02) discard;
        vec3 light = mix(vec3(0.05, 0.08, 0.13), vec3(0.17, 0.21, 0.25), lit_rgb.w) + lamps_mirrored(vPos, 0.6) * 0.5;
        outColour = vec4((puddle_body() + light * rim) * world_left(), 1.0);
        return;
    }
    float band = water.x * 0.75 * smoothstep(-0.30, 0.0, in_m) * (1.0 - 0.4 * caught); // soaked: darkest where the water begins
    // The rows run across the picture and lie on the land: the camera never turns, so they stand still
    // under her feet and are upright letters all the same.
    vec2 across = right.xy, ahead = normalize(fwd.xy);
    float size = exp2(max(ceil(log2(eye.w * screen.y / screen.z / 9.0)), 0.0));
    vec2 cell_m = vec2(COL_M, ROW_M / max(-fwd.z, 0.2)) * size;
    vec2 abs_xy = vPos.xy + mod(origin.xy, 1024.0);
    vec2 grid = vec2(dot(abs_xy, across), dot(abs_xy, ahead)) / cell_m;
    grid.y += unit(hash_at(ivec2(int(floor(grid.x)), 0), 78u)); // each column at its own height, or the garden is a ruled page
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 77u);
    float snow_mark = ink_at(one_of((seed & 4u) == 0u ? FOUR(11, 94, 26, 13) : FOUR(88, 94, 10, 11), seed), vec2(at.x, 1.0 - at.y)); // + ~ : - and x ~ * +
    if (vSnow > 0.0 && snow_white(vSnow, along) > 0.99) { // PERF: closed: all that is dear is under it
        if (pond_at(vPos.xy) < 1.0) discard;
        float open_sky;
        vec3 light = stage_unlit(vPos, normal_at(vPos.xy, 0.7), open_sky);
        light += (lamp_seen(lamp_on_land(vPos).x) + fly_lit(vPos)) * mix(0.35, 1.0, open_sky);
        outColour = vec4((BLACK + snow_seen(snow_light(light, open_sky, vec3(0.0, 0.0, 1.0)), vec2(snow_mark, unit(hash_u(seed))))) * world_left(), 1.0);
        return;
    }
    vec2 aside = (0.5 - at) * cell_m;
    vec2 centre = vPos.xy + across * aside.x + ahead * aside.y;
    vec3 pos = vec3(centre, height_at(centre)), normal = normal_at(centre, 0.7);
    float grassy;
    vec3 earth = ground_albedo(centre, pos.z, normal, (vec2(unit(seed), unit(hash_u(seed))) - 0.5) * 0.4, grassy);
    // muted: a lavender grey with a breath of the earth's own colour
    vec3 colour = mix(vec3(0.40, 0.38, 0.52), earth / max(luminance(earth), 0.02) * 0.30, 0.22);
    float open_;
    vec3 stage = stage_unlit(pos, normal, open_) * mix(0.25, 1.0, stand_shade(centre, 0.0));
    float lit = luminance(stage + lamp_light_still(pos, normal)); // chooses the sign
    vec2 patch_at = centre + origin.xy;
    float patch_ = 0.5 + 0.25 * sin(patch_at.x * 1.9 + 1.7 * sin(patch_at.y * 0.9)) + 0.25 * sin(patch_at.y * 2.3 + 1.3 * sin(patch_at.x * 1.1));
    float level = clamp(lit * (0.62 + 0.45 * patch_) + 0.30 * (unit(seed) - 0.5), 0.0, 0.999);
    // calm and dark, a dot here and there
    float glyph = unit(hash_u(seed ^ 3u)) > 0.10 ? 0.0 : (seed & 3u) == 0u ? 7.0 : 14.0; // ' .
    vec2 in_letter = vec2(at.x, (1.0 - at.y - 0.14) / 0.72); // black between the rows
    float ink = ink_at(glyph, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5);
    ink *= 1.0 - step(0.35, grassy); // the grass stands on black
    if (pond_at(vPos.xy) < 1.0) discard; // pond.glsl
    vec3 gleam = water.x == 0.0 ? vec3(0.0) : water.x * lamps_mirrored(pos, 0.0); // wet earth is dark, and shines towards a lamp
    if (counts.w != 0) { // trodden earth, browner and lighter than the water: crumbs, moss in drifts, fallen needles
        uint kind_ = seed ^ 23u;
        float moss = smoothstep(0.52, 0.80, patch_ + 0.35 * (unit(seed) - 0.5)), open = 0.0;
        for (int i = 0; i < 4; i++) { // the map knows cells only: a frayed edge out of four looks at it
            vec2 look = vec2(float(i & 1), float(i >> 1)) * 0.7 - 0.35 + 0.22 * sin(patch_at.yx * vec2(5.3, 4.1) + float(i));
            open += 0.25 - 0.25 * smoothstep(0.05, 0.6, textureLod(uTuftMap, (vPos.xy + look - map.xy) / map.zw, 0.0).r);
        }
        float bare = step(0.5, open + 0.5 * (unit(hash_u(kind_)) - 0.5));
        uint kind = hash_u(seed ^ 11u);
        bool is_needle = unit(kind) < 0.10 && moss < 0.5;
        float crumb = float(moss > 0.5 ? int[](2, 5, 7, 2)[kind >> 9 & 3u] : is_needle ? int[](15, 60, 13, 15)[kind >> 9 & 3u] : int[](14, 26, 7, 14, 12, 14, 27, 26)[kind >> 9 & 7u]); // " % ' "   / \ - /   . : ' . , . ; :
        vec3 what = moss > 0.5 ? vec3(0.036, 0.104, 0.022) : is_needle ? vec3(0.21, 0.115, 0.045) : vec3(0.134, 0.079, 0.042);
        float ink_here = ink_at(crumb, clamp(in_letter, 0.0, 1.0)) * step(abs(in_letter.y - 0.5), 0.5), mark = ink_here * bare;
        // the soil has one colour under each sign
        vec3 soil = mix(vec3(0.0118, 0.0067, 0.0038), vec3(0.0042, 0.0095, 0.0034), smoothstep(0.50, 0.80, patch_)) * mix(0.40, 1.0, smoothstep(0.1, 0.9, open)); // under the grass it goes on, darker
        // By lamp and moon the garden is black under few signs. By day it is earth and moss like any other, or a garden at
        // three in the afternoon is night: the toe takes away what is so dark.
        float sunny = lit_rgb.w * smoothstep(0.50, 0.85, horizon.w), by_day = 1.0 + 0.25 * lit_rgb.w * (1.0 - shade_rgb.w);
        soil *= mix(1.0, 3.3, sunny);
        what *= mix(1.0, 3.2, sunny);
        mark = max(mark, sunny * 0.75 * ink_here); // under short grass one sees the ground too, and it is of signs
        // the lamps shine under the stand of grass that hides sun and moon, and are asked once for soil and signs
        vec3 lamps = (lamp_seen(lamp_on_land(vPos).x) + fly_lit(vPos)) * mix(0.35, 1.0, open_);
        vec3 fall = (stage + lamps) * by_day + 0.16 * horizon.w;
        float dark = mix(1.0, 0.55, water.x) * (1.0 - band);
        vec3 seen = (soil + what * mark * (0.45 + 0.55 * unit(hash_u(kind)))) * fall * dark + gleam * (0.02 + 0.5 * mark);
        if (burns.x > 0.0) seen = burnt_over(seen, vPos.xy, px_m, fall);
        float far_m = length(vPos - eye.xyz), by_grass = smoothstep(0.4 * GRASS_ENDS_M, GRASS_ENDS_M, far_m);
        if (by_grass > 0.0) { // where no blades are drawn any more the meadow goes on as signs of the screen, up to the sky
            vec2 cell = letter_cell(7.0);
            vec3 meadow = meadow_at(patch_at).rgb * mix(FAR_BY_NIGHT, 1.0, lit_rgb.w) * (on_grass(stage, 0.80) + 0.12 * horizon.w);
            seen = mix(seen, in_letters(meadow, LETTERS_MIST, gl_FragCoord.xy, cell), by_grass);
        }
        outColour = vec4((BLACK + snow_over(seen, along, stage_unlit(vPos, normal, open_) + lamps, open_, snow_mark, seed)) * world_left(), 1.0);
        return;
    }
    colour *= mix(1.0, 0.55, water.x) * (1.0 - band);
    colour += gleam * 1.8 / max(stage * mix(0.75, 1.35, level) + 0.14, 0.05);
    vec3 seen = colour * (stage * mix(0.75, 1.35, level) + 0.14 * horizon.w) * ink * mix(GROUND_BY_DAY, 1.0, shade_rgb.w);
    outColour = vec4((BLACK + snow_over(seen, along, stage_of(vPos, normal), open_, snow_mark, seed)) * world_left(), 1.0);
}
#endif
