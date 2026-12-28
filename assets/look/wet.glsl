// Water on people and things. It fills the pores: the colour goes darker and fuller. The film on it is a mirror:
// a tight gleam towards sun, moon and lamps, and the sky where one looks along it. And it runs down in drops.
const int WATER_ON = 29; // LOOK_WET in look_tricks.h
const float WATER_SHARE = 0.45; // her_under.glsl keeps the share of light that is water in the number of a form
const float RUN_WIDE_M = 0.045; // from one trickle to the next

// A drop on its way down and the thin trail over it, 0..1. at_m: across, and down; much: 1 one in every column
float running(vec2 at_m, float much) {
    float col = floor(at_m.x / RUN_WIDE_M), aside = abs(fract(at_m.x / RUN_WIDE_M) - 0.5);
    uint own = hash_at(ivec2(int(col), 0), 913u);
    float apart_m = mix(0.30, 0.75, chance(own, 0u)), mps = mix(0.22, 0.60, chance(own, 8u));
    float over = fract(chance(own, 16u) - (at_m.y - mps * screen.w) / apart_m) * apart_m; // metres over the drop below
    return step(chance(own, 24u), much) * max(smoothstep(0.20, 0.06, aside) * smoothstep(0.030, 0.012, abs(over - 0.02)), 0.4 * smoothstep(0.13, 0.03, aside) * exp(-7.0 * over));
}
// the colour of something wet; left: how much of its light a soaked one still has
vec3 wet_colour(vec3 colour, float wet, float left) {
    vec3 full = max(mix(vec3(luminance(colour)), colour, 1.5), 0.0);
    return mix(colour, full * left, wet);
}
#ifndef VERTEX
bool is_hers(int stuff) { return !is_folk(stuff) && !is_bandit(stuff); }
// what soaks nothing up: water only stands on it
bool is_hard(int stuff) { return is_smooth(stuff) || stuff == GUARD || stuff == SHEATH || stuff == HILT || stuff == BANDIT_IRON; }
// How wet a place on her, a man or a villager is, 0..1. Rain wets first what looks up; her neck stays dry under her
// hat. She dries from the top: flood.w after rain, swimmer.y after wading, each with a ragged line.
float wet_on(int stuff, vec3 pos, vec3 normal, vec3 weave) {
    if (!has(WATER_ON) || stuff == EYE || stuff == FACE) return 0.0;
    vec2 rained = is_hers(stuff) ? wetness.xy : wetness.zw;
    float fell = is_hard(stuff) ? rained.y : min(rained.x * 2.0, 1.0), wet = clamp(fell * 1.7 - 0.7 * (0.5 - 0.5 * normal.z), 0.0, 1.0);
    if (!is_hers(stuff)) return wet;
    float ragged = 0.035 * sin(weave.x * 23.0) + 0.02 * sin(weave.x * 61.0 + 1.0);
    if (!is_hard(stuff)) wet *= smoothstep(0.02, -0.03, pos.z + ragged - flood.w);
    if (stuff != HAT) wet *= mix(smoothstep(1.55, 1.30, pos.z - her.z), 1.0, hat_leaves(pos, vec3(0.0, 0.0, 1.0)));
    return max(wet, smoothstep(0.0, is_hard(stuff) ? 0.9 : 0.25, swimmer.z) * smoothstep(0.012, -0.012, pos.z + 0.4 * ragged - swimmer.y));
}
// Wet cloth clings: narrow folds run down her, each its own height, some are missing, and each comes and goes along
// its way. 1 on the back of the highest, 0 between them and on what is no cloth
float wet_fold(int stuff, vec3 weave) {
    if (!(is_cloth(stuff) || stuff == SCARF || is_bandit_cloth(stuff))) return 0.0;
    float across = weave.x * weave.z / 0.095 + 0.35 * sin(weave.y * 7.0 + weave.x * 13.0) + 40.0, nth = floor(across);
    float own = unit(hash_u(uint(nth) + 71u)), comes = smoothstep(-0.5, 0.5, sin(weave.y * (5.0 + 6.0 * own) + 40.0 * own));
    return pow(0.5 - 0.5 * cos(6.2831853 * fract(across)), 5.0) * smoothstep(0.15, 0.75, own) * comes;
}
const float WET_FOLD_M = 0.0036; // so high they stand
// A light on them: drawn out along the way the water runs. way: to the light; falls: down the cloth
float down_the_fold(vec3 normal, vec3 way, vec3 to_eye, vec3 falls, float sharp) {
    vec3 half_way = way + to_eye;
    half_way -= falls * dot(half_way, falls) * 0.85;
    return smoothstep(0.0, 0.35, dot(normal, way)) * pow(max(dot(normal, normalize(half_way)), 0.0), sharp);
}
// beads of water that stand on steel and lacquer, 0..1: small domes, light on their upper rim
float beads(vec2 at_m) {
    vec2 q = at_m / 0.011, cell = floor(q);
    uint own = hash_at(ivec2(cell), 517u);
    vec2 off = q - cell - 0.5 - 0.4 * (vec2(chance(own, 0u), chance(own, 8u)) - 0.5);
    float round_ = 0.18 + 0.24 * chance(own, 16u);
    return step(chance(own, 24u), 0.4) * smoothstep(round_, 0.6 * round_, length(off)) * (0.35 + 0.65 * smoothstep(0.2, -0.6, off.y / round_));
}
// Darkens `colour` and returns the light on the water. place: as in armour_paint; clings: wet_fold; free: 1 where the
// sun reaches it
vec3 water_on(int stuff, inout vec3 colour, vec3 pos, vec3 normal, vec2 place, vec3 weave, float wet, float clings, float free) {
    if (wet <= 0.0) return vec3(0.0);
    float by_night = is_hers(stuff) ? 0.50 * (1.0 - lit_rgb.w) : 0.0; // soaked she keeps so much more of her light after dark, or she is a hole in it
    vec3 falls = normalize(vec3(0.0, 0.0, -1.0) + normal * normal.z + 1e-4), to_eye = normalize(eye.xyz - pos);
    vec3 along = dFdx(pos) * dFdx(weave.y) + dFdy(pos) * dFdy(weave.y); // the way weave.y grows
    vec2 at_m = vec2(weave.x * cols_of(weave, RUN_WIDE_M) * RUN_WIDE_M, along.z > 0.0 ? -weave.y : weave.y);
    if (stuff == HAT) { // the straw drinks it from the rim inward, in patches
        float patchy = 0.5 + 0.28 * sin(place.x * 31.0 + 2.0 * sin(place.y * 9.0)) + 0.22 * sin(place.x * 83.0 + 5.0 * place.y);
        colour = wet_colour(colour, smoothstep(0.0, 0.18, wetness.x * 1.9 - (1.0 - place.y) - 0.55 * patchy), 0.10 + by_night);
    } else if (is_robe(stuff)) { // white silk goes grey, and over shoulders and arms the skin shows through where it clings
        float close_ = smoothstep(1.12, 1.30, pos.z - her.z) * smoothstep(0.35, 0.75, 0.5 + 0.3 * sin(weave.x * 41.0 + 3.0 * weave.y) + 0.3 * sin(weave.y * 23.0 + weave.x * 9.0));
        colour = mix(colour, mix(luminance(colour) * (vec3(0.11, 0.12, 0.145) + by_night), linear(STUFF[SKIN]) * 0.28, 0.75 * close_), wet);
    } else if (stuff == HAIR || stuff == TAIL) { // single hairs become strands
        float strand = 0.5 + 0.5 * sin(weave.x * 88.0 + 2.0 * sin(weave.y * 6.0));
        colour *= mix(1.0, mix(0.10, 0.9, strand * strand), wet);
    } else colour = wet_colour(colour, wet, is_skin(stuff) ? 0.85 : stuff == BLADE || stuff == BANDIT_STEEL ? 0.55 : is_hard(stuff) ? 0.45 : (stuff == HAKAMA ? 0.035 : 0.11) + by_night);

    bool is_folded = is_cloth(stuff) || stuff == SCARF || is_bandit_cloth(stuff);
    float sharp = is_folded ? 24.0 : 400.0, lamps = 0.0;
    for (int i = 0; i < lamp_count.x; i++) {
        vec3 way = lamp_now[i].xyz - pos;
        float far2 = dot(way, way), far = sqrt(far2);
        if (lamp_now[i].w <= 0.0 || far > LAMP_REACH_M) continue;
        lamps += lamp_now[i].w * lamp_falls(far2) * far * down_the_fold(normal, way / far, to_eye, falls, sharp);
    }
    float of_sun = down_the_fold(normal, to_light.xyz, to_eye, falls, sharp) * free * to_light.w;
    float film = 0.45 + 0.75 * rough_at(at_m * vec2(3.0, 0.8), 2.3); // it is not even
    if (is_folded) film *= smoothstep(0.20, 0.90, clings);
    vec3 of_sky = sky_colour(normalize(vec3(reflect(-to_eye, normal).xy, 0.6))) * pow(1.0 - max(dot(normal, to_eye), 0.0), 3.0);
    float drops = running(at_m, wet * wet) * smoothstep(0.97, 0.80, abs(normal.z));
    if (is_hard(stuff) && !is_skin(stuff)) drops = max(drops, beads(vec2(weave.x * weave.z, at_m.y)));
    vec3 there = drops > 0.0 ? lit_rgb.rgb * mix(0.35, 0.60, lit_rgb.w) + 0.8 * lamp_light(pos, normal) : vec3(0.0); // PERF: the light a drop has
    return wet * film * (WARM * 2.0 * (1.0 - exp(-2.5 * lamps)) + lit_rgb.rgb * 3.0 * of_sun + 0.7 * of_sky) + drops * there * (stuff == BLADE ? 2.0 : 1.0);
}
#endif

// How wet a house, a stone, a fence is. soaks: wood and thatch, not stone and tile. Under eaves and between walls it
// stays dry: little sky, little rain.
float wet_thing(bool soaks, vec3 pos, vec3 normal) {
    float wet = has(WATER_ON) ? soaks ? wetness.z : wetness.w : 0.0;
    return wet <= 0.0 ? 0.0 : wet * smoothstep(0.30, 0.75, sky_open(pos + before_wall(normal))) * mix(0.7, 1.0, max(normal.z, 0.0));
}
// A letter of it. own: a number of the letter, it stands a little askew by it, so that here and there one throws a lamp
// or the sky to the eye. What it mirrors as a whole is in rays.glsl.
vec3 water_on_thing(bool soaks, vec3 seen, vec3 pos, vec3 normal, float own) {
    float wet = wet_thing(soaks, pos, normal);
    if (wet <= 0.0) return seen;
    vec3 askew = normalize(normal + 0.6 * (vec3(own, fract(own * 61.0), fract(own * 177.0)) - 0.5)), to_eye = normalize(seen_from() - pos);
    float glint = smoothstep(0.60, 1.0, own), slant = sqrt(max(1.0 - normal.z * normal.z, 0.0));
    vec2 across = slant > 0.05 ? vec2(-normal.y, normal.x) / slant : vec2(1.0, 0.0);
    float drops = slant > 0.2 ? running(vec2(dot(pos.xy + mod(origin.xy, 1024.0), across), -(pos.z + origin.z) / slant), wet) : 0.0;
    if (glint + drops <= 0.0) return wet_colour(seen, wet, 0.26); // PERF: most of them
    vec3 sky_light = sky_colour(vec3(normal.xy * 0.5, 0.7)), light = drops > 0.0 ? sky_light + 0.35 * lit_rgb.rgb + 0.8 * lamp_light(pos, normal) : vec3(0.0);
    vec3 thrown = 1.8 * glint * (5.0 * lamp_gleam(pos, askew, 50.0) + 0.6 * sky_light
                  + lit_rgb.rgb * 3.0 * to_light.w * pow(max(dot(askew, normalize(to_eye + to_light.xyz)), 0.0), 50.0));
    return wet_colour(seen, wet, 0.26) + wet * thrown / (1.0 + 0.8 * luminance(thrown)) + drops * light;
}
