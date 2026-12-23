// Grass that stands: blades in tufts, each rooted in the ground and as long as the simulation says, each a
// few characters that stand one on the other. Which ones, the way the blade goes there decides: | upright,
// / and \ on the slant, ~ and = lying; so the wind changes the letters and not only their places.
// Most of them are dim and a few are lit: the depth is in what one does not see. By height they go from
// nearly black roots to light tips, so that a tuft covers the feet of the one behind it. The wind moves
// the tips, the roots stay. Where she trod they lie the way she went and gleam.
#ifdef VERTEX
layout(location = 0) in vec2 aTile;
uniform float uBigger; // than letters usually are
uniform int uUpright;  // the blades after so many are there only where they lie: a trail is dense
out vec2 vAt;          // aside in pixels, along it 0 root .. 1 tip
flat out vec4 vKinks;  // two places along it, and how far it is off the straight line there, pixels
flat out vec4 vLine;   // the way it goes on the screen, its length in pixels, how many letters it has
flat out float vRise, vGlyph; // its height against its tuft's; below 0: a blade, -2: one that lies
flat out vec3 vColour;
flat out uint vSeed;
const float TILE_M = 2.0;
const uint TUFTS = 46u; // on a tile; fewer blades make all of them thinner, and none is lost
const uint NET = 7u;    // squares along a side of the tile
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
    vAt = vec2(0.0); vKinks = vec4(0.3, 0.7, 0.0, 0.0); vLine = vec4(0.0, 1.0, 1.0, 1.0); vSeed = 0u; vRise = 0.0; vGlyph = -1.0; vColour = vec3(0.0);
    uint nth = uint(gl_VertexID / 6);
    uint seed = hash_at(ivec2(aTile), 1000u + nth), more = hash_u(seed), most = hash_u(more);
    uint clump = hash_at(ivec2(aTile), 900000u + nth % TUFTS);
    float out_ = unit(seed), turn = unit(more) * 6.2831853;
    vec2 splay = way_of(turn) * sqrt(out_);
    // one tuft in each square of a net, anywhere in it: no bald spots that the land does not have
    uint square = nth % TUFTS * 19u % (NET * NET);
    vec2 middle = (vec2(square % NET, square / NET) + vec2(unit(clump), unit(hash_u(clump)))) * TILE_M / float(NET);
    vec2 xy = aTile - origin.xy + middle + splay * 0.15, at = xy + origin.xy;

    vec4 tuft = tuft_at(xy, (vec2(unit(hash_u(seed ^ 0x31u)), unit(hash_u(seed ^ 0x32u))) - 0.5) * 0.3);
    if (int(nth) >= uUpright && tuft_at(xy, vec2(0.0)).a < 0.02) return;
    if (unit(most) > tuft.r * 3.0 || tuft.g < 0.012 || pond_at(xy) < 1.02) return;

    // how high: the tuft by its place, the blade in one of four storeys, the outer ones lower
    float tall = max(tuft.g * 2.55, 0.09) * mix(0.55, 1.15, unit(hash_u(clump ^ 5u)));
    vRise = mix(1.0, 0.80, out_) * (0.55 + 0.15 * float(most >> 5 & 3u));
    float long_ = tall * vRise;

    // which way: the wind of the simulation, the wave that runs through it, and its own
    vec2 near_uv = (xy - awake.xy) / awake.zw;
    bool is_near = all(greaterThan(near_uv, vec2(0.002))) && all(lessThan(near_uv, vec2(0.998)));
    vec2 blow = wind_at(xy);
    vec2 lean = is_near ? texture(uLean, near_uv).xy * 2.0 // LOOK_LEAN_MAX_RAD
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
    if (int(nth) >= uUpright && !is_down) return;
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
    // Letters grow more slowly than the picture does, so close by there are more of them. Their number
    // hangs on the blade and the distance, not on how it leans: in the wind it stays the same.
    float per_m = screen.z / foot.w, letter_px = clamp(13.0 * pow(per_m / 140.0, 0.67), 9.0, 34.0) * uBigger;
    float letters = max((is_down ? px * 1.6 : long_ * per_m * 0.72) / letter_px, 1.0);
    float seen_px = max(px, 0.8 * letter_px); // one letter at least
    tip.xy += up_ * (seen_px - px) * 2.0 / screen.xy * tip.w;
    px = seen_px;
    vLine = vec4(up_, px, letters);
    vSeed = most;
    // it leaves the ground upright and bends on the way: so far is the middle off the straight line
    vec4 over = to_screen * vec4(mix(root, top, 0.5) - vec3(reach.xy * 0.25, 0.0), 1.0);
    float bow = clamp(dot((over.xy / over.w - 0.5 * (tip.xy / tip.w + foot.xy / foot.w)) * 0.5 * screen.xy, side), -9.0, 9.0);
    // and not in a curve but in two kinks, each blade its own
    float first = 0.22 + 0.22 * unit(hash_u(seed ^ 0x91u)), second = 0.60 + 0.20 * unit(hash_u(seed ^ 0x92u));
    float own = 0.05 * px;
    vKinks = vec4(first, second, bow * 4.0 * first * (1.0 - first) + own * (2.0 * unit(hash_u(seed ^ 0x93u)) - 1.0),
                  bow * 4.0 * second * (1.0 - second) + own * (2.0 * unit(hash_u(seed ^ 0x94u)) - 1.0));

    // flowers stand over it: few, in drifts some half a yard wide, a `*` or two and an `o`
    float kind = unit(hash_u(seed ^ 0x1234u)), group = unit(hash_at(ivec2(floor(at / 0.45)), 7u));
    bool is_flower = has(FLOWERS) && !is_down && kind < (group < 0.03 + 0.03 * patches(at + 31.0, 0.7) ? 0.055 : 0.0004);
    if (is_flower) {
        vGlyph = (more >> 9 & 7u) > 2u ? 10.0 : 79.0;
        vAt = vec2(corner.x * 0.5 + 0.5, 1.0 - corner.y);
        gl_Position = to_screen * vec4(root + reach / vRise, 1.0);
        gl_Position.xy += vec2(corner.x * 0.042, (corner.y - 0.5) * 0.140) * screen.z * 2.0 / screen.xy;
    } else {
        float tall_px = px / letters * max(abs(up_.y), 2.0 * abs(up_.x));
        float room = max(abs(vKinks.z), abs(vKinks.w)) + 0.30 * tall_px + 1.0;
        vAt = vec2(corner.x * room, corner.y);
        gl_Position = corner.y > 0.5 ? tip : foot;
        gl_Position.xy += side * vAt.x * 2.0 / screen.xy * gl_Position.w;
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
        colour *= luck < 0.45 ? mix(mix(0.30, 0.20, far_off), 0.40, lit_rgb.w) : luck < 0.80 ? 0.95 : 2.30;
    }
    if (is_down) { // the moon runs along a blade that lies across its light, as along a hair
        vGlyph = -2.0;
        vec3 half_way = normalize(to_light.xyz + normalize(eye.xyz - root));
        float across_it = 1.0 - pow(dot(reach / long_, half_way), 2.0);
        float gleam = 1.6 * mix(0.4, 1.0, pow(max(across_it, 0.0), 6.0)) * (0.35 + 0.65 * to_light.w) * mix(1.0, 0.40, lit_rgb.w);
        colour = colour * mix(1.3, 0.90, lit_rgb.w) + vec3(0.10, 0.17, 0.17) * 1.3 * gleam * (luck < 0.50 ? 0.35 : luck < 0.85 ? 0.9 : 2.6);
    }
    vec3 light = stage_of(mix(root, top, 0.7), normalize(vec3(0.0, 0.0, 1.0) + to_light.xyz * lit_rgb.w)) * mix(0.30, 1.0, stand_shade(xy, long_ * 0.8));
    vColour = colour * (light * 1.2 + 0.13) * (is_flower ? 1.0 : mix(1.25, 2.10, far_off) * mix(1.0, 0.68, lit_rgb.w)) * (1.0 + 0.75 * max(crest, 0.0) * min(push * 2.5, 1.0));
}
#else
in vec2 vAt;
flat in vec4 vKinks, vLine;
flat in float vRise, vGlyph;
flat in vec3 vColour;
flat in uint vSeed;
out vec4 outColour;
const float TONE[4] = float[](0.09, 0.42, 1.10, 2.10);
const vec3 BLACK = vec3(0.0009, 0.0010, 0.0018); // as in land.glsl
//                         l   i  !  (  )   l   ;  1
const int SIGNS[8] = int[](76, 73, 1, 8, 9, 76, 27, 17);
//                        Y   v   i   !   l   Y   v   ;
const int TIPS[8] = int[](57, 86, 73, 1, 76, 57, 86, 27);
//                          ~   =   ~   =   ~   =   ~   -
const int LYING[8] = int[](94, 29, 94, 29, 94, 29, 94, 13);
const float SLANT_RAD = 0.43; // of a / in the font
const float TURN_RAD = 0.21;  // no letter is turned further than this, or it is no letter any more

float aside_at(float up_) {
    return up_ < vKinks.x ? vKinks.z * up_ / vKinks.x
         : up_ < vKinks.y ? mix(vKinks.z, vKinks.w, (up_ - vKinks.x) / (vKinks.y - vKinks.x))
                          : vKinks.w * (1.0 - up_) / (1.0 - vKinks.y);
}
// kind: 0 upright, 1 on the slant, 2 lying
// Half of them strokes, half signs that nobody takes for a line; most signs stand near the tip.
float letter_of(int kind, float turn, uint seed, float up_, bool is_tip, float bend) {
    int which = int(seed >> 8 & 7u);
    if (kind == 2) return vGlyph < -1.5 ? float(LYING[which]) : (seed & 256u) == 0u ? 94.0 : 13.0; // ~ -
    if (unit(seed) < (is_tip ? 0.75 : mix(0.20, 0.55, up_))) {
        float sign_ = float(is_tip ? TIPS[which] : SIGNS[which]);
        return sign_ == 8.0 || sign_ == 9.0 ? (bend < 0.0 ? 8.0 : 9.0) : sign_; // ( )
    }
    return kind == 0 ? 92.0 : turn > 0.0 ? 15.0 : 60.0; // a bar or one of the slashes
}
void main() {
    if (vGlyph >= 0.0) { // a flower
        float flower = ink_at(vGlyph, vAt);
        if (flower < 0.1) discard;
        outColour = vec4(vColour, flower);
        return;
    }
    vec2 up_ = vLine.xy, side = vec2(up_.y, -up_.x);
    float letters = vLine.w, nth = min(floor(clamp(vAt.y, 0.0, 0.9999) * letters), ceil(letters) - 1.0);
    float part = min(letters - nth, 1.0); // the last one is as large as there is room for it
    float from = nth / letters, to = (nth + part) / letters, middle = 0.5 * (from + to);
    float a = aside_at(from), b = aside_at(to), long_px = (to - from) * vLine.z;
    vec2 way = normalize(up_ * long_px + side * (b - a));
    float turn = atan(way.x, way.y), lean = abs(turn);
    if (lean > 1.5708) { lean = 3.1416 - lean; turn = -sign(turn) * lean; } // one that points to the eye
    // the way it bulges here
    float bend = 2.0 * aside_at(middle) - aside_at(max(middle - 1.0 / letters, 0.0)) - aside_at(min(middle + 1.0 / letters, 1.0));
    uint seed = hash_u(vSeed ^ uint(nth) * 0x9e3779b9u);
    // between two letters both are half there: the wind goes back and forth over the border, the sign does not jump
    float own = 0.10 * (unit(seed) - 0.5);
    bool is_low = lean < 0.60;
    float border = (is_low ? 0.20 : 1.15) + own, change = smoothstep(border - 0.035, border + 0.035, lean);
    int kind = is_low ? 0 : 1;
    bool is_tip = nth + 1.5 > letters;
    float one = letter_of(kind, turn, seed, middle, is_tip, bend), two = letter_of(kind + 1, turn, seed, middle, is_tip, bend);
    float main_kind = float(kind) + step(0.5, change);
    float straight = main_kind < 0.5 ? 0.0 : main_kind < 1.5 ? SLANT_RAD : 1.5708;
    float by = clamp(lean - straight, -TURN_RAD, TURN_RAD) * sign(turn);
    // as large as fits between its neighbours on this slant
    float tall_px = long_px * max(abs(way.y), 2.0 * abs(way.x));
    vec2 off = up_ * (vAt.y - middle) * vLine.z + side * (vAt.x - aside_at(middle));
    off = vec2(cos(by) * off.x - sin(by) * off.y, sin(by) * off.x + cos(by) * off.y) / tall_px;
    vec2 at = vec2(0.5 + off.x * 1.52, 0.52 - off.y * 0.76);
    // they nearly touch along the blade, so that the eye joins them: a pixel of black is left
    float along = abs(vAt.y - middle) * vLine.z, is_in = smoothstep(0.5 * long_px, 0.5 * long_px - 1.0, along) * step(max(abs(at.x - 0.5), abs(at.y - 0.5)), 0.5), lod = log2(36.5 / tall_px);
    float ink = mix(textureLod(uGlyphs, vec3(at, one), lod - 0.4).r, textureLod(uGlyphs, vec3(at, two), lod - 0.4).r, change);
    ink = smoothstep(0.10, 0.50, ink) * is_in;
    // a dark edge: a letter stands before those behind it, not among them
    float near_ink = change < 0.5 ? textureLod(uGlyphs, vec3(at, one), lod + 1.3).r : textureLod(uGlyphs, vec3(at, two), lod + 1.3).r;
    float cover = max(ink, smoothstep(0.03, 0.16, near_ink) * is_in);
    if (cover < 0.1) discard;
    float up_mid = clamp(middle, 0.0, 1.0);
    float tone = vGlyph < -1.5 ? 0.55 + 0.75 * up_mid : TONE[int(min(up_mid * vRise * 4.0, 3.0))];
    vec3 seen = vColour * tone;
    seen *= min(1.0, 0.85 / max(luminance(seen), 1e-3)); // no single letter glows
    outColour = vec4(seen * ink / cover + BLACK, cover);
}
#endif
