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
// ground: its colour in the light there, without signs; sign_: that of bare earth in this cell; green: grass in the light there
vec3 yard_ground(Yard yard, vec3 ground, LandCell cell, float sign_, vec2 place, vec3 green) {
    // feet and brooms make it light and smooth; where nobody walks it is darker. The edge is short: a way is seen at a glance
    ground *= mix(0.62, 2.10, smoothstep(0.22, 0.50, yard.walked)) * mix(1.0, 1.12, yard.swept);
    if (chance(cell.own, 16u) < smoothstep(0.10, 0.60, yard.swept)) { // the strokes lie in fans, each round the feet of who swept there
        vec2 fan = floor(place / 2.3);
        float turn = 0.9 * (unit(hash_at(ivec2(fan), 141u)) - 0.5) + (mod(fan.x + fan.y, 2.0) < 0.5 ? 0.6 : 2.2);
        vec2 way = vec2(cos(turn), sin(turn)), from = place - (fan + 0.5) * 2.3 + 2.4 * way;
        vec2 ahead = normalize(fwd.xy), stroke = normalize(vec2(-from.y, from.x));
        float lean = dot(stroke, ahead) * sign(dot(stroke, vec2(ahead.y, -ahead.x))); // -1 upright to the left .. 0 across .. 1 upright to the right
        sign_ = abs(lean) < 0.25 + 0.20 * chance(cell.own, 24u) ? 13.0 : lean > 0.0 ? 15.0 : 60.0; // - / backslash
    }
    // the wheels of the cart, a pace apart, worn in here and there, with a rim that they have pushed up
    float off = abs(yard.cart_m - 0.60), worn = smoothstep(0.30, 0.52, rough_at(place + 21.0, 13.0)) * 0.6 + 0.4;
    if (off < 0.30) ground *= 1.0 - worn * (0.62 * smoothstep(0.13, 0.05, off) - 0.20 * smoothstep(0.07, 0.02, abs(off - 0.17)));
    ground = mix(ground, ground * vec3(0.34, 0.37, 0.44), yard.damp); // wet earth is dark and has no warmth
    if (yard.creeps > 0.04) {
        ground *= mix(vec3(1.0), vec3(0.55, 0.72, 0.45), yard.creeps);
        if (chance(hash_u(cell.own), 0u) < 0.60 * yard.creeps) {
            sign_ = one_of(FOUR(15, 60, 8, 92), cell.own); // / backslash ( |
            ground = mix(ground, green, 0.7);
        }
    }
    if (yard.straw > 0.04) {
        if (chance(hash_u(cell.own), 8u) < 0.15 + 0.60 * yard.straw) {
            sign_ = one_of(FOUR(15, 60, 13, 29), cell.own); // / backslash - =
            ground = luminance(ground) * vec3(2.0, 1.45, 0.60);
        }
    }
    return land_shown(ground, cell, land_ink(cell, sign_) * quiet_near_her(place - mod(origin.xy, 1024.0), cell) * mix(1.0, 0.75, smoothstep(0.22, 0.50, yard.walked)));
}
