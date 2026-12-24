// only what is brighter than the rest, small; then coarser copies of it, and back up with each added to the
// finer one (glr_glow.c). A light keeps its middle in every step: a texel gives itself to the two next to it by
// how near they are, 3 to 1 on the way down.
#ifdef VERTEX
out vec2 vUv;
flat out vec3 vEyes[2];
void main() {
    vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
    vUv = p * 0.5 + 0.5;
    for (int i = 0; i < 2; i++) vEyes[i] = eye_on_screen(i);
    gl_Position = vec4(p, 0.0, 1.0);
}
#else
in vec2 vUv;
flat in vec3 vEyes[2];
uniform sampler2D uPicture, uGlow, uDepth;
uniform int uStep;     // 0 what is bright, 1 down, 2 up
uniform float uShare; // of the coarser copy
out vec4 outColour;
const float AIR_REACH_M = 3.5, AIR_ROUND_M = 0.16, AIR_WIDEST = 0.16, AIR_SHINES = 0.0266; // by eye; the second: about the paper itself; the third: against the way to the lamp, half the height of the picture
// The light of the lamps that damp air scatters to the eye, all along the line of sight as far as the picture is
// deep there: so a post in front of a lamp stays dark. Doors are left out, their light comes from a whole wall.
vec3 lit_air() {
    vec2 off = (vUv - 0.5) * screen.xy / screen.z;
    vec3 way = fwd.xyz + right.xyz * off.x + up.xyz * off.y;
    float long_ = length(way), sum = 0.0;
    float deep_m = long_ * 2.0 * ORBIT_NEAR_M / max(1.0 - (texture(uDepth, vUv).r * 2.0 - 1.0), 1e-4);
    way /= long_;
    for (int i = 0; i < lamp_count.x; i++) {
        float halo = air.z > 0.0 ? lamp_halo[i / 4][i % 4] : 1.0; // the light picture has the air of a few
        if (lamp_now[i].w * halo <= 0.0 || (i < LAMPS_WITH_SHADOW && lamp_door[i].z > 0.0)) continue;
        vec3 to = lamp_now[i].xyz - eye.xyz;
        float along = dot(to, way), far2 = dot(to, to) - along * along;
        float reach = min(AIR_REACH_M, AIR_WIDEST * along); // close to the eye it would fill the whole picture
        if (reach <= 0.0 || far2 > reach * reach) continue;
        float far_m = sqrt(far2 + AIR_ROUND_M * AIR_ROUND_M), edge = 1.0 - far2 / (reach * reach);
        if (i < LAMPS_WITH_SHADOW && lamp_door[i].w > 0.0) halo *= lamp_free(i, eye.xyz + way * min(along, deep_m - 0.05), lamp_now[i].xyz); // where the ray comes nearest to it
        float seen = (atan((deep_m - along) / far_m) + atan(along / far_m)) / far_m;
        sum += lamp_now[i].w * halo * seen * edge * edge * smoothstep(-0.8, -0.1, deep_m - along); // none in front of what hides it
    }
    return WARM * sum * lamp_ground.w * AIR_SHINES;
}
vec3 bright(vec2 uv) {
    vec3 seen = max(texture(uPicture, uv).rgb, 0.0);
    // her eyes have a glow of their own (develop.glsl): the coarse levels would set it beside her face
    for (int i = 0; i < 2; i++) seen *= smoothstep(0.7, 1.0, distance(uv * screen.xy, vEyes[i].xy) / vEyes[i].z);
    float level = luminance(seen);
    return min(seen * smoothstep(0.75, 1.7, level), 2.2);
}
void main() {
    vec2 texel = 1.0 / vec2(textureSize(uGlow, 0)), off = uStep == 0 ? 1.0 / screen.xy : texel * (uStep == 1 ? 0.75 : 0.5);
    vec3 sum = vec3(0.0);
    for (int tap = 0; tap < 4; tap++) {
        vec2 uv = vUv + (vec2(tap & 1, tap >> 1) * 2.0 - 1.0) * off;
        sum += uStep == 0 ? bright(uv) : textureLod(uGlow, uv, 0.0).rgb;
    }
    outColour = vec4(sum * 0.25 * (uStep == 2 ? uShare : 1.0), 1.0);
    if (uStep == 0 && has(AIR) && lamp_count.x > 0) outColour.rgb += lit_air() * world_left(true);
}
#endif
