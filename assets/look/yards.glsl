// The ground of the village, by what stands there and where its people walk (look_yards.h); for wild_land.glsl, after
// common.glsl. Everything on it is signs: dust and grit, strokes of a broom, straw, blades that creep in.
uniform sampler2D uYards;
struct Yard { float walked, creeps, damp, swept, straw, cart_m; bool is_there; };
Yard yard_at(vec2 xy) {
    vec2 uv = (xy - yards.xy) * yards.z;
    if (yards.z <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return Yard(0.0, 0.0, 0.0, 0.0, 0.0, 9.0, false);
    vec4 here = textureLod(uYards, uv, 0.0);
    vec2 up = here.rb * 2.0 - 1.0;
    return Yard(max(up.x, 0.0), max(-up.x, 0.0), here.g, max(up.y, 0.0), max(-up.y, 0.0), here.a * LOOK_YARDS_CART_M, true);
}
// nothing people make has a ruled border: the place is asked a little aside, so its edges fray
Yard yard_frayed(vec2 xy, vec2 place) {
    vec2 aside = vec2(rough_at(place, 6.3), rough_at(place + 11.0, 5.1)) - 0.5 + 0.4 * (vec2(rough_at(place + 5.0, 1.7), rough_at(place + 3.0, 1.9)) - 0.5);
    Yard yard = yard_at(xy + 0.9 * aside);
    if (yard.cart_m < 1.6) yard.cart_m = yard_at(xy + 0.10 * aside).cart_m; // but wheels run straight
    return yard;
}
// the grass of a meadow, by the hour as there
vec3 ground_green() { return mix(vec3(0.042, 0.125, 0.105), vec3(0.075, 0.165, 0.034), lit_rgb.w); }
// ground: its colour in the light there, without signs; signs: those of bare earth
vec3 yard_ground(Yard yard, vec3 ground, float signs, vec2 place, float px_m, vec3 light) {
    float calm = max(yard.walked, yard.swept), coarse = coarse_at(px_m);
    // feet and brooms make it light and smooth, with a little grit; where nobody walks it is darker and rough
    vec2 grit = signs_on(place, px_m, vec2(0.058, 0.066) * coarse, vec2(0.9, -0.4), 6.28, 0.62, 71u, FOUR(14, 26, 94, 27)); // . : ~ ;
    signs = mix(signs * 0.92, 0.52 + (0.18 + 0.52 * grit.y) * grit.x, 0.92 * smoothstep(0.15, 0.60, calm));
    ground *= mix(0.70, 1.62, smoothstep(0.10, 0.75, yard.walked)) * mix(1.0, 1.12, yard.swept) * signs;
    if (yard.swept > 0.05) { // the strokes lie in fans
        float turn = 3.0 * rough_at(place, 9.7);
        vec2 stroke = signs_on(place, px_m, vec2(0.125, 0.048) * coarse, vec2(cos(turn), sin(turn)), 0.35, 0.62, 72u, FOUR(13, 94, 13, 29)); // - ~ - =
        ground *= 1.0 + 0.75 * stroke.x * (stroke.y - 0.25) * smoothstep(0.10, 0.60, yard.swept);
    }
    // the wheels of the cart, a pace apart, worn in here and there, with a rim that they have pushed up
    float off = abs(yard.cart_m - 0.60), worn = smoothstep(0.30, 0.52, rough_at(place + 21.0, 13.0)) * 0.6 + 0.4;
    if (off < 0.30) ground *= 1.0 - worn * (0.62 * smoothstep(0.13, 0.05, off) - 0.20 * smoothstep(0.07, 0.02, abs(off - 0.17)));
    ground = mix(ground, ground * vec3(0.34, 0.37, 0.44), yard.damp); // wet earth is dark and has no warmth
    if (yard.creeps > 0.04) {
        vec2 blade = signs_on(place, px_m, vec2(0.050, 0.082) * coarse, vec2(1.0, 0.0), 0.9, 0.95 * yard.creeps, 73u, FOUR(7, 2, 86, 92)); // ' " v |
        ground = mix(mix(ground, ground * vec3(0.55, 0.72, 0.45), yard.creeps), ground_green() * light * (0.6 + 1.1 * blade.y), blade.x);
    }
    if (yard.straw > 0.04) {
        vec2 stalk = signs_on(place + 3.0, px_m, vec2(0.120, 0.040) * coarse, vec2(0.86, 0.50), 6.28, 0.55 * yard.straw, 74u, FOUR(13, 15, 94, 60)); // - / ~ backslash
        ground = mix(ground, vec3(0.36, 0.265, 0.105) * light * (0.55 + 0.7 * stalk.y), stalk.x);
    }
    return ground;
}
