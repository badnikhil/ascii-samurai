// What the look of all water takes from the field of waves that rings.glsl steps; after common.glsl.
uniform sampler2D uWaves; // x: how high the water stands, metres; y: how much that changes in a step; z: -1 on land
bool has_waves(vec2 xy) {
    vec2 off = abs(xy - moon.zw);
    return on_rings.z > 0.0 && max(off.x, off.y) < 0.48 * RINGS_M;
}
float wave_high(vec2 xy) { return textureLod(uWaves, xy / RINGS_M + on_rings.xy, 0.0).r; }
// how fast the water rises there, to the east and north
vec2 wave_slope(vec2 xy) {
    if (!has_waves(xy)) return vec2(0.0);
    const vec2 ONE = vec2(RINGS_TEXEL_M, 0.0);
    return vec2(wave_high(xy + ONE) - wave_high(xy - ONE), wave_high(xy + ONE.yx) - wave_high(xy - ONE.yx)) / (2.0 * RINGS_TEXEL_M);
}
// 0..1: a wave turns its side to whoever looks and shows the light sky
float wave_front(vec2 xy) { return smoothstep(0.02, 0.12, dot(wave_slope(xy), normalize(fwd.xy))); }
// How far the surface moves the picture of what lies `deep` under it. By eye somewhat more than water does.
vec2 bent_by_waves(vec2 xy, float deep) { return -0.40 * min(deep, 0.6) * wave_slope(xy); }
// The light of the sun on the bed: each crest is a lens that draws it together. 1: as without waves. The bed is a sheet
// whose points the lens moves; where the sheet is folded together the same light falls on less of it.
const float LENS = 4.0; // by eye: true water, 0.25, needs waves far steeper than the field's
float caustics(vec2 xy, float deep) {
    if (!has_waves(xy)) return 1.0;
    const vec2 ONE = vec2(1.5 * RINGS_TEXEL_M, 0.0);
    float here = wave_high(xy), power = LENS * min(deep + 0.12, 0.5) / (ONE.x * ONE.x);
    float east = wave_high(xy + ONE), west = wave_high(xy - ONE), north = wave_high(xy + ONE.yx), south = wave_high(xy - ONE.yx);
    float cross_ = 0.25 * (wave_high(xy + ONE.xx) + wave_high(xy - ONE.xx) - wave_high(xy + vec2(ONE.x, -ONE.x)) - wave_high(xy + vec2(-ONE.x, ONE.x)));
    vec2 stretch = 1.0 + power * vec2(east + west - 2.0 * here, north + south - 2.0 * here);
    return clamp(1.0 / max(abs(stretch.x * stretch.y - power * power * cross_ * cross_), 0.1), 0.6, 3.2);
}
// the same for whoever is seen in the light of the day: none under a cloud or at night
float nets(vec2 xy, float deep) {
    float share = to_light.w * direct.w;
    return share > 0.0 ? mix(1.0, caustics(xy, deep), share) : 1.0;
}
// what is left of the light of something in fresh water, by how far it is under the surface
float under_water(vec3 pos) {
    float over_m = pond.z > 0.0 ? (pond_at(pos.xy) < 1.0 ? water_z() - pos.z : 0.0) : water_at(pos.xy).x + height_at(pos.xy) - pos.z;
    return over_m > 0.0 && (pond.z > 0.0 || counts.w == 0) ? 0.45 * exp(-3.0 * over_m) : 1.0;
}
