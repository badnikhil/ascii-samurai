// the water of the pond and of the puddles, behind all that is mirrored or swims in it: signs on a dark blue-green, the sky
// in them, the grass of the bank, and near the edge the bottom
#ifdef VERTEX
out vec3 vPos;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 at = flood.y > 0.0 ? awake.xy + (0.5 + 0.5 * CORNER[gl_VertexID]) * awake.zw : pond.xy + CORNER[gl_VertexID] * pond.zw * 1.2;
    vPos = vec3(at, water_z());
    gl_Position = (to_screen * vec4(vPos, 1.0)).xyww; // as far as can be: it fills the hole in the land and hides nothing
}
#else
in vec3 vPos;
out vec4 outColour;
const vec2 CELL_M = vec2(0.066, 0.118);

void main() {
    bool is_puddle = pond_at(vPos.xy) > 1.05;
    if (is_puddle && flood.y == 0.0) discard;
    vec3 pos = is_puddle ? on_puddle(vPos - eye.xyz) : vPos; // where the eye meets the water
    float shore = pond_at(pos.xy), night = 1.0 - direct.w;
    vec2 across = right.xy, ahead = normalize(fwd.xy), abs_xy = pos.xy + mod(origin.xy, 1024.0);
    // far off larger ones, or they would be dust; in a puddle close by smaller ones too, or they would be paving
    vec2 cell_m = CELL_M * exp2(max(ceil(log2(length(pos - eye.xyz) / screen.z / 0.0065)), is_puddle ? -3.0 : 0.0));
    cell_m.y *= cell_stretch(pos);
    float is_level = smoothstep(-0.45, -0.25, fwd.z);
    vec2 grid = vec2(dot(abs_xy, across), dot(abs_xy, ahead)) / cell_m;
    if (is_puddle) grid = no_ruled_lines(grid, abs_xy);
    vec2 cell = floor(grid), at = grid - cell;
    uint seed = hash_at(ivec2(cell), 91u), more = hash_u(seed);
    vec2 off = (0.5 - at) * cell_m, centre = pos.xy + across * off.x + ahead * off.y;
    vec3 way = normalize(vec3(centre, pos.z) - eye.xyz), from = vec3(way.xy, -way.z); // what it mirrors comes from there
    float wave = swell(centre + mod(origin.xy, 1024.0), screen.w);

    Heaven sky_ = sky_shown(from, 0.007 * swell_slope(centre + mod(origin.xy, 1024.0), screen.w));
    vec3 heaven = sky_in_water(sky_, vec3(0.30, 1.16, 1.12), vec3(is_puddle ? 0.0 : 0.45, mix(0.012, 0.030, direct.w), 1.0));
    // the bank on the far side: the way the light came, was there grass in it?
    float bank = 0.0;
    vec2 to = from.xy / length(from.xy);
    for (int i = 1; i < 5 && !is_puddle; i++) {
        float far = 0.11 * float(i);
        vec2 there = centre + to * far;
        vec4 tuft = tuft_at(there, vec2(0.0));
        bank = max(bank, step(1.02, pond_at(there)) * step(0.2, tuft.r) * smoothstep(-0.05, 0.12, tuft.g * 2.55 - far * from.z / length(from.xy)));
    }
    vec3 mirror = mix(heaven, vec3(0.012, 0.045, 0.022) * (0.4 + 0.9 * luminance(lit_rgb.rgb)), bank * 0.85);
    float net = is_puddle ? 1.0 : nets(centre, 0.4); // one for each sign: the net of light is in them, hardly in the water between
    float depth = 1.0 - smoothstep(0.35, 1.0, shore); // it is dark in the middle
    vec3 deep = vec3(0.0010, 0.0105, 0.0125) * mix(0.6, 1.5, direct.w) * mix(1.5, 0.75, depth);
    vec3 streak = is_puddle ? lamps_mirrored(vec3(centre, pos.z), 1.0) : vec3(0.0);
    vec3 lamp = lamp_seen(lamp_on_land(vec3(centre, pos.z)).x) + fly_lit(vec3(centre, pos.z));
    vec3 body = deep * mix(1.0, net, 0.2) + mirror * mirror_of(sky_) + lamp * 0.0035;

    // every cell has its sign and keeps it; the swell runs through them as light
    int glyph = int[](94, 13, 94, 29, 94, 14, 13, 94)[seed & 7u]; // ~ - ~ = ~ . - ~
    if (bank > 0.5) glyph = int[](92, 7, 1, 92)[seed & 3u];      // | ' ! |
    float light = 0.20 + mix(0.55, 1.5 * wave * wave, direct.w) * (0.6 + 0.8 * unit(hash_u(seed ^ 3u)));
    vec3 sign_ = (deep * 3.0 * net * net + mirror) * light + lamp * 0.022 * wave;
    float crest = smoothstep(0.80, 0.93, wave + 0.10 * unit(more)) * (1.0 - bank);
    sign_ += heaven * 2.6 * crest;
    if (is_puddle) { // the sky lies in it, and signs where the swell turns them to the light
        float turned = smoothstep(0.42, 0.80, wave + 0.35 * (unit(more) - 0.5));
        body = (puddle_body() + 0.07 * direct.w * sky_colour(from)) * (0.8 + 0.4 * wave) + streak * 0.02; // the light of a lamp is in the signs, or it would be paint
        sign_ = body * 1.6 + heaven * mix(0.6, mix(1.2, 8.0, direct.w), turned) + streak * mix(0.7, 2.6, turned);
    }
    // the sky by Fresnel's law, as on still water of the land: much where the eye skims over it
    vec3 skims = is_puddle ? vec3(0.0) : sky_colour(from) * (0.02 + 0.98 * pow(1.0 - from.z, 5.0)) * (1.0 - 0.8 * bank);
    body = body * mix(1.0, 0.35, is_level) + 0.04 * skims; // its light is in its signs
    sign_ += (1.2 + 1.4 * crest) * skims;
    // a lamp on the far bank lies as a broken streak on the swell
    if (!is_puddle) sign_ += lamp_gleam(vec3(centre, pos.z), normalize(vec3(0.0, 0.12 * (wave - 0.5), 1.0)), 60.0) * 1.1;

    // the bottom, where it is not deep: pebbles and mud
    float bottom = smoothstep(0.80, 0.99, shore) * step(shore, 1.0) * (1.0 - 0.5 * crest);
    float open;
    vec3 mud = vec3(0.115, 0.085, 0.050) * (0.7 + 0.6 * unit(more)) * ((stage_unlit(vec3(centre, pos.z + WATER_M), vec3(0.0, 0.0, 1.0), open) + lamp) * 0.55 + 0.06);
    mud *= net;
    if (unit(hash_u(more)) < bottom * 0.8) { glyph = int[](79, 14, 79, 26)[more & 3u]; sign_ = mix(sign_, mud * 1.5, bottom); } // o . o :
    body = mix(body, mud * 0.16, bottom * 0.7);
    sign_ = max(sign_, 1.8 * body + 0.22 * heaven); // it can be read on any water, also on the dark side of a slow wave

    // stars stand still in the picture, as far things do; the swell puts them out and lights them again
    const float SKY_CELLS = 40.0; // to a way as long as the eye is high
    vec2 heaven_at = (pos.xy - eye.xy) / (eye.z - pos.z) * SKY_CELLS, star_cell = floor(heaven_at);
    uint star = hash_at(ivec2(star_cell), 7u);
    float is_star = is_puddle ? 0.0 : step(unit(star), 0.11) * night * step(direct.w, 0.5) * (1.0 - bank) * (1.0 - bottom);
    float ink = ink_at(float(glyph), vec2(at.x, 1.0 - at.y));
    // the sign has its own small box somewhere in the cell of the sky, as large as one on the water
    vec2 in_star = (fract(heaven_at) - 0.3 - 0.4 * vec2(unit(hash_u(star ^ 1u)), unit(hash_u(star ^ 2u)))) * (eye.z - pos.z) / SKY_CELLS;
    in_star = vec2(dot(in_star, across), -dot(in_star, ahead)) / CELL_M + 0.5;
    bool in_box = all(greaterThan(in_star, vec2(0.02))) && all(lessThan(in_star, vec2(0.98)));
    float shine = ink_at((star >> 9 & 3u) == 0u ? 11.0 : 10.0, clamp(in_star, 0.0, 1.0)) * float(in_box); // + *
    // close by a second, fainter row lies between the rows
    float between = ink_at(94.0, vec2(fract(grid.x + 0.37), 1.0 - fract(grid.y + 0.5))) * (1.0 - ink) * (1.0 - bottom);
    vec3 seen = mix(body, sign_, max(ink, mix(0.30, 0.75, is_level) * between)) * mix(1.0, cloud_light(centre), to_light.w) + vec3(0.50, 0.58, 0.72) * shine * is_star * (0.25 + 0.9 * unit(hash_u(star))) * smoothstep(0.15, 0.55, swell(centre * 1.7, screen.w * 1.3));
    outColour = vec4(seen * world_left(), 1.0);
}
#endif
