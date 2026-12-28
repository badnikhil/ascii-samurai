// The ground of the village, by what stands there and where its people walk (look_yards.h); for wild_land.glsl, after
// common.glsl. Everything on it is signs: dust and grit, strokes of a broom, straw, blades that creep in.
// x: ink, y: a number of the sign; at: metres, x along the way they lie; cell_m: how wide the cell of one is
vec2 strewn(vec2 at, float px_m, float cell_m, int layer) {
    float texel = px_m / cell_m * float(STREWN_TEXELS / STREWN_CELLS);
    vec2 found = textureLod(uStrewn, vec3(at / (cell_m * vec2(1.0, STREWN_TALL) * float(STREWN_CELLS)), float(layer)), max(log2(texel), 0.0)).rg;
    float sharp = clamp(texel * 0.22, 0.08, 0.5);
    return vec2(smoothstep(0.42 - sharp, 0.42 + sharp, found.x), found.y);
}
uniform sampler2D uYards;
struct Yard { float walked, creeps, damp, swept, straw, cart_m; bool is_there; };
const Yard NO_YARD = Yard(0.0, 0.0, 0.0, 0.0, 0.0, 9.0, false);
Yard yard_at(vec2 xy) {
    vec2 uv = (xy - yards.xy) * yards.z;
    if (yards.z <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return NO_YARD;
    vec4 here = textureLod(uYards, uv, 0.0);
    vec2 up = here.rb * 2.0 - 1.0;
    return Yard(max(up.x, 0.0), max(-up.x, 0.0), here.g, max(up.y, 0.0), max(-up.y, 0.0), here.a * LOOK_YARDS_CART_M, true);
}
// nothing people make has a ruled border: the place is asked a little aside, so its edges fray
Yard yard_frayed(vec2 xy, vec2 place) {
    vec2 aside = grain(place, 5.7).rg - 0.5; // PERF: one look for both
    Yard yard = yard_at(xy + 0.9 * aside);
    if (yard.cart_m < 1.6) yard.cart_m = yard_at(xy + 0.10 * aside).cart_m; // but wheels run straight
    return yard;
}
// how dirty feet have made the snow: along the ways, in patches, with a frayed edge
float snow_trodden(vec2 xy, vec2 place, float deep) {
    float walked = yard_at(xy).walked;
    if (walked < 0.20) return 0.0; // PERF: one look at the map is all that most of the snow pays
    return smoothstep(0.35, 0.70, walked * (0.55 + 0.9 * rough_at(place + 8.0, 1.7))) * smoothstep(0.45, 0.20, deep);
}
// the grass of a meadow, by the hour as there
vec3 ground_green() { return mix(vec3(0.042, 0.125, 0.105), vec3(0.075, 0.165, 0.034), lit_rgb.w); }
// ground: its colour in the light there, without signs; signs: those of bare earth
vec3 yard_ground(Yard yard, vec3 ground, float signs, vec2 place, float px_m, vec3 light) {
    float calm = max(yard.walked, yard.swept), coarse = coarse_at(px_m);
    // PERF: the signs come from the pictures of strewn.glsl, one look each: laid out here, sign by sign, they took 0.5 ms
    // feet and brooms make it light and smooth, with a little grit; where nobody walks it is darker and rough
    // Two lots, as on all land: a close dim one, or the path is paint; on it a few clear ones: many are a spotted cloth.
    vec2 dust = strewn(vec2(0.86 * place.x - 0.51 * place.y, 0.51 * place.x + 0.86 * place.y), px_m, 0.060 * coarse, 2); // % : * ;
    vec2 grit = strewn(place * 1.03, px_m, 0.050 * coarse, 17); // , . ~ :
    signs = mix(signs * 0.92, mix(0.44 + (0.10 + 0.72 * dust.y) * dust.x, 1.00 + 0.45 * grit.y, grit.x), 0.92 * smoothstep(0.15, 0.60, calm));
    ground *= mix(0.70, 1.62, smoothstep(0.10, 0.75, yard.walked)) * mix(1.0, 1.12, yard.swept) * signs;
    if (yard.swept > 0.05) { // the strokes lie in fans, each round the feet of who swept there
        vec2 fan = floor(place / 2.3);
        float turn = 0.9 * (unit(hash_at(ivec2(fan), 141u)) - 0.5) + (mod(fan.x + fan.y, 2.0) < 0.5 ? 0.6 : 2.2);
        vec2 way = vec2(cos(turn), sin(turn)), from = place - (fan + 0.5) * 2.3 + 2.4 * way;
        vec2 stroke = strewn(vec2(2.4 * atan(dot(from, vec2(-way.y, way.x)), dot(from, way)), length(from)) + 3.7 * fan, px_m, 0.105 * coarse, 5); // ~ - _
        ground *= 1.0 + (1.25 * stroke.x * (0.3 + stroke.y) - 0.28) * smoothstep(0.10, 0.60, yard.swept);
    }
    // the wheels of the cart, a pace apart, worn in here and there, with a rim that they have pushed up
    float off = abs(yard.cart_m - 0.60), worn = smoothstep(0.30, 0.52, rough_at(place + 21.0, 13.0)) * 0.6 + 0.4;
    if (off < 0.30) ground *= 1.0 - worn * (0.62 * smoothstep(0.13, 0.05, off) - 0.20 * smoothstep(0.07, 0.02, abs(off - 0.17)));
    ground = mix(ground, ground * vec3(0.34, 0.37, 0.44), yard.damp); // wet earth is dark and has no warmth
    if (yard.creeps > 0.04) {
        vec2 blade = strewn(place.yx, px_m, 0.060 * coarse, 13); // / backslash ( -
        blade.x *= step(blade.y, 0.25 + 0.75 * yard.creeps);
        ground = mix(mix(ground, ground * vec3(0.55, 0.72, 0.45), yard.creeps), ground_green() * light * (0.6 + 1.1 * blade.y), blade.x);
    }
    if (yard.straw > 0.04) {
        vec2 stalk = strewn(place + 3.0, px_m, 0.058 * coarse, 13); // / backslash ( -
        stalk.x *= step(stalk.y, 0.15 + 0.75 * yard.straw);
        ground = mix(ground, vec3(0.36, 0.265, 0.105) * light * (0.55 + 0.7 * stalk.y), stalk.x);
    }
    return ground;
}
