// Grass that stands: thin blades in tufts, each rooted in the ground and as long as the simulation says.
// Most of them are dim and a few are lit: the depth is in what one does not see. By height they go from
// nearly black roots to light tips, so that a tuft covers the feet of the one behind it. The wind moves
// the tips, the roots stay. Where she trod they lie the way she went and gleam.
#ifdef VERTEX
layout(location = 0) in vec2 aTile;
uniform float uWide; // half a blade, metres
out vec2 vAt;        // aside in halves of its breadth, along it 0 root .. 1 tip
flat out vec4 vKinks; // two places along it, and how far it is off the straight line there
flat out float vRise, vGlyph; // its height against its tuft's; below 0: a blade, -2: one that lies
flat out vec3 vColour;
flat out float vCut; // 1: it ends where a blade cut it
const float TILE_M = 2.0;
const uint TUFT = 26u; // blades in one
const uint NET = 7u;   // squares along a side of the tile
const float UP_TO_RAD = 0.95; // off upright: a storm lays it no flatter, or nothing would stand

// 0..1 in patches of a few metres
float patches(vec2 at, float per_m) {
    at *= per_m;
    return 0.5 + 0.25 * sin(at.x + 1.7 * sin(at.y * 0.63)) + 0.25 * sin(at.y * 1.27 + 1.4 * sin(at.x * 0.77));
}
vec2 way_of(float turn) { return vec2(cos(turn), sin(turn)); }
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vKinks = vec4(0.3, 0.7, 0.0, 0.0); vRise = 0.0; vGlyph = -1.0; vColour = vec3(0.0); vCut = 0.0;
    uint nth = uint(gl_VertexID / 6);
    uint seed = hash_at(ivec2(aTile), 1000u + nth), more = hash_u(seed), most = hash_u(more);
    uint clump = hash_at(ivec2(aTile), 900000u + nth / TUFT);
    float out_ = unit(seed), turn = unit(more) * 6.2831853;
    vec2 splay = way_of(turn) * sqrt(out_);
    // one tuft in each square of a net, anywhere in it: no bald spots that the land does not have
    uint square = nth / TUFT * 19u % (NET * NET);
    vec2 middle = (vec2(square % NET, square / NET) + vec2(unit(clump), unit(hash_u(clump)))) * TILE_M / float(NET);
    vec2 xy = aTile - origin.xy + middle + splay * 0.19, at = xy + origin.xy;

    vec4 tuft = tuft_at(xy, (vec2(unit(hash_u(seed ^ 0x31u)), unit(hash_u(seed ^ 0x32u))) - 0.5) * 0.3);
    if (unit(most) > tuft.r * 3.0 || tuft.g < 0.012 || pond_at(xy) < 1.02) return;

    // how high: the tuft by its place, the blade in one of four storeys, the outer ones lower
    float tall = max(tuft.g * 2.55, 0.09) * mix(0.55, 1.15, unit(hash_u(clump ^ 5u)));
    vRise = mix(1.0, 0.80, out_) * (0.55 + 0.15 * float(most >> 5 & 3u));
    float long_ = tall * vRise;
    // where none lie, b says how much was cut off: the blades end evenly there, those that reached so far
    float cut_off = tuft.a > 0.0 ? 0.0 : tuft.b;
    if (cut_off > 0.02) {
        float full = tall / max(1.0 - cut_off, 0.05), whole = full * vRise;
        long_ = min(whole, tuft.g * 2.55 * (0.92 + 0.16 * unit(hash_u(seed ^ 0x96u))));
        vCut = long_ < whole ? 1.0 : 0.0;
        vRise = long_ / full;
    }

    // which way: the wind of the simulation, the wave that runs through it, and its own
    vec2 near_uv = (xy - awake.xy) / awake.zw;
    bool is_near = all(greaterThan(near_uv, vec2(0.002))) && all(lessThan(near_uv, vec2(0.998)));
    vec2 blow = wind_at(xy);
    vec2 lean = is_near ? texture(uLean, near_uv).xy * LOOK_LEAN_MAX_RAD
                        : blow / max(length(blow), 0.01) * lean_of_wind(length(blow) * 0.62);
    float crest = wave_at(xy);
    float push = wave.z * clamp(0.85 + 0.9 * gust_at(xy), 0.25, 1.9); // as strong as the gust of the simulation there
    lean += gusts.xy * push * crest;
    lean += splay * 0.10 * wave.z * sin(screen.w * (4.0 + 3.0 * unit(more)) + 6.3 * unit(most)); // it never quite rests
    float bent = length(lean), beside_her = 1.0 - smoothstep(0.35, 0.80, length(xy - her.xy));
    float most_rad = mix(UP_TO_RAD, 0.70, beside_her * her.w);
    lean *= most_rad * tanh(bent / most_rad) / max(bent, 1e-4);
    lean += splay * 0.42 + 0.16 * (vec2(unit(hash_u(seed ^ 0x55u)), unit(hash_u(seed ^ 0x56u))) - 0.5);
    // trodden: taken from some way off, and not all of them flat, so that the trail frays at its edges,
    // the more the longer ago she went there
    float fresh = 1.0 - smoothstep(6.0, 10.0, length(xy - her.xy));
    vec4 trod = tuft_at(xy, (vec2(unit(hash_u(seed ^ 0x79u)), unit(hash_u(seed ^ 0x7au))) - 0.5) * mix(0.55, 0.36, fresh));
    fresh *= smoothstep(0.08, 0.20, trod.a); // and not once it has risen
    vec2 trail = way_of(trod.b * 6.2831853 * 255.0 / 256.0) * 0.45;
    // and it thins out, with shorter blades that point anywhere, where bare ground ends it
    float middle_ = smoothstep(0.0, 0.20, min(tuft_at(xy - trail, vec2(0.0)).r, tuft_at(xy + trail, vec2(0.0)).r));
    bool is_down = unit(hash_u(seed ^ 0x77u)) < trod.a * mix(1.3, 2.4, fresh);
    if (is_down && unit(hash_u(seed ^ 0x7cu)) > mix(0.50, 1.0, middle_)) return;
    if (is_down) long_ *= mix(0.45 + 0.35 * middle_, 1.0, unit(hash_u(seed ^ 0x7du)));
    if (is_down) lean = way_of(trod.b * 6.2831853 * 255.0 / 256.0 + mix(1.3, 0.60, middle_) * (unit(hash_u(seed ^ 0x78u)) - 0.5)) * mix(0.75, 1.42, sqrt(unit(hash_u(seed ^ 0x7bu))));
    float off = length(lean);
    vec3 reach = vec3(lean / max(off, 1e-4) * sin(off), cos(off)) * long_;
    vec3 root = vec3(xy, height_at(xy) - 0.01), top = root + reach;

    vec4 foot = to_screen * vec4(root, 1.0), tip = to_screen * vec4(top, 1.0);
    vec2 line = (tip.xy / tip.w - foot.xy / foot.w) * 0.5 * screen.xy;
    float px = max(length(line), 1e-3);
    vec2 up_ = line / px, side = vec2(up_.y, -up_.x);
    float thick = max(uWide * screen.z / foot.w, 0.70);
    // it leaves the ground upright and bends on the way: so far is the middle off the straight line
    vec4 over = to_screen * vec4(mix(root, top, 0.5) - vec3(reach.xy * 0.25, 0.0), 1.0);
    float bow = clamp(dot((over.xy / over.w - 0.5 * (tip.xy / tip.w + foot.xy / foot.w)) * 0.5 * screen.xy, side) / thick, -9.0, 9.0);
    // and not in a curve but in two kinks, each blade its own
    float first = 0.22 + 0.22 * unit(hash_u(seed ^ 0x91u)), second = 0.60 + 0.20 * unit(hash_u(seed ^ 0x92u));
    float own = 0.05 * px / thick;
    vKinks = vec4(first, second, bow * 4.0 * first * (1.0 - first) + own * (2.0 * unit(hash_u(seed ^ 0x93u)) - 1.0),
                  bow * 4.0 * second * (1.0 - second) + own * (2.0 * unit(hash_u(seed ^ 0x94u)) - 1.0));

    // flowers stand over it: few, in drifts some half a yard wide, a `*` or two and an `o`
    float kind = unit(hash_u(seed ^ 0x1234u)), group = unit(hash_at(ivec2(floor(at / 0.45)), 7u));
    bool is_flower = has(FLOWERS) && !is_down && kind < (group < 0.03 + 0.03 * patches(at + 31.0, 0.7) ? 0.030 : 0.0002);
    if (is_flower) {
        vGlyph = (more >> 9 & 7u) > 2u ? 10.0 : 79.0;
        vAt = vec2(corner.x * 0.5 + 0.5, 1.0 - corner.y);
        gl_Position = to_screen * vec4(root + reach / vRise, 1.0);
        gl_Position.xy += vec2(corner.x * 0.042, (corner.y - 0.5) * 0.140) * screen.z * 2.0 / screen.xy;
    } else {
        float room = max(abs(vKinks.z), abs(vKinks.w)) + 1.8;
        vAt = vec2(corner.x * room, corner.y);
        gl_Position = corner.y > 0.5 ? tip : foot;
        gl_Position.xy += side * vAt.x * thick * 2.0 / screen.xy * gl_Position.w;
    }

    // the colour is the patch's, a little the tuft's, not the blade's
    float hue = patches(at, 0.55) + 0.20 * (unit(hash_u(clump ^ 0xabcu)) - 0.5);
    vec3 colour = hue < 0.42 ? vec3(0.024, 0.165, 0.110) : hue < 0.70 ? vec3(0.030, 0.180, 0.085) : vec3(0.050, 0.215, 0.085);
    if (patches(at + 57.0, 0.83) + 0.12 * unit(clump ^ 0xabdu) > 1.03) colour = vec3(0.205, 0.225, 0.040);
    if (is_flower) colour = vec3(0.95, 1.05, 1.10) * mix(1.0, 0.30, lit_rgb.w);
    else colour *= 0.75 + 0.5 * unit(hash_u(clump ^ 9u));
    // few in the light, most in the shade of the others
    float luck = unit(hash_u(seed ^ 0x95u));
    float far_off = 1.0 - close_by(screen.z / foot.w); // there the black is harder and the green paler
    if (!is_flower) {
        colour = mix(colour, luminance(colour) * vec3(0.90, 1.02, 1.12), 0.32 * far_off);
        colour = mix(colour, colour.g * vec3(0.62, 1.02, 0.20), 0.62 * lit_rgb.w); // by day the green is fresher
        colour *= luck < 0.62 ? mix(mix(0.22, 0.12, far_off), 0.36, lit_rgb.w) : luck < 0.86 ? 0.80 : 2.50;
    }
    if (is_down) { // the moon runs along a blade that lies across its light, as along a hair
        vGlyph = -2.0;
        vec3 half_way = normalize(to_light.xyz + normalize(eye.xyz - root));
        float across_it = 1.0 - pow(dot(reach / long_, half_way), 2.0);
        float gleam = 1.6 * mix(0.4, 1.0, pow(max(across_it, 0.0), 6.0)) * (0.35 + 0.65 * to_light.w) * mix(1.0, 0.40, lit_rgb.w);
        colour = colour * mix(1.3, 0.90, lit_rgb.w) + vec3(0.10, 0.17, 0.17) * gleam * (luck < 0.50 ? 0.25 : luck < 0.85 ? 0.9 : 2.6);
    }
    vec3 light = stage_of(mix(root, top, 0.7), normalize(vec3(0.0, 0.0, 1.0) + to_light.xyz * lit_rgb.w)) * mix(0.30, 1.0, stand_shade(xy, long_ * 0.8));
    vColour = colour * (light * 1.2 + 0.13) * (1.0 + 0.75 * max(crest, 0.0) * min(push * 2.5, 1.0));
}
#else
in vec2 vAt;
flat in vec4 vKinks;
flat in float vRise, vGlyph;
flat in vec3 vColour;
flat in float vCut;
out vec4 outColour;
const float TONE[4] = float[](0.05, 0.26, 0.85, 1.95);
void main() {
    float letter = ink_at(max(vGlyph, 0.0), vAt);
    float up_ = clamp(vAt.y, 0.0, 1.0);
    float half_ = mix(1.20, 0.60, up_); // it narrows to the tip
    float aside = up_ < vKinks.x ? vKinks.z * up_ / vKinks.x
                : up_ < vKinks.y ? mix(vKinks.z, vKinks.w, (up_ - vKinks.x) / (vKinks.y - vKinks.x))
                                 : vKinks.w * (1.0 - up_) / (1.0 - vKinks.y);
    float off = abs(vAt.x - aside);
    float soft = max(fwidth(vAt.x), 0.05);
    half_ = max(half_, 0.75 * soft); // or it falls between the samples, and the line breaks into dashes
    float ink = vGlyph >= 0.0 ? letter : smoothstep(half_ + soft * 0.5, half_ - soft * 0.5, off);
    if (ink < 0.1) discard;
    float tone = vGlyph >= 0.0 ? 1.0 : vGlyph < -1.5 ? 0.55 + 0.75 * up_ : TONE[int(min(up_ * vRise * 4.0, 3.0))];
    bool is_cut_end = vCut > 0.5 && up_ > 0.72; // light, and no longer green
    outColour = vec4((is_cut_end ? min(luminance(vColour) * 6.0 + 0.10, 0.9) * vec3(1.0, 0.95, 0.62) : vColour * tone), ink);
}
#endif
