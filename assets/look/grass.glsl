// Grass that stands: blades in tufts, each rooted in the ground and as long as the simulation says, each a
// few characters set end to end along its bend and turned with it, so that the eye reads one line. The way
// the blade goes there decides which ones: | upright, / and \ on the slant, ( and ) where it bends, ~ and -
// where it lies.
// A blade tapers and goes from a nearly black root to a light tip, so that a tuft covers the feet of the one
// behind it. A third of the tufts arch out of one foot, and in drifts these carry seed heads of small signs.
// Between them low_grass (meadow.glsl) covers the ground. The wind moves the tips, the roots stay. Where she
// trod they lie the way she went and gleam.
// from the line of a blade to the edge of its ink, in lengths of a sign
float ink_reach(float near) { return mix(0.17, 0.24, near); }
// no ink is farther than this beside the bend of a blade, in lengths of a sign; and a pixel more
float ink_beside(bool lies, float near) { return lies ? 0.18 : mix(0.07, 0.16, near); }
const float PLUME_FROM = 0.62, PLUME_WIDE = 0.055; // from there up it is seed head; half its breadth; in lengths of the blade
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
flat out vec3 vRamps;  // how fast that grows on the three ways between them
flat out vec2 vCurve;  // and the same as one smooth curve
flat out float vFirst; // how much of a sign its last one is, at the tip
flat out vec3 vTips; // its colour at the very tip
flat out float vPlume; // rows of signs in its seed head, 0: it has none
flat out float vNear; // 0: signs that the eye joins to a line, 1: signs that it reads
const float TILE_M = 2.0;
const uint TUFTS = 49u; // on a tile; fewer blades make all of them thinner, and none is lost
const float FAR_READ_M = 16.0, READ_M = 8.0; // from the eye: on this way the signs come out one by one
const float MOON_ON_TIPS = 13.0; // by night the light is on the tips and the ground stays black
// Seen flat and far one sees nothing but tips, and the field was a pale blue band: there they shine less, and at the end
// of what is drawn the grass sinks into the dark land behind it.
const float TIPS_MERGE_M = 12.0;
const float LOW_BY_HORSE_M = 0.09; // so high the hooves are
const uint NET = 7u;    // squares along a side of the tile
const float UP_TO_RAD = 0.95; // off upright: a storm lays it no flatter, or nothing would stand

bool is_wavy(uint seed) { return (seed & 1024u) != 0u; } // half of those that lie are ~ - = and half long strokes
vec2 way_of(float turn) { return vec2(cos(turn), sin(turn)); }
void main() {
    const vec2 CORNER[4] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 4];
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vKinks = vec4(0.3, 0.7, 0.0, 0.0); vLine = vec4(0.0, 1.0, 1.0, 1.0); vSeed = 0u; vNear = 0.0; vRamps = vec3(0.0); vCurve = vec2(0.0); vTips = vec3(0.0); vPlume = 0.0; vFirst = 1.0; vRise = 0.0; vGlyph = -1.0; vColour = vec3(0.0);
    uint nth = uint(gl_VertexID / 4);
    uint seed = hash_at(ivec2(aTile), 1000u + nth), more = hash_u(seed), most = hash_u(more);
    uint clump = hash_at(ivec2(aTile), 900000u + nth % TUFTS);
    float arching = step(unit(hash_u(clump ^ 0x21u)), ARCHING);
    float out_ = unit(seed), turn = unit(more) * 6.2831853;
    vec2 splay = way_of(turn) * sqrt(out_);
    // one tuft in each square of a net, anywhere in it: no bald spots that the land does not have
    uint square = nth % TUFTS * 19u % (NET * NET);
    vec2 middle = (vec2(square % NET, square / NET) + vec2(unit(clump), unit(hash_u(clump)))) * TILE_M / float(NET);
    vec2 xy = aTile - origin.xy + middle + splay * mix(0.27, 0.17, arching), at = xy + origin.xy;

    // out of the picture, however long it is and wherever the wind lays it
    vec4 there = to_screen * vec4(xy, height_at(xy), 1.0);
    if (any(greaterThan(abs(there.xy), vec2(there.w) + 1.6 * screen.z * 2.0 / screen.xy))) return;

    vec4 tuft = tuft_at(xy, (vec2(unit(hash_u(seed ^ 0x31u)), unit(hash_u(seed ^ 0x32u))) - 0.5) * 0.3);
    if (int(nth) >= uUpright && tuft_at(xy, vec2(0.0)).a < 0.02) return;
    vec4 ground = meadow_at(at);
    if (unit(most) > min(tuft.r * 3.0, 1.0) * mix(0.45, 1.0, ground.w) || tuft.g < 0.012 || pond_at(xy) < 1.02) return;

    // when time is short, far blades go one after the other, from every tuft, or the field would be bald; those that
    // stay are larger. Each shrinks into the ground, none is there and then not
    float kept = 1.0 - GRASS_FAR_SAVES * (1.0 - quality[QUALITY_FAR]) * smoothstep(9.0, GRASS_FAR_M, there.w);
    // the last ones of a tile go first: so of a far one glr_grass.c need not send them
    float left = clamp((kept * (1.0 + GRASS_FADES) - min(float(nth) / float(uUpright), 1.0)) / GRASS_FADES, 0.0, 1.0);
    if (left <= 0.0) return;
    // how high: the tuft by its place, the blade in one of four storeys, the outer ones lower
    float tall = max(tuft.g * 2.55, 0.09) * mix(0.50, 1.15, unit(hash_u(clump ^ 5u))) * mix(0.75, 1.05, ground.w) * mix(1.0, 1.25, arching) * left;
    vRise = mix(1.0, 0.72, out_) * mix(0.42, 1.0, unit(hash_u(most)));
    float long_ = tall * vRise;
    // where none lie, b says how much was cut off: the blades end evenly there, those that reached so far
    float cut_off = tuft.a > 0.0 ? 0.0 : tuft.b;
    bool is_cut = false;
    if (cut_off > 0.02) {
        float whole = long_ / max(1.0 - cut_off, 0.05);
        long_ = min(whole, tuft.g * 2.55 * (0.92 + 0.16 * unit(hash_u(seed ^ 0x96u))));
        is_cut = long_ < whole;
        if (is_cut) vRise = 1.0; // pale up to its end
    }

    if (horse.w > 0.0) { // tall blades between its running legs and the eye would hide them: none reaches up to that line
        vec2 off = xy - horse.xy, to_eye = eye.xy - horse.xy;
        float far = max(length(to_eye), 1.0);
        to_eye /= far;
        float ahead = dot(off, to_eye), before = smoothstep(-1.0, -0.4, ahead);
        float under_line = LOW_BY_HORSE_M + max(ahead - 0.3, 0.0) * max(eye.z - horse.z, 0.0) / far;
        float beside = smoothstep(2.6, 1.7, abs(dot(off, vec2(-to_eye.y, to_eye.x))));
        long_ = mix(long_, min(long_, under_line * (0.5 + 0.6 * vRise)), before * beside * horse.w);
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
    lean += splay * mix(0.42, 0.75, arching) + 0.16 * (vec2(unit(hash_u(seed ^ 0x55u)), unit(hash_u(seed ^ 0x56u))) - 0.5);
    if (is_cut) lean *= 0.5; // short and stiff
    // trodden: taken from some way off, and not all of them flat, so that the trail frays at its edges,
    // the more the longer ago she went there
    float fresh = 1.0 - smoothstep(6.0, 10.0, length(xy - her.xy));
    vec4 trod = tuft_at(xy, (vec2(unit(hash_u(seed ^ 0x79u)), unit(hash_u(seed ^ 0x7au))) - 0.5) * mix(0.55, 0.36, fresh));
    fresh *= smoothstep(0.08, 0.20, trod.a); // and not once it has risen
    vec2 trail = way_of(trod.b * 6.2831853 * 255.0 / 256.0) * 0.45;
    // and it thins out, with shorter blades that point anywhere, where bare ground ends it
    float middle_ = trod.a <= 0.0 ? 1.0 : smoothstep(0.0, 0.20, min(tuft_at(xy - trail, vec2(0.0)).r, tuft_at(xy + trail, vec2(0.0)).r));
    bool is_down = unit(hash_u(seed ^ 0x77u)) < trod.a * mix(1.3, 2.4, fresh);
    if (int(nth) >= uUpright && !is_down) return;
    if (is_down && unit(hash_u(seed ^ 0x7cu)) > mix(0.50, 1.0, middle_)) return;
    if (is_down) long_ *= mix(0.45 + 0.35 * middle_, 1.0, unit(hash_u(seed ^ 0x7du)));
    if (is_down) lean = way_of(trod.b * 6.2831853 * 255.0 / 256.0 + mix(1.3, 0.60, middle_) * (unit(hash_u(seed ^ 0x78u)) - 0.5)) * mix(0.75, 1.42, sqrt(unit(hash_u(seed ^ 0x7bu))));
    float under = has_snow() ? snow_depth(xy, vec3(0.0, 0.0, 1.0)) : 0.0, load = 0.0;
    if (under > 0.0) { // it bends what still looks out of it, and buries the rest
        load = clamp(under / max(tall, 0.05), 0.0, 1.0);
        if (long_ < under * 1.15) return;
        lean = lean * (1.0 - 0.6 * load) + (splay * 1.1 + 0.7 * (vec2(unit(hash_u(seed ^ 0x57u)), unit(hash_u(seed ^ 0x58u))) - 0.5)) * load;
    }
    float off = length(lean);
    vec3 reach = vec3(lean / max(off, 1e-4) * sin(off), cos(off)) * long_;
    vec3 root = vec3(xy, height_at(xy) - 0.01), top = root + reach;

    vec4 foot = to_screen * vec4(root, 1.0), tip = to_screen * vec4(top, 1.0);
    vNear = is_down ? 0.0 : 1.0 - smoothstep(READ_M, FAR_READ_M, foot.w); // a trail is lines at any distance
    if (vNear > 0.0) { // where one sees it, a tuft comes out of one foot, short grass most of all
        root.xy -= splay * 0.19 * vNear * mix(0.55, 0.40, smoothstep(0.10, 0.35, tall));
        root.z = height_at(root.xy) - 0.01;
        reach = top - root;
        foot = to_screen * vec4(root, 1.0);
    }
    vec2 line = (tip.xy / tip.w - foot.xy / foot.w) * 0.5 * screen.xy;
    float px = max(length(line), 1e-3);
    vec2 up_ = line / px, side = vec2(up_.y, -up_.x);
    // Letters grow more slowly than the picture does, so close by there are more of them. Their number
    // hangs on the blade and the distance, not on how it leans: in the wind it stays the same.
    float per_m = screen.z / foot.w, letter_px = clamp(12.0 * pow(per_m / 140.0, 0.67), 8.0, 30.0) * uBigger / sqrt(kept);
    if (!is_down) letter_px *= mix(1.0, 0.75, vNear);
    float letters = max((is_down ? px * (is_wavy(most) ? 1.9 : 0.8) : long_ * per_m * 0.72) / letter_px, is_down ? 1.0 : mix(1.0, 2.8, vNear));
    float seen_px = max(px, 0.8 * letter_px); // one letter at least
    tip.xy += up_ * (seen_px - px) * 2.0 / screen.xy * tip.w;
    px = seen_px;
    vLine = vec4(up_, px, letters);
    vSeed = most;
    // a seed head: on arching blades, in drifts; so many rows of small signs, by its length on the picture
    float drift = 0.5 + 0.3 * sin(at.x * 0.8 + 1.7 * sin(at.y * 0.5)) + 0.2 * sin(at.y * 1.1);
    if (!is_down && !is_cut && long_ > 0.30 && arching > 0.0 && unit(hash_u(seed ^ 0x61u)) < SEED_HEADS * smoothstep(0.40, 0.75, drift))
        vPlume = clamp(floor(long_ * (1.0 - PLUME_FROM) * per_m / mix(5.5, 9.0, vNear)), 3.0, 16.0);
    // it leaves the ground upright and bends on the way: so far is the middle off the straight line
    vec4 over = to_screen * vec4(mix(root, top, 0.5) - vec3(reach.xy * 0.25, 0.0), 1.0);
    float most_px = is_down ? 9.0 : 0.075 * per_m * mix(1.0, 1.56, arching);
    float bow = mix(1.0, 2.6, arching) * mix(1.0, 1.3, vNear) * clamp(dot((over.xy / over.w - 0.5 * (tip.xy / tip.w + foot.xy / foot.w)) * 0.5 * screen.xy, side), -most_px, most_px);
    // and not in a curve but in two kinks, each blade its own
    float first = 0.22 + 0.22 * unit(hash_u(seed ^ 0x91u)), second = 0.60 + 0.20 * unit(hash_u(seed ^ 0x92u));
    float own = 0.05 * px;
    vKinks = vec4(first, second, bow * 4.0 * first * (1.0 - first) + own * (2.0 * unit(hash_u(seed ^ 0x93u)) - 1.0),
                  bow * 4.0 * second * (1.0 - second) + own * (2.0 * unit(hash_u(seed ^ 0x94u)) - 1.0));

    // worked out here once and not in every pixel
    vRamps = vec3(vKinks.z / first, (vKinks.w - vKinks.z) / (second - first), vKinks.w / (1.0 - second));
    vec2 pull = vec2(vKinks.z / (first * (1.0 - first) * (first - second)), vKinks.w / (second * (1.0 - second) * (second - first)));
    vCurve = vec2(-dot(pull, vec2(second, first)), pull.x + pull.y);
    vFirst = mix(0.15 + 0.85 * unit(hash_u(vSeed)), 1.0, vNear);

    // it bends to one side, so its ground reaches there only: empty pixels are what costs time here
    float room = ink_beside(is_down, vNear) * px / letters + 1.75;
    if (vPlume > 0.0) room = max(0.31 * px / letters + 1.0, PLUME_WIDE * 1.4 * px + 2.0);
    vec2 swing = vec2(min(min(vKinks.z, vKinks.w), 0.0), max(max(vKinks.z, vKinks.w), 0.0)) * mix(1.0, 1.15, vNear);
    vAt = vec2(corner.x < 0.0 ? swing.x - room : swing.y + room, corner.y);
    gl_Position = corner.y > 0.5 ? tip : foot;
    gl_Position.xy += side * vAt.x * 2.0 / screen.xy * gl_Position.w;

    if (gl_VertexID % 4 < 2) return; // PERF: what is flat comes from the last corner of each of the two triangles
    vec3 colour = mix(ground.rgb, luminance(ground.rgb) * GOLDEN, GOLD);
    colour *= mix(0.80, 1.20, unit(hash_u(clump ^ 9u)));
    // few in the light, most in the shade of the others
    float luck = unit(hash_u(seed ^ 0x95u));
    colour *= catches(luck, mix(0.45, 1.50, luck * luck)) * mix(0.62, 1.30, ground.w) * mix(1.0, 1.25, lit_rgb.w);
    if (is_down) { // the moon runs along a blade that lies across its light, as along a hair
        vGlyph = -2.0;
        vec3 half_way = normalize(to_light.xyz + normalize(eye.xyz - root));
        float across_it = 1.0 - pow(dot(reach / long_, half_way), 2.0);
        float gleam = 1.6 * mix(0.4, 1.0, pow(max(across_it, 0.0), 6.0)) * (0.35 + 0.65 * to_light.w) * mix(1.0, 0.32, lit_rgb.w);
        colour = colour * mix(1.3, 0.90, lit_rgb.w) + vec3(0.10, 0.17, 0.17) * 1.3 * gleam * (luck < 0.50 ? 0.35 : luck < 0.85 ? 0.9 : 2.6);
    }
    float open;
    vec3 light = stage_unlit(mix(root, top, 0.7), normalize(vec3(0.0, 0.0, 1.0) + to_light.xyz * lit_rgb.w * to_light.w - vec3(normalize(fwd.xy), 0.0) * (1.0 - to_light.w)), open) * mix(0.42, 1.0, stand_shade(xy, long_ * 0.8));
    // a blade has no side: whatever way the lamp stands, some of it faces there
    vec3 lamps = (lamp_seen(lamp_on_land(root).y) + fly_lit(root)) * mix(0.35, 1.0, open);
    light += lamps;
    float wave_light = gust_light(crest);
    vColour = colour * (on_grass(light, 0.80) * 1.25 + 0.12 * horizon.w) * wave_light * mix(1.0, counts.w != 0 ? 0.90 : 1.0, lit_rgb.w); // in the lane a step back by day
    vColour += luminance(colour) * lamps * 2.2; // green gives little of so red a light back, its wax and dry tips do
    float merges = smoothstep(TIPS_MERGE_M, 2.5 * TIPS_MERGE_M, foot.w) * smoothstep(0.5, 0.15, -fwd.z), ends = smoothstep(GRASS_ENDS_M, 0.4 * GRASS_ENDS_M, foot.w);
    vTips = mix(colour, luminance(colour) * GOLDEN, max(GOLD, 0.30 * mix(1.0, 0.1 + 0.9 * smoothstep(0.60, 0.90, horizon.w), lit_rgb.w) + 0.50 * smoothstep(0.05, 0.45, (light.r - light.b) / max(light.r, 1e-3)))) * (light * mix(MOON_ON_TIPS * mix(1.0, 0.25, merges), 2.5, lit_rgb.w) + 0.10 * horizon.w) * wave_light * mix(0.6, 1.0, unit(hash_u(seed ^ 0x62u)));
    vTips += luminance(colour) * 7.0 * west_on_tips() * open; // dry tips take the red of the west
    vec3 through = through_leaf(3.0 * colour, top, luminance(light), vec3(0.0)); // a meadow is all edges: against a low sun it burns
    vColour += 0.7 * through;
    vTips += 1.4 * through;
    if (under > 0.0) { // dead straw of winter, white where it carries snow
        vColour = mix(vColour, luminance(vColour) * vec3(1.55, 1.10, 0.58), 0.75);
        vTips = unit(hash_u(seed ^ 0x59u)) < 0.35 + 0.5 * load ? snow_light(light, open, vec3(0.0, 0.0, 1.0)) * 1.3 : luminance(vTips) * vec3(1.40, 1.05, 0.62);
    }
    if (is_cut) vTips = vec3(0.52, 0.62, 0.31) * (light + 0.05) * mix(0.35, 1.0, luck); // the inside of a stem, as the stubs of low_grass
    vec2 burnt = burnt_at(root.xy);
    if (burnt.x + burnt.y > 0.0) { // charred from below, its tip still alight
        vColour *= 1.0 - 0.92 * smoothstep(0.0, 0.35, burnt.x + burnt.y);
        vTips = mix(vTips * (1.0 - smoothstep(0.0, 0.5, burnt.x)), GLOWING * mix(0.3, 1.0, luck), smoothstep(0.1, 0.6, burnt.y));
    }
    float night_edge = mix(mix(0.15, 1.0, ends), 1.0, lit_rgb.w);
    vColour *= night_edge;
    vTips *= night_edge;
}
#else
in vec2 vAt;
flat in vec4 vKinks, vLine;
flat in float vRise, vGlyph;
flat in vec3 vColour;
flat in uint vSeed;
flat in vec3 vRamps;
flat in vec2 vCurve;
flat in vec3 vTips;
flat in float vFirst, vNear, vPlume;
out vec4 outColour;
const uint LYING[2] = uint[](FOUR(94, 94, 13, 94), FOUR(94, 13, 94, 29)); // ~ - =
const uint FEET = FOUR(12, 7, 27, 12); // , ' ; ,
const vec2 MARK[4] = vec2[](vec2(37.0, 30.0), vec2(14.5, 28.0), vec2(30.0, 34.0), vec2(37.0, 30.0)); // the middle of their ink, its length
const vec2 SLANT = vec2(0.417, 0.909); // sine and cosine of a / in the font
const float JOINT = 1.09;      // a hair of black between two of them, or they are a bare line again

float aside_at(float up_) {
    float curve = up_ * (1.0 - up_) * (vCurve.x + vCurve.y * up_); // close by: through the same places
    if (vNear >= 1.0) return curve;
    float bent = up_ < vKinks.x ? vRamps.x * up_ : up_ < vKinks.y ? vKinks.z + vRamps.y * (up_ - vKinks.x) : vRamps.z * (1.0 - up_);
    return mix(bent, curve, vNear);
}
// where one sign ends and the next begins, counted from the tip: not evenly, and smaller to the tip
float border_at(float nth) { return vFirst + nth + (vNear <= 0.0 ? 0.0 : 0.36 * vNear * (unit(hash_u(vSeed ^ uint(int(nth) + 7) * 0x85ebca6bu)) - 0.5)); }
float crowd() { return mix(1.0, 0.74, vNear); }
// small signs that point up and out from the stalk, each whole in its cell; head: 0 its foot .. 1 its tip
void draw_seed_head(float head) {
    float beside = vAt.x - aside_at(vAt.y), row = floor(head * vPlume), row_px = vLine.z * (1.0 - PLUME_FROM) / vPlume;
    float broad = PLUME_WIDE * vLine.z * (0.35 + sin(3.1416 * pow((row + 0.5) / vPlume, 0.65))); // slender at both ends
    float col_px = row_px * 0.62, shift = 0.5 * mod(row, 2.0), col = floor(beside / col_px + shift);
    float middle = (col + 0.5 - shift) * col_px;
    uint own = hash_at(ivec2(int(row), int(col)), vSeed);
    if (abs(middle) > broad || unit(own) > 0.90) discard;
    vec2 in_cell = vec2(beside - middle, (fract(head * vPlume) - 0.5) * row_px);
    float out_ = clamp(middle / max(broad, 1.0), -1.0, 1.0) * 0.55, units = 34.0 / row_px;
    in_cell = vec2(in_cell.x * cos(out_) - in_cell.y * sin(out_), in_cell.x * sin(out_) + in_cell.y * cos(out_));
    const uint SEED = FOUR(7, 92, 12, 73); // ' | , i
    const float MIDDLE[4] = float[](14.5, 28.0, 37.0, 24.0);
    vec2 in_ = vec2(12.0 + in_cell.x * units, MIDDLE[own & 3u] - in_cell.y * units) / vec2(24.0, 48.0);
    if (abs(in_.x - 0.5) > 0.5 || abs(in_.y - 0.5) > 0.5) discard;
    float seed_ink = smoothstep(0.06, 0.40, textureLod(uGlyphs, vec3(in_, one_of(SEED, own)), log2(units) - 0.5).r);
    if (seed_ink < 0.1) discard;
    vec3 silver = (max(luminance(vTips), 0.02) * 1.7 + 0.03) * mix(vec3(1.0), vTips / max(luminance(vTips), 1e-3), 0.25);
    outColour = vec4((min(silver * mix(0.40, 1.25, unit(hash_u(own))), vec3(0.75)) + BLACK) * world_left(), seed_ink);
}
void main() {
    float head = (vAt.y - PLUME_FROM) / (1.0 - PLUME_FROM);
    if (vPlume > 0.0 && head > 0.0) {
        draw_seed_head(head);
        return;
    }
    // Which of its letters is here: they are counted from the tip, so that only the one in the dark at
    // the foot is cut short. And the straight line that this one stands for.
    bool is_wavy = (vSeed & 1024u) != 0u;
    float letters = vLine.w;
    // most pixels are beside the blade: out with them before the work begins
    if (!(vPlume > 0.0 && vAt.y > PLUME_FROM) && abs(vAt.x - aside_at(vAt.y)) > ink_beside(vGlyph < -1.5, vNear) * vLine.z / letters + 1.0) discard;
    float down = clamp(1.0 - vAt.y, 0.0, 1.0);
    down = (vNear > 0.0 ? pow(down, crowd()) : down) * letters;
    float nth = max(floor(down - vFirst + 0.5), 0.0);
    nth += down < border_at(nth) ? 0.0 : 1.0;
    vec2 ends = vec2(nth < 0.5 ? 0.0 : border_at(nth - 1.0), min(border_at(nth), letters)) / letters;
    ends = 1.0 - (vNear > 0.0 ? pow(ends, vec2(1.0 / crowd())) : ends);
    float to = ends.x, from = ends.y;
    float middle = 0.5 * (from + to);
    float a = aside_at(from), b = aside_at(to), up_px = (to - from) * vLine.z;
    vec2 way = vec2(b - a, up_px); // aside and along the blade
    float long_px = length(way);
    way /= long_px;
    vec2 off = vec2(vAt.x - 0.5 * (a + b), (vAt.y - middle) * vLine.z);
    float along = dot(off, way), across = off.x * way.y - off.y * way.x;
    if (abs(across) > ink_reach(vNear) * long_px + 1.0) discard;

    vec2 seen_way = vLine.xy * way.y + vec2(vLine.y, -vLine.x) * way.x;
    uint seed = hash_u(vSeed ^ uint(nth) * 0x9e3779b9u);
    float bulge = aside_at(middle) - 0.5 * (a + b); // off its own straight line, pixels
    // the glyph; the way its stroke goes in it, clockwise from upright; how long that is; and its middle
    float glyph = 92.0, ink_long = 40.0;
    vec2 straight = vec2(0.0, 1.0); // sine and cosine
    vec2 centre = vec2(11.9, 28.0);
    if (vGlyph < -1.5 && is_wavy) {
        glyph = one_of((seed & 4u) == 0u ? LYING[0] : LYING[1], seed); straight = vec2(1.0, 0.0); centre = vec2(12.0, 25.5);
        ink_long = glyph == 13.0 ? 13.0 : 20.0;
    } else if ((from <= 0.0 || nth < 0.5) && unit(seed) < 0.5 * vNear) {
        uint mark = seed >> 8 & (nth < 0.5 ? 1u : 3u); // a thin , or ' ends it
        glyph = one_of(FEET, mark); centre = vec2(12.0, MARK[mark].x); ink_long = MARK[mark].y;
    } else if (abs(bulge) > mix(0.045, 0.018, vNear) * long_px) {
        glyph = bulge < 0.0 ? 8.0 : 9.0; centre = vec2(bulge < 0.0 ? 12.5 : 10.5, 26.0); ink_long = 36.0;
    } else if (abs(seen_way.x) > 0.20 + 0.06 * unit(seed)) { // turned with the blade the two look alike: nothing jumps
        glyph = seen_way.x > 0.0 ? 15.0 : 60.0; straight = seen_way.x > 0.0 ? SLANT : vec2(-SLANT.x, SLANT.y);
        centre = vec2(11.5, 25.5); ink_long = 37.0;
    }
    // close by the joints open, each its own way, and the strokes are heavy at the foot and thin at the tip
    float per_px = ink_long * (vNear <= 0.0 ? JOINT : mix(JOINT, 1.04 + 0.20 * unit(hash_u(seed)), vNear)) / long_px, s = straight.x, c = straight.y;
    across /= mix(0.62, 0.30, vGlyph < -1.5 ? 0.3 : vAt.y) * mix(1.0, 1.35, vNear);
    vec2 at = (centre + vec2(along * s + across * c, across * s - along * c) * per_px) / vec2(24.0, 48.0);
    float ink = smoothstep(0.12, 0.55, textureLod(uGlyphs, vec3(at, glyph), log2(per_px) - 0.4).r);
    if (ink < 0.1) discard;
    float up_ = clamp(vAt.y, 0.0, 1.0), rise = up_ * mix(0.75, 1.0, vRise);
    vec3 seen = vGlyph < -1.5 ? vColour * (0.75 + 0.75 * up_)
              : vColour * mix(0.10, 1.15, smoothstep(0.05, 0.85, rise)) + vTips * smoothstep(0.62, 1.0, rise);
    seen *= min(1.0, 0.80 / max(luminance(seen), 1e-3));
    outColour = vec4((seen + BLACK) * world_left(), ink);
}
#endif
