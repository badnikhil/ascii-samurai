// Water on people and things. It fills the pores: the colour goes darker and fuller. The film on it is a mirror:
// a tight gleam towards sun, moon and lamps, and the sky where one looks along it. And it runs down in drops.
const int WATER_ON = 29; // LOOK_WET in look_tricks.h
const float RUN_WIDE_M = 0.045; // from one trickle to the next

// A drop on its way down and the thin trail over it, 0..1. at_m: across, and down; much: 1 one in every column
float running(vec2 at_m, float much) {
    float col = floor(at_m.x / RUN_WIDE_M), aside = abs(fract(at_m.x / RUN_WIDE_M) - 0.5);
    uint own = hash_at(ivec2(int(col), 0), 913u);
    float apart_m = mix(0.30, 0.75, chance(own, 0u)), mps = mix(0.22, 0.60, chance(own, 8u));
    float over = fract(chance(own, 16u) - (at_m.y - mps * screen.w) / apart_m) * apart_m; // metres over the drop below
    return step(chance(own, 24u), much) * max(smoothstep(0.20, 0.06, aside) * smoothstep(0.030, 0.012, abs(over - 0.02)), 0.4 * smoothstep(0.13, 0.03, aside) * exp(-7.0 * over));
}
// the colour of something wet; soaks: 0 steel .. 1 cloth
vec3 wet_colour(vec3 colour, float wet, float soaks) {
    vec3 full = max(mix(vec3(luminance(colour)), colour, 1.45), 0.0);
    return mix(colour, full * 0.30, wet * soaks);
}
// what the film throws to the eye; free: 1 where the sun reaches it
vec3 film_gleam(vec3 pos, vec3 normal, float free, float sharp) {
    vec3 to_eye = normalize(seen_from() - pos), thrown = reflect(-to_eye, normal);
    float along = pow(1.0 - max(dot(normal, to_eye), 0.0), 5.0);
    float spot = pow(max(dot(normal, normalize(to_eye + to_light.xyz)), 0.0), sharp);
    return lit_rgb.rgb * (3.0 * spot * free * to_light.w) + 5.0 * lamp_gleam(pos, normal, sharp)
           + sky_colour(vec3(thrown.xy, abs(thrown.z))) * mix(0.06, 0.8, along);
}

// On her, the men and the villagers. Rain wets the shoulders first, then all of them; her neck stays dry under her
// hat. Where she waded she is wet up to the water line, and cloth sucks it up a hand higher.
// Darkens `colour`, returns the light on the water; free: 1 where the sun reaches it.
vec3 water_on(int stuff, inout vec3 colour, vec3 pos, vec3 normal, vec3 weave, float free) {
    bool is_hers = !is_folk(stuff) && !is_bandit(stuff), is_hard = is_smooth(stuff) || stuff == HAT || stuff == GUARD || stuff == SHEATH || stuff == BANDIT_IRON;
    if (!has(WATER_ON) || stuff == EYE || stuff == FACE) return vec3(0.0);
    vec2 rained = is_hers ? wetness.xy : wetness.zw;
    float fell = is_hard ? rained.y : rained.x, wet = clamp(fell * 1.7 - 0.7 * (0.5 - 0.5 * normal.z), 0.0, 1.0);
    if (is_hers && stuff != HAT) wet *= mix(smoothstep(1.55, 1.25, pos.z - her.z), 1.0, hat_leaves(pos, vec3(0.0, 0.0, 1.0)));
    if (is_hers) wet = max(wet, (is_hard ? swimmer.z * swimmer.z * swimmer.z : swimmer.z) * smoothstep(is_hard ? 0.05 : 0.22, -0.04, pos.z - swimmer.y));
    if (wet <= 0.0) return vec3(0.0);
    colour = wet_colour(colour, wet, is_skin(stuff) ? 0.15 : is_hard ? stuff == HAT ? 0.75 : 0.25 : is_robe(stuff) ? 0.75 : 1.0);
    float drops = running(vec2(weave.x * cols_of(weave, RUN_WIDE_M) * RUN_WIDE_M, weave.y), wet * wet) * smoothstep(0.97, 0.80, abs(normal.z));
    vec3 light = lit_rgb.rgb * mix(0.35, 0.60, lit_rgb.w) + 0.8 * lamp_light(pos, normal);
    return wet * film_gleam(pos, normal, free, is_hard ? 90.0 : 30.0) + drops * light;
}

// A letter of a house, a stone, a fence. soaks: wood and thatch, not stone and tile; own: a number of the letter, it
// stands a little askew by it, so that here and there one throws a lamp or the sky to the eye. Under eaves and between walls it stays dry: little sky, little rain.
vec3 water_on_thing(bool soaks, vec3 seen, vec3 pos, vec3 normal, float own) {
    float wet = soaks ? wetness.z : wetness.w;
    if (wet <= 0.0 || !has(WATER_ON)) return seen;
    wet *= smoothstep(0.30, 0.75, sky_open(pos + before_wall(normal))) * mix(0.7, 1.0, max(normal.z, 0.0));
    vec3 askew = normalize(normal + 0.6 * (vec3(own, fract(own * 61.0), fract(own * 177.0)) - 0.5));
    float glint = smoothstep(0.60, 1.0, own), slant = sqrt(max(1.0 - normal.z * normal.z, 0.0));
    vec2 across = slant > 0.05 ? vec2(-normal.y, normal.x) / slant : vec2(1.0, 0.0);
    float drops = slant > 0.2 ? running(vec2(dot(pos.xy + mod(origin.xy, 1024.0), across), -(pos.z + origin.z) / slant), wet) : 0.0;
    vec3 sky_light = sky_colour(vec3(normal.xy * 0.5, 0.7)), light = sky_light + 0.35 * lit_rgb.rgb + 0.8 * lamp_light(pos, normal);
    vec3 thrown = (0.10 + 1.8 * glint) * (film_gleam(pos, askew, 1.0, 50.0) + 0.6 * sky_light + 1.5 * lamps_mirrored(pos, 0.3) * max(normal.z, 0.2));
    return wet_colour(seen, wet, 0.85) + wet * thrown / (1.0 + 0.8 * luminance(thrown)) + drops * light;
}
