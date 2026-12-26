// koi, seen from above through the water: a dark body with whole letters on it that follow its outline, and the
// rings that a mouth or a stone leaves on the surface. A fish is (s, t): s 0 at the nose .. 1 where the tail
// fin begins, t -1 at its right side .. 1 at its left. A wave runs from nose to tail and a turn bends it.
#ifdef VERTEX
uniform vec4 uKoi[27];  // three of each: LookKoi
uniform vec4 uRipple[16]; // place, age, strength
uniform vec4 uNose;       // w 1: it lies in her hand, out of the water, and points this way
uniform vec4 uDrops[64];  // place, size
uniform vec4 uDip;        // the water over her hand: x, y, radius, how much of it
uniform int uRings, uIsRing; // 0 the fish, 1 rings, 2 drops, 3 the water over her hand
out vec2 vAt;
flat out vec4 vColour; // w: how solid
flat out float vGlyph; // below 0: the body, all of it
const int SLICES = 16, COLS = 56, ROWS = 6; // as in glr_life.c
const float TAIL_END = 1.17, TAIL_FROM = 0.93;
const int FINS = 4 * 9, TAIL_RAYS = 5, RAY_SIGNS = 4;
const float SEEN_DEEP = 0.72; // water is as deep as this part of itself looks, from this camera (index 1.33)
const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

// half its breadth in parts of its length
float half_at(float s) {
    const float WIDE[13] = float[](0.030, 0.076, 0.096, 0.107, 0.110, 0.107, 0.098, 0.082, 0.062, 0.043, 0.030, 0.066, 0.100);
    float at = clamp(s, 0.0, 1.199) * 10.0;
    int i = int(at);
    return mix(WIDE[i], WIDE[i + 1], at - float(i));
}
// how far the rings on the water shift what is under them, and the small waves that are always there
vec2 bent_by_water(vec2 xy, float under) {
    vec2 off = vec2(sin(xy.x * 13.0 + xy.y * 5.0 + screen.w * 1.9), sin(xy.y * 11.0 - xy.x * 6.0 + screen.w * 1.6)) * 0.022;
    for (int i = 0; i < uRings; i++) {
        vec2 way = xy - uRipple[i].xy;
        float far = length(way), past = far - KOI_RING_MPS * uRipple[i].z;
        off += way / max(far, 0.02) * 0.022 * min(uRipple[i].w, 1.5) * sin(past * 30.0) * exp(-past * past * 90.0) * exp(-uRipple[i].z * 0.8);
    }
    return off * clamp(under * 3.0, 0.15, 1.0);
}
// in her hand it is as round as in the water, and one sees the side that looks this way
vec3 its_left() { return normalize(cross(normalize(eye.xyz - uKoi[0].xyz), uNose.xyz)); }
vec3 on_fish(float s, float t) {
    vec4 at = uKoi[gl_InstanceID * 3], shape = uKoi[gl_InstanceID * 3 + 1];
    float u = 0.5 - s, turn = shape.y * u;
    vec2 along = abs(shape.y) < 1e-3 ? vec2(u, 0.0) : vec2(sin(turn), 1.0 - cos(turn)) / shape.y;
    vec2 aside = vec2(-sin(turn), cos(turn));
    float swing = shape.w * (0.020 - 0.080 * s + 0.160 * s * s) * sin(shape.z - 6.2831853 * s / 1.15);
    float wide = half_at(s);
    vec2 body = along + aside * (swing + t * wide);
    if (uNose.w > 0.0) {
        vec3 left = its_left();
        float thick = sqrt(max(1.0 - t * t, 0.0)) * wide * step(s, 1.0);
        return at.xyz + (uNose.xyz * body.x + left * body.y + cross(uNose.xyz, left) * thick) * shape.x;
    }
    vec2 ahead = vec2(cos(at.w), sin(at.w));
    vec2 xy = at.xy + (ahead * body.x + vec2(-ahead.y, ahead.x) * body.y) * shape.x;
    float back = sqrt(max(1.0 - t * t, 0.0)) * 0.9 * wide * step(s, 1.0) * shape.x; // it is round
    return vec3(xy + bent_by_water(xy, -at.z), water_z() + min(at.z + back, -0.01) * SEEN_DEEP);
}
const vec3 KOI_WHITE = vec3(0.96, 0.92, 0.84), KOI_RED = vec3(0.98, 0.115, 0.022), KOI_INK = vec3(0.055, 0.065, 0.100), KOI_GOLD = vec3(1.05, 0.50, 0.055);
// the patches of its own: 0..1 with soft hills
float patch_of(vec2 at, float own) {
    return 0.5 + 0.27 * sin(at.x * 11.0 + own * 40.0 + 1.3 * sin(at.y * 1.4 + own * 17.0)) + 0.23 * sin(at.x * 6.3 - at.y * 1.7 + own * 91.0);
}
vec3 koi_colour(float s, float t) {
    vec4 looks = uKoi[gl_InstanceID * 3 + 2];
    int kind = int(looks.x + 0.5);
    float red = patch_of(vec2(s, t), looks.y), black = patch_of(vec2(s * 1.7 + 3.0, t * 1.6), looks.y + 0.37);
    bool is_tail = s > 0.93;
    if (kind == 1) return mix(KOI_GOLD, KOI_WHITE, is_tail ? 0.30 : 0.0) * (s < 0.2 ? 1.12 : 1.0);
    if (kind == 4) return black > 0.52 && !is_tail ? KOI_INK : KOI_WHITE;
    if (kind == 3) return black > 0.56 ? KOI_INK : red > 0.50 ? KOI_RED : is_tail ? KOI_INK : KOI_WHITE;
    if (is_tail) return KOI_WHITE * 0.85;
    if (kind == 2 && black > 0.70 && s > 0.22) return KOI_INK;
    return red > 0.50 && s > 0.06 ? KOI_RED : KOI_WHITE;
}
// to the left of a way along it, as the eye sees it
vec3 left_of(vec3 way) { return uNose.w > 0.0 ? normalize(cross(normalize(eye.xyz - uKoi[0].xyz), way)) : vec3(-way.y, way.x, 0.0); }
vec3 along_fish(vec3 way) { return normalize(uNose.w > 0.0 ? way : vec3(way.xy, 0.0)); }
void hide() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }

// The land of the shadow map goes on over the pond as a lid: whoever asks at the level of the water lies in its shade.
const vec3 OVER_RIM = vec3(0.0, 0.0, 0.20);
void draw_ring() {
    vec4 ring = uRipple[gl_InstanceID];
    int nth = gl_VertexID / 6, crest = nth / 48;
    float radius = 0.02 + KOI_RING_MPS * ring.z - 0.10 * float(crest) , old = ring.z / 3.0;
    float letter = 0.055 * max(1.0, 8.0 * eye.w / screen.z / 0.055);
    letter = min(letter, radius * 0.42); // a small ring has small signs: never fewer than 14, or it has corners
    // each sign keeps its place on the ring and only moves outwards: 12 at first, and where the gaps have grown
    // so wide that there is room, new ones come in softly between them, twice as many each time
    int place = nth % 48, among = (place & 3) == 0 ? 12 : (place & 1) == 0 ? 24 : 48;
    float room = 6.2831853 * radius / letter, comes = among == 12 ? 1.0 : smoothstep(0.75, 1.05, room / float(among));
    if (radius < 0.05 || comes <= 0.0) { hide(); return; }
    float turn = 6.2831853 * (float(place) + 0.5 * float(crest)) / 48.0;
    vec2 out_ = vec2(cos(turn), sin(turn)), xy = ring.xy + out_ * radius;
    if (pond_at(xy) > 0.94) { hide(); return; }
    vGlyph = place % 5 == 3 ? 13.0 : 94.0; // ~ and now and then -, each lying along the ring
    vec3 pos = vec3(xy, water_z() + 0.004);
    vec3 light = stage_of(pos + OVER_RIM, vec3(0.0, 0.0, 1.0));
    vColour = vec4(vec3(0.42, 0.56, 0.74) * (light * 0.55 + 0.16), min(0.45 + 0.3 * ring.w, 1.0) * (1.0 - old) * (1.0 - old) * (crest == 0 ? 1.0 : 0.55) * comes);
    pos.xy += (vec2(out_.y, -out_.x) * vAt.x * 0.56 + out_ * vAt.y * 0.9) * letter;
    gl_Position = to_screen * vec4(pos, 1.0);
}

void draw_drop(vec2 corner) {
    vec4 drop = uDrops[gl_InstanceID];
    float high = max(drop.w * 2.3, 4.0 * length(eye.xyz - drop.xyz) / screen.z);
    vGlyph = float(int[](79, 7, 14, 10)[gl_InstanceID & 3]); // o ' . *
    vColour = vec4(vec3(0.74, 0.86, 1.0) * (stage_of(drop.xyz, vec3(0.0, 0.0, 1.0)) * 0.9 + 0.10), 0.95);
    gl_Position = to_screen * vec4(drop.xyz + (right.xyz * corner.x * 0.6 + up.xyz * corner.y) * high, 1.0);
}

// The pond is drawn behind everything, so what is dipped into it would stand before its water.
void draw_dip(vec2 corner) {
    vec3 at = vec3(uDip.xy, water_z() + 0.002);
    vGlyph = -2.0;
    vColour = vec4(mix(vec3(0.0030, 0.0050, 0.0095), vec3(0.0110, 0.0260, 0.0380), direct.w), 0.66 * uDip.w);
    gl_Position = to_screen * vec4(at + vec3(corner * uDip.z, 0.0), 1.0);
}

void main() {
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    vAt = corner;
    vGlyph = 0.0; vColour = vec4(0.0);
    if (uIsRing == 1) {
        draw_ring();
        vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
        return;
    }
    if (uIsRing == 2) { draw_drop(corner); vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5; return; }
    if (uIsRing == 3) { draw_dip(corner); return; }
    vec4 at = uKoi[gl_InstanceID * 3], shape = uKoi[gl_InstanceID * 3 + 1];
    float long_ = shape.x, under = -at.z;
    vec3 middle = uNose.w > 0.0 ? at.xyz : vec3(at.xy, water_z());
    float px_per_m = screen.z / length(eye.xyz - middle);
    // by day the pond is black and what swims in it is lit through the surface, the deeper the less and the bluer
    vec3 light = (stage_of(middle + OVER_RIM, vec3(0.0, 0.0, 1.0)) * mix(0.42, 0.62, direct.w) + mix(0.006, 0.030, direct.w)) * exp(-under * vec3(2.3, 1.6, 1.4));
    if (uNose.w > 0.0) { // wet, in the open air; from three places, or the edge of her shadow makes all of it blink
        vec3 out_ = normalize(normalize(eye.xyz - at.xyz) + vec3(0.0, 0.0, 1.5)), part = uNose.xyz * 0.3 * long_;
        light = (stage_of(at.xyz, out_) + stage_of(at.xyz + part, out_) + stage_of(at.xyz - part, out_)) * 0.27 + 0.10;
    }
    int rows = clamp(int(0.22 * long_ * screen.z / eye.w / 9.0 + 0.5), 2, ROWS); // by the zoom, not by where it swims: its letters stay its own
    float tall = 0.22 / float(rows), broad = tall * 0.60; // of a letter, in parts of the length
    if (nth < SLICES) {
        float s = min((float(nth) + 0.5 + 0.5 * corner.x) / float(SLICES) * TAIL_END, 0.97); // the tail is rays only
        vGlyph = -1.0;
        vColour = vec4(koi_colour(s, 0.0) * light * mix(0.22, 0.075, close_by(px_per_m)), 0.93);
        gl_Position = to_screen * vec4(on_fish(s, corner.y), 1.0);
        return;
    }
    nth -= SLICES;
    float s, t, seed_light = 1.0;
    vec3 pos;
    if (nth < COLS * ROWS) {
        int col = nth % COLS, row = nth / COLS;
        s = (float(col) + 0.5) * broad;
        float wide = half_at(s);
        int here = max(int(2.0 * wide / tall + 0.6), 1); // fewer rows where it is slender
        t = (float(row) + 0.5) / float(here) * 2.0 - 1.0;
        if (row >= here || s > TAIL_FROM) { hide(); return; }
        vec3 centre = on_fish(s, t), ahead = on_fish(s - 0.02, t) - on_fish(s + 0.02, t);
        vec3 to = along_fish(ahead), left = left_of(to);
        float high = wide / float(here); // half of it
        pos = centre + (to * corner.x * broad * 0.47 + left * corner.y * high * 1.18) * long_;
        uint seed = hash_at(ivec2(col, row), uint(uKoi[gl_InstanceID * 3 + 2].y * 65535.0));
        // it is round: the side to the light is bright, the flanks go into the dark
        float round_ = sqrt(max(1.0 - 0.80 * t * t, 0.0)) * (1.0 + 0.22 * dot(left.xy, normalize(up.xy)) * t);
        seed_light = round_ * (0.86 + 0.28 * unit(seed));
        const int SCALES[6] = int[](56, 40, 5, 46, 40, 3);   // X H % N H #
        vGlyph = float(SCALES[clamp(int(sqrt(max(1.0 - 0.80 * t * t, 0.0)) * 5.6 - 0.6 + 1.2 * (unit(hash_u(seed)) - 0.5)), 0, 5)]);
        if (rows > 3 && s > 0.055 && s < 0.055 + broad && (row == 0 || row == here - 1)) { vGlyph = 79.0; seed_light = 0.12; } // eyes: o
    } else if (nth >= COLS * ROWS + FINS) {
        // the tail: rays that open like a fan, the outer ones the longest
        nth -= COLS * ROWS + FINS;
        int ray = nth / RAY_SIGNS, step_ = nth % RAY_SIGNS;
        t = (float(ray) - float(TAIL_RAYS - 1) * 0.5) / float(TAIL_RAYS - 1) * 1.80;
        float reach = mix(0.15, TAIL_END - TAIL_FROM, t * t), part = reach / float(RAY_SIGNS);
        s = TAIL_FROM + part * (float(step_) + 0.5);
        vec3 from = on_fish(s - 0.5 * part, t), to = on_fish(s + 0.5 * part, t);
        vec3 along = to - from, across = left_of(along_fish(along));
        float high = max(half_at(s) * 1.80 / float(TAIL_RAYS), 0.010) * long_;
        pos = mix(from, to, 0.5) + (uNose.w > 0.0 ? along : vec3(along.xy, 0.0)) * corner.x * 0.52 + across * corner.y * high + vec3(0.0, 0.0, 0.004);
        vGlyph = step_ == RAY_SIGNS - 1 ? 13.0 : 29.0; // = = = -
        seed_light = ((ray & 1) == 0 ? 0.72 : 0.50) * (1.0 - 0.10 * float(step_));
    } else {
        // the fins at its breast and belly: rays that stand off and beat a little in a glide
        nth -= COLS * ROWS;
        int fin = nth / 9, ray = nth % 9 / 3, step_ = nth % 3;
        float side = (fin & 1) == 0 ? -1.0 : 1.0;
        bool is_front = fin < 2;
        float root = is_front ? 0.25 + 0.022 * float(ray) : 0.54 + 0.016 * float(ray), reach = is_front ? 0.150 : 0.085;
        s = root; t = side;
        vec3 foot = on_fish(root, side * 0.92), ahead = on_fish(root - 0.02, 0.0) - on_fish(root + 0.02, 0.0);
        vec3 to = along_fish(ahead), left = left_of(to) * side;
        float turn = 1.05 + 0.13 * float(ray) + 0.16 * sin(shape.z * 0.5 + side) - 0.30 * min(shape.w, 1.5);
        vec3 way = left * cos(turn - 0.5) - to * sin(turn - 0.5), across = left_of(way);
        pos = foot + (way * (reach * (float(step_) + 0.5 + 0.5 * corner.x) / 3.0) + across * corner.y * (0.028 + 0.004 * float(step_)) - vec3(0.0, 0.0, 0.02)) * long_;
        vGlyph = float(int[](29, 29, 13)[step_]); // = = -
        seed_light = 0.55 - 0.08 * float(step_);
    }
    vColour = vec4(koi_colour(s, t) * light * seed_light * 1.35, 0.96);
    vAt = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos, 1.0);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float letter = ink_at(max(vGlyph, 0.0), vAt), ink = vGlyph < 0.0 ? 1.0 : letter;
    if (vGlyph < -1.5) ink = 1.0 - smoothstep(0.45, 1.0, length(vAt)); // water, with no edge
    if (ink < 0.03) discard;
    outColour = vec4(vColour.rgb * world_left(), ink * vColour.w);
}
#endif
