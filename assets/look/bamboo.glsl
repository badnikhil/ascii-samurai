// Bamboo: a culm is one instance, and all of it hangs on one curve that bends with the simulation.
// uPart: 0 the stems, closed and dark, with a row of signs in each joint; 1 the leaves, each a slim sign on
// its own dark leaf; 2 what lies on the ground; 3 the light that falls through the roof of leaves.
uniform int uPart, uPass; // uPass: 0 the picture, 1 + n shadow map n
uniform vec2 uLeaves;     // how many on a culm, how much larger each is
const int STEMS = 0, LEAVES = 1, LITTER = 2, SHAFTS = 3;
const float TIP_M = 0.005; // as BAMBOO_TIP_RADIUS_M
const float LEAF_WIDE = 0.23; // of its length

// Joints: 15 cm long at the ground, 40 higher up. The number of joints below a height, and the length there.
float joints_below(float up) { return (up + 1.5 * log((0.40 - 0.25 * exp(-up / 1.5)) / 0.15)) / 0.40; }
float joint_m(float up) { return 0.40 - 0.25 * exp(-up / 1.5); }

#ifdef VERTEX
layout(location = 0) in vec4 aFoot; // w: how tall
layout(location = 1) in vec4 aLean; // the lean of its tip, rad; how fast it changes
layout(location = 2) in vec2 aForm; // radius at the ground; the share where the leaves begin
layout(location = 3) in uint aSeed;
layout(location = 4) in float aLeafy;
out vec2 vAt;
out float vUp;
out vec3 vPos;
flat out vec3 vColour, vSide;
flat out float vGlyph, vRadius, vTall, vAge;
flat out uint vSeed;
const int STEM_JOINTS = 14;
// The lean of the simulation, and what the front of a gust adds that is running through the grass as well
// (wave_at): the slender ones give way more. crest: 0 between the fronts, 1 where it blows hardest.
vec2 lean_;
float crest;
void lean_now() {
    float slender = clamp(aFoot.w / (aForm.x * 267.0), 0.6, 1.5);
    crest = aLeafy > 0.5 ? wave_at(aFoot.xy) : 0.0;
    lean_ = aLean.xy + gusts.xy * wave.z * 0.55 * slender * crest;
}

// how far along the culm, 0..1 -> where that is. The slope from upright is lean * s^2 (bamboo.h).
vec3 on_culm(float s) {
    float lean = length(lean_), s2 = s * s, l2 = lean * lean, s4 = s2 * s2;
    vec2 way = lean > 1e-4 ? lean_ / lean : vec2(0.0);
    float aside = lean * s2 * s * (1.0 / 3.0 - l2 * s4 * (1.0 / 42.0 - l2 * s4 / 1320.0));
    float up = s * (1.0 - l2 * s4 * (0.1 - l2 * s4 / 216.0));
    return aFoot.xyz + aFoot.w * vec3(way * aside, up);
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
    vUp = s * aFoot.w - 0.03;
    vPos = pos;
    vSide = across;
    vRadius = aForm.x;
    vTall = aFoot.w;
    vColour = vec3(0.0);
    if (joint == 0) pos.z -= 0.05;
    gl_Position = to_picture(pos + across * side * max(wide, 1.1 * px * step(1e-5, wide)));
}

void leaf() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    float grown = clamp(uLeaves.x - float(nth), 0.0, 1.0); // nearer or farther: the last ones grow, none pops
    if (grown <= 0.0 || aLeafy < 0.5) return;
    // a twig carries a fan of leaves; which twig a leaf is on is shuffled, so that few leaves are still all twigs
    const int TWIGS = 24;
    int twig = nth % TWIGS;
    uint own = hash_u(aSeed ^ uint(twig) * 0x9e3779b1u), one = hash_u(own ^ uint(nth) * 0x85ebca77u), two = hash_u(one);
    float high = (float(twig) + unit(own)) / float(TWIGS);
    float s = mix(aForm.y, 1.0, 1.0 - (1.0 - high) * (1.0 - high) * 0.55 - 0.45 * (1.0 - high));
    float turn = float(twig) * 2.4 + 1.2 * unit(hash_u(own)) + 6.2831853 * unit(aSeed);
    vec3 way = culm_way(s), out_ = vec3(cos(turn), sin(turn), 0.0);
    float reach = mix(1.05, 0.22, smoothstep(0.35, 1.0, s)) * (0.65 + 0.5 * unit(hash_u(own ^ 3u)));
    // the crown lags behind its culm, and its twigs stream in the wind
    vec2 blow = wind_at(aFoot.xy) * 0.54;
    vec3 lag = vec3(-aLean.zw * s * s * 0.45 + blow * 0.045, 0.0);
    // Leaves hang in fans of eight, all from the end of a side twig, outward and down, the middle ones lowest;
    // they tremble, the more the harder it blows.
    const float FAN = 8.0;
    float in_fan = (float(nth / TWIGS) + 0.5) / FAN, spread = (in_fan - 0.5) * 2.4 + 0.5 * (unit(one) - 0.5);
    float along = 0.45 + 0.55 * unit(hash_u(own ^ 5u)); // of the twig
    vec3 at = on_culm(s) + reach * along * (out_ * 0.90 + vec3(0.0, 0.0, 0.30 - 0.55 * along * along) + lag * along);
    at += (vec3(unit(two), unit(hash_u(two)), unit(hash_u(two ^ 1u))) - 0.5) * vec3(0.16, 0.16, 0.10) * uLeaves.y;
    float shiver = sin(screen.w * (5.0 + 4.0 * unit(two)) + 6.3 * unit(one)) * min(length(blow) * 0.05, 0.30);
    vec3 aside_ = cross(vec3(0.0, 0.0, 1.0), out_);
    vec3 hang = normalize(out_ * (0.55 + 0.3 * cos(spread)) + aside_ * sin(spread + shiver) + lag * 1.5
                          + vec3(0.0, 0.0, -0.80 * cos(spread) + 0.5 * shiver));
    vec3 look = to_viewer(at);
    float size = 0.066 * (0.75 + 0.5 * unit(hash_u(two ^ 5u))) * uLeaves.y * grown;
    if (uPass == 0) size *= before_lens(at);
    vec3 flat_ = hang - look * dot(hang, look);
    float seen = length(flat_);
    vec3 down = flat_ / max(seen, 1e-3), across = cross(down, look);
    float long_ = mix(0.45, 1.0, seen); // one that points at the eye is short
    vec3 pos = at + hang * size + (across * corner.x * LEAF_WIDE - down * corner.y * long_) * size;
    vAt = corner * 0.5 + 0.5;
    const float SIGNS[8] = float[](92.0, 15.0, 1.0, 76.0, 92.0, 73.0, 60.0, 26.0); // | / ! l | i \ :
    vGlyph = SIGNS[two & 7u];
    gl_Position = to_picture(pos);
    if (uPass != 0) return;
    // Dark inside and below, light where the crown sees the sky and faces the light: worked out from its
    // place in the crown, for the swaying shadow of one leaf on another would only flicker.
    float roof = clamp((s - aForm.y) / (1.0 - aForm.y) * 0.75 + 0.35 * along, 0.0, 1.0);
    roof = max(roof, 0.9 * (1.0 - smoothstep(0.22, 0.45, aForm.y))); // at the edge it is light down to the ground
    float faces = 0.5 + 0.5 * dot(normalize(vec3(out_.xy * along, 0.55)), to_light.xyz);
    float luck = unit(hash_u(two ^ 11u));
    vec3 green = mix(vec3(0.045, 0.175, 0.050), vec3(0.150, 0.270, 0.050), unit(hash_u(aSeed ^ 21u)) * 0.6 + 0.4 * unit(own));
    if (unit(hash_u(two ^ 17u)) > 0.985) green = vec3(0.36, 0.28, 0.08); // a dry one
    // the deeper in the crown, the fewer catch the light; a gust turns the pale undersides up, and so it is seen
    // to run over the grove
    float turned = smoothstep(0.1, 0.9, crest) * step(0.25, unit(hash_u(two ^ 13u)));
    green = mix(green, vec3(0.21, 0.36, 0.15), turned * 0.75);
    float own_light = 0.35 + 1.1 * unit(hash_u(aSeed ^ 23u)); // so that one crown stands out from the next
    float tone = luck < 1.0 - 0.75 * roof * roof ? 0.26 : luck < 1.0 - 0.22 * roof * roof ? 1.05 : 2.2;
    tone *= own_light * (1.0 + 1.3 * turned * roof);
    vec3 light = mix(shade_rgb.rgb * 0.8, lit_rgb.rgb, roof * mix(0.6, faces, to_light.w));
    vColour = green * tone * (light * 1.25 + 0.10) + green * lamp_light(at, vec3(0.0, 0.0, -1.0)) * tone;
}

void on_ground() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    uint one = hash_u(aSeed ^ uint(gl_VertexID / 6 + 1) * 0x9e3779b1u), two = hash_u(one), three = hash_u(two);
    float turn = 6.2831853 * unit(one), far = 1.05 * sqrt(unit(two));
    vec2 xy = aFoot.xy + vec2(cos(turn), sin(turn)) * far;
    bool is_sheath = (three & 15u) == 0u;
    float size = is_sheath ? 0.090 : 0.060, spin = 6.2831853 * unit(three);
    vec3 normal = normal_at(xy, 0.5);
    vec3 grain = normalize(cross(normal, vec3(cos(spin), sin(spin), 0.0))), across = cross(grain, normal);
    vec3 pos = vec3(xy, height_at(xy) + 0.012);
    vec3 light = stage_of(pos, normal);
    const float SIGNS[8] = float[](13.0, 94.0, 12.0, 15.0, 9.0, 29.0, 7.0, 13.0); // - ~ , / ) = ' -
    vGlyph = is_sheath ? ((three & 16u) == 0u ? 91.0 : 93.0) : SIGNS[three >> 5 & 7u]; // { }
    vec3 straw = mix(vec3(0.30, 0.22, 0.11), vec3(0.42, 0.36, 0.22), unit(hash_u(three)));
    vColour = straw * (light * 0.85 + 0.05) * (0.25 + 0.75 * unit(hash_u(three ^ 5u)));
    vAt = corner * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos + (across * corner.x * 0.55 - grain * corner.y) * size, 1.0);
    gl_Position.z -= nearer_z(0.02, gl_Position.w);
}

// Motes in the air stand in rows along the light; those that it reaches shine. So a shaft is where the roof
// of leaves has a hole, and it moves when the crowns do.
void shaft() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    int nth = gl_VertexID / 6;
    if (lit_rgb.w < 0.5 || to_light.z < 0.15 || aLeafy < 0.5) return;
    uint one = hash_u(aSeed ^ uint(nth + 1) * 0x85ebca77u), own = hash_u(aSeed ^ 77u);
    vec2 from = aFoot.xy + (vec2(unit(own), unit(hash_u(own))) - 0.5) * 1.6;
    float up = (float(nth) + 0.5 * unit(one)) * 0.11 + 0.1;
    vec3 pos = vec3(from, aFoot.z) + to_light.xyz / to_light.z * up;
    pos.xy += (vec2(unit(hash_u(one)), unit(hash_u(one ^ 1u))) - 0.5) * 0.11;
    float lit = lit_at(pos, vec3(0.0)) * (1.0 - smoothstep(3.0, 5.2, up)) * to_light.w;
    if (lit < 0.05) return;
    vec3 look = normalize(eye.xyz - pos), flat_ = to_light.xyz - look * dot(to_light.xyz, look);
    vec3 along = normalize(flat_), across = cross(along, look);
    const float SIGNS[4] = float[](26.0, 7.0, 14.0, 92.0); // : ' . |
    vGlyph = SIGNS[one >> 7 & 3u];
    vColour = lit_rgb.rgb * vec3(1.0, 0.95, 0.66) * 0.26 * lit;
    vAt = corner * 0.5 + 0.5;
    gl_Position = to_screen * vec4(pos + (across * corner.x * 0.5 - along * corner.y) * 0.036, 1.0);
}

void main() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vUp = 0.0; vPos = vec3(0.0); vColour = vec3(0.0); vSide = vec3(1.0, 0.0, 0.0);
    vGlyph = 0.0; vRadius = aForm.x; vTall = aFoot.w; vAge = aLeafy > 0.5 ? unit(hash_u(aSeed ^ 31u)) : -1.0; vSeed = aSeed;
    lean_now();
    if (uPart == STEMS) stem();
    else if (uPart == LEAVES) leaf();
    else if (uPart == LITTER) on_ground();
    else shaft();
}
#else
in vec2 vAt;
in float vUp;
in vec3 vPos;
flat in vec3 vColour, vSide;
flat in float vGlyph, vRadius, vTall, vAge;
flat in uint vSeed;
out vec4 outColour;
const vec3 BLACK = vec3(0.0009, 0.0010, 0.0018);

vec4 stem() {
    bool is_shoot = vAge < 0.0;
    float nodes = joints_below(max(vUp, 0.0)) * (0.85 + 0.3 * unit(hash_u(vSeed ^ 41u)));
    float joint = floor(nodes), in_joint = nodes - joint;
    float below = vUp - in_joint * joint_m(max(vUp, 0.0)); // the height of the ring under this joint
    float wide = mix(vRadius, TIP_M, clamp(below / vTall, 0.0, 1.0));
    // three rows of signs in a joint: the lowest is the ring, a joint has one or two columns
    float cols = wide > 0.031 && !is_shoot ? 2.0 : 1.0, rows = 3.0;
    vec2 q = vec2((vAt.x * 0.5 + 0.5) * cols, in_joint * rows), cell = floor(q), in_cell = q - cell;
    uint own = hash_u(vSeed ^ uint(joint * 8.0 + cell.y * 2.0 + cell.x + 1.0) * 0x9e3779b1u);
    const uint SIGNS = FOUR(92, 76, 1, 73); // | l ! i
    bool is_ring = cell.y < 0.5 && !is_shoot;
    float glyph = is_ring ? 29.0 : is_shoot ? ((own & 1u) == 0u ? 62.0 : 15.0) : (own & 4u) != 0u ? 92.0 : one_of(SIGNS, own); // =, ^ /
    // the size of a sign from what runs on across the edge of its cell, or a line of dots shows there
    vec2 smooth_ = vec2(vAt.x * 0.5 * cols, -nodes * rows);
    float ink = smoothstep(0.20, 0.62, textureGrad(uGlyphs, vec3(in_cell.x, 1.0 - in_cell.y, glyph), dFdx(smooth_), dFdy(smooth_)).r);
    // the light where the sign is, on a round stem
    float x = (cell.x + 0.5) / cols * 2.0 - 1.0;
    vec3 look = normalize(eye.xyz - vPos), normal = normalize(vSide * x * 0.9 + look * sqrt(max(1.0 - x * x * 0.81, 0.0)));
    vec3 light = stage_of(vPos, normal);
    vec3 green = mix(vec3(0.085, 0.300, 0.110), vec3(0.330, 0.330, 0.090), vAge * vAge);
    if (is_shoot) green = vec3(0.34, 0.22, 0.12);
    float rim = 0.55 + 0.45 * unit(own);
    vec3 colour = is_ring ? mix(green, vec3(0.62, 0.68, 0.52), 0.65) * 1.5 : green * rim * 1.25;
    float edge = 1.0 - 0.55 * vAt.x * vAt.x;
    return vec4(BLACK + green * 0.13 * light * edge + colour * (light * 1.15 + 0.06) * ink, 1.0);
}

void main() {
    // the sign of a leaf keeps its own proportions, and the leaf cuts it
    vec2 at = uPart == LEAVES ? vec2(0.5 + (vAt.x - 0.5) * LEAF_WIDE / 0.30, vAt.y) : vAt;
    float ink = ink_at(vGlyph, at);
    vec2 round_ = (vAt - 0.5) * 2.0;
    // the leaf itself: slim, broadest above its middle, pointed at both ends
    float broad = (1.0 - round_.y * round_.y) * (1.0 - 0.25 * round_.y), edge = broad - abs(round_.x);
    float leaf = clamp(0.5 + edge / max(fwidth(edge), 1e-4), 0.0, 1.0);
    if (uPart == STEMS) {
        outColour = uPass != 0 ? vec4(1.0) : stem();
    } else if (uPart == LEAVES) {
        if (leaf < 0.5) discard;
        outColour = vec4(BLACK + vColour * (ink + 0.16), leaf);
    } else {
        if (ink < 0.05) discard;
        outColour = vec4(vColour, ink);
    }
}
#endif
