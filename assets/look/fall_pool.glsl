// The foam on the pool: signs that lie on the water and go with it. The ways were worked out once (look_fall.c); a sign
// is on one of them, so long after it came up at the foot of the fall. They clump to rafts, turn, and thin out.
#ifdef VERTEX
uniform sampler2D uPoolWays; // moments across, ways up; place from the lip, then how fast it goes
uniform vec3 uLip;
uniform vec4 uFall;
uniform vec2 uStream;
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
const float WAYS = 64.0, MOMENTS = 128.0, MOMENT_S = 0.25;
const int WAVES = 2400;
// Waves run out from the foot: signs that keep their place on the water and light up as a crest goes under them.
void lay_wave(int id, vec2 corner) {
    uint own = hash_at(ivec2(id, 9), 0xaa31u), more = hash_u(own);
    vec2 in_ = vec2(sqrt(unit(own)), 6.2831853 * unit(more)), local = vec2(3.6, 0.0) + in_.x * vec2(3.3 * cos(in_.y), 4.3 * sin(in_.y));
    vec2 off = vec2(local.x - 1.8, max(abs(local.y) - 1.9, 0.0) * sign(local.y));
    float r = length(off), bent = textureLod(uRough, local / 5.0, 0.0).r, b = unit(hash_u(more));
    float phase = r / 0.46 + 1.1 * bent - 1.9 * screen.w, crest = pow(0.5 + 0.5 * sin(6.2831853 * phase), 5.0);
    float set_ = textureLod(uRough, vec2(floor(phase) * 0.137 + in_.y * 0.11, 0.31), 0.0).r; // no crest is like the next
    float light = crest * smoothstep(0.2, 0.7, set_) * exp(-0.42 * r) * smoothstep(0.2, 0.9, r);
    vec2 out_ = off / max(r, 1e-3), dir = vec2(-out_.y, out_.x);
    vec3 pos = vec3(uFall.xy * local.x + vec2(-uFall.y, uFall.x) * local.y, -uFall.z + 0.006 + 0.04 * crest) + uLip;
    vec2 long_ = uFall.xy * dir.x + vec2(-uFall.y, uFall.x) * dir.y, deep = uFall.xy * out_.x + vec2(-uFall.y, uFall.x) * out_.y;
    float size = max(mix(0.10, 0.17, b), 4.0 * length(eye.xyz - pos) / screen.z);
    pos.xy += long_ * corner.x * size * 0.62 + deep * corner.y * size * 0.5;
    vGlyph = one_of(FOUR(94, 29, 94, 13), more >> 9); // ~ = ~ -
    vColour = vec4(on_foam(1.0) * vec3(0.42, 0.60, 0.68) * mix(1.7, 0.8, lit_rgb.w), 0.9 * light);
    vAt = corner * 0.5 + 0.5;
    gl_Position = light > 0.03 ? to_screen * vec4(pos, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
void main() {
    const vec2 CORNER[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID & 3];
    int id = gl_VertexID >> 2;
    if (id < WAVES) { lay_wave(id, corner); return; }
    uint name = hash_at(ivec2(id, 5), 0xf0a3u);
    float often = unit(hash_u(name ^ 2u)), life = 0.8 * exp2(5.2 * pow(often, 1.5)), turns = screen.w / life + unit(name), age = fract(turns) * life;
    uint own = hash_u(name ^ uint(int(floor(turns))) * 0x9e3779b1u), more = hash_u(own), most = hash_u(more);
    float way = unit(own), b = unit(more), c = unit(most), born = screen.w - age;
    vec4 there = textureLod(uPoolWays, vec2((age / MOMENT_S + 0.5) / MOMENTS, way), 0.0); // round the foot it closes: the ways repeat
    vec2 at = there.xy + (vec2(unit(hash_u(most)), unit(hash_u(most ^ 7u))) - 0.5) * mix(0.35, 0.16, smoothstep(0.0, 3.0, age));
    float fast = length(there.zw);
    vec3 pos = vec3(at, -uFall.z + 0.012) + uLip;
    // rafts: foam that came up together stays together
    float raft = 0.6 * textureLod(uRough, vec2(way * 2.0 + born * 0.031, born * 0.05), 0.0).r + 0.4 * textureLod(uRough, vec2(way * 5.0 + 0.3 + born * 0.17, born * 0.27), 0.0).r;
    float hole = mix(-0.06, 0.60, pow(clamp(age / 12.0, 0.0, 1.0), 0.45)) - 0.04 * (uStream.y - 1.0);
    float shown = smoothstep(hole, hole + 0.06, raft) * smoothstep(0.0, 0.10, age) * smoothstep(life, 0.75 * life, age);
    float px = length(eye.xyz - pos) / screen.z, size = mix(0.060, 0.140, b * b) * mix(1.35, 0.80, smoothstep(0.0, 4.0, age));
    size = max(size, 3.4 * px);
    vec2 dir = fast > 0.02 ? there.zw / fast : vec2(1.0, 0.0);
    float turn = (c - 0.5) * 2.2 + 0.5 * age * (b - 0.5);
    dir = vec2(dir.x * cos(turn) - dir.y * sin(turn), dir.x * sin(turn) + dir.y * cos(turn));
    pos.xy += dir * corner.y * size * 0.62 + vec2(-dir.y, dir.x) * corner.x * size * 0.40;
    pos.z += 0.05 * smoothstep(1.5, 0.0, age) * sin(9.0 * b + screen.w * mix(6.0, 11.0, c)); // it boils
    float young = smoothstep(4.0, 0.3, age);
    uint pick = most >> 6;
    vGlyph = young > c ? one_of((pick & 4u) == 0u ? FOUR(6, 5, 24, 79) : FOUR(10, 32, 56, 16), pick) // & % 8 o * @ X 0
                       : one_of((pick & 4u) == 0u ? FOUR(79, 94, 14, 67) : FOUR(26, 79, 8, 94), pick); // o ~ . c : o ( ~
    vec3 stage = on_foam(lit_at(pos + vec3(0.0, 0.0, 0.1), vec3(0.0, 0.0, 1.0))) * mix(1.7, 0.80, lit_rgb.w);
    vColour = vec4(vec3(0.82, 0.92, 0.96) * stage * mix(0.45, 1.05, young) * mix(0.6, 1.25, b), mix(0.75, 0.95, young));
    vAt = corner * 0.5 + 0.5;
    gl_Position = shown > unit(hash_u(most ^ 3u)) * 0.98 ? to_screen * vec4(pos, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
#else
in vec2 vAt;
flat in vec4 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.03) discard;
    outColour = vec4(vColour.rgb, vColour.a * ink);
}
#endif
