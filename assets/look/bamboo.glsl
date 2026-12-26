// Bamboo: a culm is one instance, and all of it hangs on one curve that bends with the simulation.
// uPart: 0 the stems, closed and dark, with signs all over their round; 1 the leaves, slim dark bodies with signs
// along them, in fans on twigs; 2 those twigs, each out of a joint; 3 what has fallen.
uniform int uPart, uPass; // uPass: 0 the picture, 1 + n shadow map n
uniform vec2 uLeaves;     // how many on a culm, how much larger each is
const int STEMS = 0, LEAVES = 1, TWIGS = 2, LITTER = 3;
const float TIP_M = 0.005; // as BAMBOO_TIP_RADIUS_M

// Joints: 15 cm long at the ground, 40 higher up. The number of joints below a height, and the length there.
float joints_below(float up) { return (up + 1.5 * log((0.40 - 0.25 * exp(-up / 1.5)) / 0.15)) / 0.40; }
float joint_m(float up) { return 0.40 - 0.25 * exp(-up / 1.5); }

float joints_of(uint seed) { return 0.85 + 0.3 * unit(hash_u(seed ^ 41u)); } // times as many as those
const float RING_M = 0.03; // the first ring is so high

#ifdef VERTEX
layout(location = 0) in vec4 aFoot; // w: how tall
layout(location = 1) in vec4 aLean; // the lean of its tip, rad; how fast it changes
layout(location = 2) in vec2 aForm; // radius at the ground; the share where the leaves begin
layout(location = 3) in uint aSeed;
layout(location = 4) in float aLeafy;
out vec2 vAt;
out float vUp;
out vec3 vPos; // of what has fallen: the light there
flat out vec3 vColour, vSide;
flat out float vRadius, vTall, vAge, vSigns, vWide; // vSigns: round half a stem, or along a leaf
flat out uint vSeed;
const int STEM_JOINTS = 14;
// A culm bends as the simulation says and no further: it is far too slow to bow to the front of a
// gust that runs through the grass (wave_at). Its leaves are not: they turn up their pale sides.
// crest: 0 between the fronts, 1 where it blows hardest.
vec2 lean_;
float snowy() { return max(aLeafy - 1.0, 0.0); } // how much snow is in its crown, 0..1
float crest;
void lean_now() {
    crest = aLeafy > 0.5 ? wave_at(aFoot.xy) : 0.0;
    lean_ = aLean.xy;
}

// how far along the culm, 0..1 -> where that is. The slope from upright is lean * s^2 (bamboo.h).
vec3 on_culm(float s) {
    float lean = length(lean_), s2 = s * s, l2 = lean * lean, s4 = s2 * s2;
    vec2 way = lean > 1e-4 ? lean_ / lean : vec2(0.0);
    float aside = lean * s2 * s * (1.0 / 3.0 - l2 * s4 * (1.0 / 42.0 - l2 * s4 / 1320.0));
    float up = s * (1.0 - l2 * s4 * (0.1 - l2 * s4 / 216.0));
    return aFoot.xyz + aFoot.w * vec3(way * aside, up);
}
// signs that are some 5 pixels wide on a stem, 10 long on a leaf; own: 0..1, not all change at the same distance
float signs_on(float size_m, vec3 pos, float px, float own) {
    return floor(size_m * screen.z / length(eye.xyz - pos) / px + own);
}
vec3 culm_way(float s) {
    float lean = length(lean_), tilt = lean * s * s;
    return vec3(lean > 1e-4 ? lean_ / lean * sin(tilt) : vec2(0.0), cos(tilt));
}
// The lens stands in the grove too: what is right before it is not in the picture.
float before_lens(vec3 pos) { return smoothstep(0.18, 0.42, length(pos - eye.xyz) / length(her.xyz - eye.xyz)); }
vec4 to_picture(vec3 pos) { return (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(pos, 1.0); }
vec3 to_viewer(vec3 pos) { return uPass == 0 ? normalize(eye.xyz - pos) : to_light.xyz; }

void stem() {
    int joint = gl_VertexID >> 1;
    float s = float(joint) / float(STEM_JOINTS - 1), side = float(gl_VertexID & 1) * 2.0 - 1.0;
    vec3 pos = on_culm(s), look = to_viewer(pos), across = normalize(cross(culm_way(s), look));
    float wide = mix(aForm.x, aLeafy > 0.5 ? TIP_M : 0.004, aLeafy > 0.5 ? s : s * s);
    if (uPass == 0) wide *= before_lens(pos);
    float px = uPass == 0 ? length(eye.xyz - pos) / screen.z : 0.0;
    vAt = vec2(side, 0.0);
    vUp = s * aFoot.w - RING_M;
    vPos = pos;
    vSide = across;
    vRadius = aForm.x;
    vTall = aFoot.w;
    vSigns = clamp(signs_on(2.0 * aForm.x, aFoot.xyz + vec3(0.0, 0.0, 1.0), 5.0, 0.5), 1.0, 7.0);
    if (joint == 0) pos.z -= 0.05;
    gl_Position = to_picture(pos + across * side * max(wide, 1.1 * px * step(1e-5, wide)));
}

// Out of the joints of the crown grow twigs, to one side and the other, up and then over by their weight.
const int TWIG_COUNT = 40;
struct Twig { vec3 foot, out_, lag; float reach, s; uint own; };
Twig twig_of(int nth) {
    Twig twig;
    twig.own = hash_u(aSeed ^ uint(nth + 1) * 0x9e3779b1u);
    float high = (float(nth) + unit(twig.own)) / float(TWIG_COUNT), many = joints_of(aSeed);
    float up = mix(aForm.y, 0.995, high) * aFoot.w, joint = floor(joints_below(up) * many + 0.5);
    up += (joint / many - joints_below(up)) * joint_m(up) + RING_M;
    twig.s = min(up / aFoot.w, 1.0);
    float turn = 6.2831853 * unit(aSeed) + 3.1415927 * mod(joint, 2.0) + 2.2 * (unit(hash_u(twig.own)) - 0.5);
    twig.out_ = vec3(cos(turn), sin(turn), 0.0);
    twig.reach = mix(1.25, 0.28, smoothstep(0.35, 1.0, twig.s)) * (0.65 + 0.5 * unit(hash_u(twig.own ^ 3u)));
    // the crown lags behind its culm, and its twigs stream in the wind
    twig.lag = vec3(-aLean.zw * twig.s * twig.s * 0.45 + wind_at(aFoot.xy) * 0.024, 0.0);
    twig.foot = on_culm(twig.s);
    return twig;
}
vec3 on_twig(Twig twig, float along) {
    float rise = 0.55 * along * (1.0 - 0.9 * snowy()) - (0.85 + 0.25 * snowy()) * along * along * along; // the snow bends them down
    return twig.foot + twig.reach * (twig.out_ * 0.9 * along + vec3(0.0, 0.0, rise) + twig.lag * along * along);
}
vec3 green_of(uint own) { // of leaves and twigs
    return mix(vec3(0.045, 0.175, 0.050), vec3(0.150, 0.270, 0.050), unit(hash_u(aSeed ^ 21u)) * 0.6 + 0.4 * unit(own));
}
// the light in the crown: dark inside and below, light where it sees the sky
float roof_at(float s, float along) {
    float roof = clamp((s - aForm.y) / (1.0 - aForm.y) * 0.75 + 0.35 * along, 0.0, 1.0);
    return max(roof, 0.9 * (1.0 - smoothstep(0.22, 0.45, aForm.y))); // at the edge it is light down to the ground
}

void twig() {
    const int PARTS = 2;
    const vec2 CORNER[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    if (aLeafy < 0.5) return;
    Twig it = twig_of(gl_VertexID / (6 * PARTS));
    vec2 corner = CORNER[gl_VertexID % 6];
    float along = (float(gl_VertexID / 6 % PARTS) + corner.y) / float(PARTS);
    vec3 pos = on_twig(it, along), look = to_viewer(pos);
    vec3 way = on_twig(it, along + 0.05) - on_twig(it, along - 0.05), across = normalize(cross(way, look));
    float half_m = mix(0.0055, 0.0025, along), px = length(eye.xyz - pos) / screen.z;
    vAt = vec2(corner.x * 0.5 + 0.5, along);
    vSigns = floor(it.reach / 0.045);
    float roof = roof_at(it.s, along);
    vColour = mix(green_of(it.own), vec3(0.20, 0.21, 0.07), 0.5) * mix(shade_rgb.rgb * 0.8, lit_rgb.rgb, roof) * 0.8;
    gl_Position = to_picture(pos + across * corner.x * max(half_m, 0.6 * px) * before_lens(pos));
}

void leaf() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    const int FANS = 2; // on a twig, the outer one at its end; three to seven leaves in each
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6, fan = nth % (TWIG_COUNT * FANS), in_fan = nth / (TWIG_COUNT * FANS);
    float grown = clamp(uLeaves.x - float(nth), 0.0, 1.0); // nearer or farther: the last ones grow, none pops
    uint fan_own = hash_u(aSeed ^ uint(fan + 1) * 0x85ebca77u);
    float luck_ = unit(fan_own);
    int count = 7 - int(5.0 * luck_ * luck_);
    if (grown <= 0.0 || aLeafy < 0.5 || in_fan >= count) return;
    Twig it = twig_of(fan / FANS);
    uint own = it.own, one = hash_u(fan_own ^ uint(in_fan + 1) * 0x9e3779b1u), two = hash_u(one);
    float s = it.s, along = (fan % FANS == 0 ? 1.0 : 0.62) - 0.05 * float(in_fan); // one leaf behind the other
    vec3 out_ = it.out_, lag = it.lag, at = on_twig(it, along);
    vec2 blow = wind_at(aFoot.xy) * 0.54;
    // from side to side in turn, outward and down; they tremble, the more the harder it blows
    float side = (in_fan & 1) == 0 ? 1.0 : -1.0;
    float spread = side * (0.25 + 0.16 * float(in_fan)) + 0.5 * (unit(one) - 0.5);
    float shiver = sin(screen.w * (5.0 + 4.0 * unit(two)) + 6.3 * unit(one)) * min(length(blow) * 0.05, 0.30);
    vec3 aside_ = cross(vec3(0.0, 0.0, 1.0), out_);
    vec3 hang = normalize(out_ * 0.7 * cos(spread) + aside_ * sin(spread + shiver) + lag * 1.5
                          + vec3(0.0, 0.0, -0.75 - 0.4 * unit(hash_u(two ^ 9u)) + 0.5 * shiver));
    vec3 look = to_viewer(at);
    float size = 0.074 * (0.75 + 0.5 * unit(hash_u(two ^ 5u))) * uLeaves.y * grown;
    if (uPass == 0) size *= before_lens(at);
    vec3 flat_ = hang - look * dot(hang, look);
    float seen = length(flat_);
    vec3 down = flat_ / max(seen, 1e-3), across = cross(down, look);
    float long_ = mix(0.45, 1.0, seen); // one that points at the eye is short
    vWide = 0.15;
    vec3 pos = at + hang * size + (across * corner.x * vWide - down * corner.y * long_) * size;
    vAt = corner * 0.5 + 0.5;
    vSeed = two;
    vSigns = clamp(signs_on(2.0 * size * long_, at, 14.0, unit(one)), 1.0, 5.0);
    gl_Position = to_picture(pos);
    if (uPass != 0) return;
    // The light is worked out from its place in the crown, not from the shadow map: the swaying shadow of one
    // leaf on another would only flicker.
    float roof = roof_at(s, along);
    float faces = 0.5 + 0.5 * dot(normalize(vec3(out_.xy * along, 0.55)), to_light.xyz);
    float luck = unit(hash_u(two ^ 11u));
    vec3 green = green_of(own);
    if (unit(hash_u(two ^ 17u)) > 0.985) green = vec3(0.36, 0.28, 0.08); // a dry one
    // the deeper in the crown, the fewer catch the light; a gust turns the pale undersides up, and so it is seen
    // to run over the grove
    float turned = smoothstep(0.1, 0.9, crest) * step(0.25, unit(hash_u(two ^ 13u)));
    green = mix(green, vec3(0.21, 0.36, 0.15), turned * 0.75);
    float own_light = 0.35 + 1.1 * unit(hash_u(aSeed ^ 23u)); // so that one crown stands out from the next
    float tone = luck < 1.0 - 0.75 * roof * roof ? 0.36 : luck < 1.0 - 0.22 * roof * roof ? 1.05 : 2.2;
    tone *= own_light * (1.0 + 1.3 * turned * roof);
    vec3 light = mix(shade_rgb.rgb * 0.8, lit_rgb.rgb, roof * mix(0.6, faces, to_light.w));
    vColour = green * tone * (light * 1.25 + 0.10) + green * (lamp_light(at, vec3(0.0, 0.0, -1.0)) + fly_lit(at)) * tone;
    float white = min(1.9 * snowy(), 1.0) * mix(0.55, 1.15, roof) * mix(0.6, 1.2, along);
    if (unit(hash_u(two ^ 19u)) < white) vColour = snow_light(light + lamp_light(at, vec3(0.0, 0.0, 1.0)), 1.0, normalize(vec3(out_.xy * 0.4, 1.0))) * mix(0.75, 1.25, luck);
}

// Leaves that have fallen lie on the carpet of the land (land.glsl), a few sheaths of new culms among them.
void on_ground() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint one = hash_u(aSeed ^ uint(gl_VertexID / 6 + 1) * 0x9e3779b1u), two = hash_u(one), three = hash_u(two);
    float turn = 6.2831853 * unit(one), far = (gl_VertexID / 6 % 5 == 0 ? 3.7 : 2.1) * sqrt(unit(two)), spin = 6.2831853 * unit(three);
    if (gl_VertexID / 6 < 16) far = aForm.x + 0.16 * unit(two); // blown up against its foot
    vec2 xy = aFoot.xy + vec2(cos(turn), sin(turn)) * far;
    if (float(gl_VertexID / 6) >= uLeaves.x) return;
    bool is_sheath = (three & 63u) == 0u;
    float size = (is_sheath ? 0.110 : 0.068) * (0.7 + 0.6 * unit(hash_u(three ^ 9u))) * uLeaves.y;
    vWide = is_sheath ? 0.30 : 0.17;
    vec3 normal = normal_at(xy, 0.5);
    vec3 grain = normalize(cross(normal, vec3(cos(spin), sin(spin), 0.0))), across = cross(grain, normal);
    vec3 pos = vec3(xy, height_at(xy) + 0.012);
    vec3 straw = mix(vec3(0.30, 0.22, 0.11), vec3(0.50, 0.44, 0.27), unit(hash_u(three)));
    if (is_sheath) straw = vec3(0.26, 0.15, 0.07);
    vColour = straw * (0.35 + 0.65 * unit(hash_u(three ^ 5u)));
    vAt = corner * 0.5 + 0.5;
    vSeed = three;
    vSigns = clamp(signs_on(1.6 * size, pos, 10.0, unit(two)), 1.0, 5.0);
    pos += (across * corner.x * vWide - grain * corner.y) * size;
    // the light at each corner for itself: the edge of a moving shadow slides over it, it does not go out at once
    vPos = stage_of(pos, normal) * 0.85 + 0.05;
    gl_Position = to_screen * vec4(pos, 1.0);
    gl_Position.z -= nearer_z(0.02, gl_Position.w);
}

void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vUp = 0.0; vPos = vec3(0.0); vColour = vec3(0.0); vSide = vec3(1.0, 0.0, 0.0);
    vSigns = 1.0; vWide = 0.15; vRadius = aForm.x; vTall = aFoot.w; vAge = aLeafy > 0.5 ? unit(hash_u(aSeed ^ 31u)) : -1.0; vSeed = aSeed;
    lean_now();
    if (uPart == STEMS) stem();
    else if (uPart == LEAVES) leaf();
    else if (uPart == TWIGS) twig();
    else on_ground();
}
#else
in vec2 vAt;
in float vUp;
in vec3 vPos;
flat in vec3 vColour, vSide;
flat in float vRadius, vTall, vAge, vSigns, vWide;
flat in uint vSeed;
out vec4 outColour;

// ink of a sign in a cell; the size of the sign is taken from what runs on across the edge of the cell
// (smooth_, so many cells to each of it), or a line of dots shows there
float ink_in(float glyph, vec2 in_cell, vec2 smooth_, vec2 cells) {
    vec3 at = vec3(in_cell.x, 1.0 - in_cell.y, glyph);
    float ink = textureGrad(uGlyphs, at, dFdx(smooth_) * cells, dFdy(smooth_) * cells).r;
    return smoothstep(0.20, 0.62, ink);
}

vec4 stem() {
    bool is_shoot = vAge < 0.0;
    float up = max(vUp, 0.0), nodes = joints_below(up) * joints_of(vSeed), joint = floor(nodes), in_joint = nodes - joint;
    float long_m = joint_m(up - in_joint * joint_m(up)), below = up - in_joint * long_m; // of this joint, all through it
    float wide = mix(vRadius, TIP_M, clamp(below / vTall, 0.0, 1.0));
    // the signs stand upright all over the round, narrower towards its sides; the lowest row is the double ring
    float round_ = asin(clamp(vAt.x, -0.999, 0.999)) / 3.1415927 + 0.5;
    float cols = max(floor(vSigns * wide / vRadius + 0.5), 1.0);
    float rows = clamp(floor(long_m * cols / (6.3 * wide) + 0.5), 3.0, 12.0);
    // each column has its own number of signs in a joint, every other one begins half a sign higher: side by side
    // they would read as lines of writing
    float col = floor(round_ * cols), odd = mod(col, 2.0);
    float many = rows - 1.0 - float(hash_u(vSeed ^ uint(joint * 8.0 + col + 1.0) * 0x85ebca77u) % 3u == 0u) + odd;
    float ring = 1.0 / rows, above = (in_joint - ring) / (1.0 - ring) * (many + 0.5 * odd) - 0.5 * odd;
    vec2 q = vec2(round_ * cols, in_joint < ring ? in_joint * rows : 1.0 + above), cell = floor(q);
    uint own = hash_u(vSeed ^ uint(joint * 128.0 + cell.y * 8.0 + cell.x + 1.0) * 0x9e3779b1u);
    bool is_ring = cell.y < 0.5 && !is_shoot;
    const uint BRIGHT = FOUR(92, 1, 92, 26), DIM = FOUR(26, 7, 92, 7), SCALY = FOUR(62, 15, 62, 92); // | ! | : and : ' | ' and ^ / ^ |
    float x = sin(((cell.x + 0.5) / cols - 0.5) * 3.1415927); // where the sign is
    vec3 look = normalize(eye.xyz - vPos), normal = normalize(vSide * x + look * sqrt(max(1.0 - x * x, 0.0)));
    // the form: the sun stands high and lights both sides alike, so one side is given more, as on her
    float form = 0.30 + 0.95 * max(-0.75 * x + 0.66 * sqrt(max(1.0 - x * x, 0.0)), 0.0);
    if (cols < 2.0) form = 0.85;
    float glyph = is_ring ? 29.0 : one_of(is_shoot ? SCALY : form > 0.65 ? BRIGHT : DIM, own); // =
    if (!is_ring && !is_shoot && (own >> 8 & 31u) == 0u) glyph = 41.0; // now and then an I
    float ink = ink_in(glyph, q - cell, vec2(vAt.x * 0.5, -nodes), vec2(cols, rows)) * step(0.0, max(above, ring - in_joint));
    vec3 light = stage_of(vPos, normal) * mix(0.35, 1.0, smoothstep(-0.03, 0.22, vUp)); // the ground takes the sky from its foot
    // green when young, then yellow; a few are dead and grey
    vec3 green = mix(vec3(0.075, 0.290, 0.090), vec3(0.200, 0.330, 0.080), min(vAge * 1.4, 1.0));
    green = vAge > 0.95 ? vec3(0.27, 0.27, 0.23) : vAge > 0.80 ? vec3(0.42, 0.34, 0.10) : green;
    if (is_shoot) green = vec3(0.34, 0.22, 0.12);
    // white wax under each ring, thick on young ones
    float wax = is_shoot ? 0.0 : smoothstep(1.0 - 1.6 / rows, 1.0, in_joint) * mix(0.75, 0.30, vAge);
    green = mix(green, vec3(0.42, 0.50, 0.43), wax);
    vec3 colour = is_ring ? mix(green, vec3(0.62, 0.68, 0.52), 0.55) * mix(1.0, 1.5, clamp((vSigns - 1.0) / 3.0, 0.0, 1.0)) : green * (0.80 + 0.45 * unit(own)) * 1.35;
    float smooth_form = 0.30 + 0.95 * max(-0.75 * vAt.x + 0.66 * sqrt(max(1.0 - vAt.x * vAt.x, 0.0)), 0.0);
    float edge = smoothstep(0.80, 0.97, abs(vAt.x)) * 0.55; // the thin light along its outline
    return vec4(BLACK + green * (0.20 * smooth_form + 0.20 * edge) * light + colour * (form + edge) * (light * 1.15 + 0.06) * ink, 1.0);
}

// A leaf, on its twig or fallen: slim, broadest above its middle, pointed at both ends, and signs along it.
vec4 leaf() {
    const uint ALONG = FOUR(92, 76, 92, 1), ACROSS = FOUR(92, 15, 76, 60); // | l | ! and | / l backslash
    float row = vAt.y * vSigns, cell = min(floor(row), vSigns - 1.0);
    float glyph = one_of(vSigns < 3.0 ? ALONG : ACROSS, hash_u(vSeed ^ uint(cell + 1.0) * 0x85ebca77u));
    vec2 at = vec2(0.5 + (vAt.x - 0.5) * min(vWide * vSigns * 2.0, 1.0), row);
    float ink = ink_in(glyph, vec2(at.x, row - cell), at, vec2(1.0));
    vec2 off = (vAt - 0.5) * 2.0;
    float broad = (1.0 - off.y * off.y) * (1.0 - 0.25 * off.y), edge = broad - abs(off.x);
    return vec4(BLACK + (uPart == LITTER ? vColour * vPos * (ink + 0.50) : vColour * (ink + 0.20)), clamp(0.5 + edge / max(fwidth(edge), 1e-4), 0.0, 1.0));
}

vec4 twig() {
    float row = vAt.y * vSigns, cell = floor(row);
    const uint SIGNS = FOUR(92, 76, 1, 92); // | l ! |
    vec2 at = vec2(vAt.x, row);
    return vec4(BLACK + vColour * (0.35 + ink_in(one_of(SIGNS, vSeed ^ uint(cell)), vec2(at.x, row - cell), at, vec2(1.0))), 1.0);
}

void main() {
    if (uPart == STEMS) {
        outColour = uPass != 0 ? vec4(1.0) : stem() * vec4(vec3(world_left()), 1.0);
        return;
    }
    outColour = uPart == TWIGS ? twig() : leaf();
    if (uPass == 0) outColour.rgb *= world_left();
    if (outColour.a < (uPart == LITTER ? 0.02 : 0.5)) discard;
}
#endif
