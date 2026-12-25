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
void main() {
    const vec2 CORNER[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID & 3];
    int id = gl_VertexID >> 2;
    uint name = hash_at(ivec2(id, 5), 0xf0a3u);
    bool is_raft = (id & 3) == 3; // one in four lives long and drifts to the way out
    float often = unit(hash_u(name ^ 2u)), life = is_raft ? 14.0 + 16.0 * often : 0.7 * exp2(3.0 * often), turns = screen.w / life + unit(name), age = fract(turns) * life;
    uint own = hash_u(name ^ uint(int(floor(turns))) * 0x9e3779b1u), more = hash_u(own), most = hash_u(more);
    float way = unit(own), b = unit(more), c = unit(most), born = screen.w - age;
    vec4 there = textureLod(uPoolWays, vec2((age / MOMENT_S + 0.5) / MOMENTS, way), 0.0); // round the foot it closes: the ways repeat
    vec2 at = there.xy + (vec2(unit(hash_u(most)), unit(hash_u(most ^ 7u))) - 0.5) * mix(0.35, 0.16, smoothstep(0.0, 3.0, age));
    float fast = length(there.zw);
    vec3 pos = vec3(at, -uFall.z + 0.012) + uLip;
    // rafts: foam that came up together stays together
    float raft = 0.6 * textureLod(uRough, vec2(way * 2.0 + born * 0.031, born * 0.05), 0.0).r + 0.4 * textureLod(uRough, vec2(way * 5.0 + 0.3 + born * 0.17, born * 0.27), 0.0).r;
    float hole = is_raft ? mix(0.36, 0.52, smoothstep(0.0, 12.0, age)) : mix(-0.06, 0.62, pow(clamp(age / 6.0, 0.0, 1.0), 0.7));
    hole -= 0.04 * (uStream.y - 1.0);
    float shown = smoothstep(hole, hole + 0.06, raft) * smoothstep(0.0, 0.10, age) * smoothstep(life, 0.75 * life, age);
    float px = length(eye.xyz - pos) / screen.z, size = mix(0.045, 0.105, b * b) * mix(1.25, 0.90, smoothstep(0.0, 3.0, age));
    size = max(size, 3.4 * px);
    vec2 dir = fast > 0.02 ? there.zw / fast : vec2(1.0, 0.0);
    float turn = (c - 0.5) * 2.2 + 0.5 * age * (b - 0.5);
    dir = vec2(dir.x * cos(turn) - dir.y * sin(turn), dir.x * sin(turn) + dir.y * cos(turn));
    pos.xy += dir * corner.y * size * 0.62 + vec2(-dir.y, dir.x) * corner.x * size * 0.40;
    pos.z += exp(-1.9 * age) * (0.05 + 0.26 * b * smoothstep(0.0, 0.25, age) + 0.06 * sin(9.0 * b + screen.w * mix(5.0, 9.0, c))); // it wells up in a dome and boils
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
    outColour.rgb *= world_left();
}
#endif
