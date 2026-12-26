// The drops that a skipped stone throws up where it touches the water: up round it, more of them ahead, and gone as they
// come down again. The rings are the field's (rings.glsl).
uniform vec4 uTouch[24]; // place from the origin, how long ago, how strong (look_skim.h)
uniform vec4 uWay[24];   // the stone's way, m/s; the height of the water; 1: it sank there
#ifdef VERTEX
out vec2 vAt;
flat out vec3 vColour;
flat out float vGlyph;
const float DROPS = 34.0; // as in glr_skim.c
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID % 6];
    vAt = corner * vec2(0.5, -0.5) + 0.5;
    vec4 touch = uTouch[gl_InstanceID], way = uWay[gl_InstanceID];
    int nth = gl_VertexID / 6;
    uint seed = hash_at(ivec2(nth, int(touch.w * 1000.0)), 91u), more = hash_u(seed);
    float turn = 6.2831853 * unit(seed), hard = min(touch.w, 1.2), own = unit(more), t = touch.z;
    bool sank = way.w > 0.5; // then they go straight up, out of the hole that closes
    float up_mps = (sank ? 1.7 : 0.8 + 1.7 * hard) * (0.40 + 0.75 * own);
    vec2 out_mps = vec2(cos(turn), sin(turn)) * (sank ? 0.22 : 0.25 + 0.75 * unit(hash_u(more))) * (0.4 + hard);
    if (!sank) out_mps += way.xy * 0.20 * own;
    float z = up_mps * t - 4.905 * t * t;
    vGlyph = 0.0; vColour = vec3(0.0);
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    if (z < 0.0 || float(nth) > DROPS * (0.2 + 0.8 * hard)) return;
    vec3 pos = vec3(touch.xy + out_mps * (t + 0.02), way.z + z + 0.02);
    float letter = max(0.024 + 0.022 * unit(hash_u(seed ^ 5u)), 4.0 * length(eye.xyz - pos) / screen.z);
    vGlyph = own < 0.3 ? 7.0 : own < 0.6 ? 14.0 : own < 0.85 ? 79.0 : 10.0; // ' . o *
    vColour = vec3(0.80, 0.90, 1.0) * (0.30 + 0.9 * stage_of(pos, vec3(0.0, 0.0, 1.0)));
    gl_Position = to_screen * vec4(pos + (right.xyz * corner.x * 0.6 + up.xyz * corner.y) * letter, 1.0);
}
#else
in vec2 vAt;
flat in vec3 vColour;
flat in float vGlyph;
out vec4 outColour;
void main() {
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.05) discard;
    outColour = vec4(vColour * world_left(), ink * 0.95);
}
#endif
