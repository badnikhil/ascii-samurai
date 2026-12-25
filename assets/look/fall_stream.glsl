// The stream above the fall, from the river that the land draws to the edge: one surface over the columns, which bends down
// into the first water of every lane. Only what stands out of it breaks it, with foam round it and a wake below.
#ifdef VERTEX
uniform sampler2D uFallWays;
uniform vec3 uLip;
uniform vec4 uFall;
uniform float uLevel; // of the stream behind the edge, from the lip
out vec3 vPos;
out vec2 vLocal;
out float vOver;
const int OVER = 5;
const ivec2 NET = ivec2(20, 65); // up the stream, and the lanes with a strip at both banks
void main() {
    const ivec2 CORNER[6] = ivec2[](ivec2(0, 0), ivec2(1, 0), ivec2(1, 1), ivec2(0, 0), ivec2(1, 1), ivec2(0, 1));
    int quad = gl_VertexID / 6;
    ivec2 at = ivec2(quad % NET.x, quad / NET.x) + CORNER[gl_VertexID % 6];
    int lane = clamp(at.y - 1, 0, 63), over = max(OVER - at.x, 0);
    vec3 edge = texelFetch(uFallWays, ivec2(over * 6, lane), 0).xyz; // the first steps go down with the sheet
    vec2 local = vec2(dot(edge.xy, uFall.xy), dot(edge.xy, vec2(-uFall.y, uFall.x)));
    float back = float(max(at.x - OVER, 0)) / float(NET.x - OVER);
    if (at.y == 0 || at.y == NET.y) local.y *= 1.25;
    local.x = mix(local.x, -7.0, back);
    // the river comes a little higher than it goes over the edge
    float z = at.x <= OVER ? edge.z : mix(uLevel, 0.27, smoothstep(-2.2, -5.6, local.x));
    vPos = uLip + vec3(uFall.xy * local.x + vec2(-uFall.y, uFall.x) * local.y, z);
    vLocal = local;
    // it goes on over the edge only where water does, and is one with the sheet soon after
    vOver = over == 0 ? 1.0 : smoothstep(0.03, 0.22, share_at(lane)) * (1.0 - smoothstep(0.10, 0.55, uLevel - edge.z));
    gl_Position = to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec2 vLocal;
in float vOver;
uniform vec4 uFall;
uniform vec4 uStones[6]; // that stand out of it: local; how wide; 0: no more
out vec4 outColour;
void main() {
    vec3 way = vPos - eye.xyz;
    float far = length(way), px_m = far / screen.z, t = screen.w, deep = vPos.z - height_at(vPos.xy);
    if (deep < 0.0) discard;
    way /= far;
    vec2 place = vPos.xy + mod(origin.xy, 1024.0), on = vec2(vLocal.x - 1.15 * t, vLocal.y);
    float collar = 0.0, wake = 0.0;
    for (int i = 0; i < 6 && uStones[i].z > 0.0; i++) {
        vec2 off = vLocal - uStones[i].xy;
        float beside = abs(off.y) - uStones[i].z - 0.10 * max(off.x, 0.0);
        collar = max(collar, smoothstep(0.20, 0.02, abs(length(off) - uStones[i].z)));
        wake = max(wake, step(0.0, off.x) * smoothstep(0.16, 0.0, abs(beside)) * exp(-off.x / 1.3));
        on.y += 0.22 * off.y / (dot(off, off) + 0.12) * smoothstep(1.4, 0.3, length(off)); // it goes round it
    }
    float broad = rough_at(on * vec2(0.30, 1.7), 7.0), drawn = 0.55 * broad + 0.45 * rough_at(on * vec2(0.55, 3.3) + 3.0, 5.0);
    float edge = smoothstep(-1.1, 0.2, vLocal.x), lit = lit_at(vPos, vec3(0.0, 0.0, 1.0));
    vec3 light = less_orange(stage_with(lit, vPos, vec3(0.0, 0.0, 1.0))) * mix(4.2, 1.0, lit_rgb.w);
    vec3 heaven = sky_colour(normalize(vec3(way.xy, abs(way.z)))); // as the river of wild_land.glsl
    heaven = mix(heaven / max(luminance(heaven), 1e-3), mix(vec3(0.55, 1.02, 1.12), vec3(0.62, 1.12, 0.98), direct.w), 0.70) * mix(0.030, 0.060, direct.w);
    vec3 dark = vec3(0.0022, 0.0085, 0.0095) * mix(1.0, 1.5, direct.w) + 0.12 * heaven;
    float bright = smoothstep(0.555, 0.64, drawn + 0.05 * edge), foam = clamp(collar * smoothstep(0.38, 0.56, drawn + 0.06) + 0.9 * wake * smoothstep(0.42, 0.58, drawn), 0.0, 1.0);
    vec3 colour = (dark * 2.2 + heaven) * (0.45 + 0.9 * smoothstep(0.42, 0.55, drawn)) * mix(1.0, 0.75, edge);
    colour += (heaven * 3.2 + vec3(0.10, 0.13, 0.14) * light) * bright;
    colour = mix(colour, vec3(0.62, 0.70, 0.74) * light, foam);
    vec2 mark = signs_on(place, px_m, vec2(0.082, 0.062) * coarse_at(px_m), uFall.xy, 0.30, 0.92, 32u, FOUR(94, 29, 13, 94)); // ~ = - ~
    float share = sun_share(way, 0.035), spark = sun_spark(share, mark.y, smoothstep(0.40, 0.60, drawn)) * mark.x;
    vec3 seen = mix(dark + colour * 0.16 * max(bright, foam), colour * (0.70 + 0.6 * mark.y), mark.x) + sun_on_water() * lit * share * (0.04 + 0.08 * mark.x + 1.3 * spark);
    outColour = vec4(BLACK + seen, vOver * smoothstep(-6.9, -5.7, vLocal.x + 1.2 * (broad - 0.5)) * smoothstep(0.0, 0.05, deep));
    outColour.rgb *= world_left();
}
#endif
