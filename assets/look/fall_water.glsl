// The falling water, made of signs that truly fall. Each comes over the edge at a moment and a place of its own and
// goes the way that fall_flow.c worked out from the rock; its length is the way it goes while a shutter is open. Nothing
// is kept between two pictures: where a sign is follows from its number and the time. When it is down, its number
// comes again as another sign, so nothing repeats.
#ifdef VERTEX
uniform sampler2D uFallWays; // moments across, lanes up; place from the lip, w: how broken
uniform vec3 uLip;
uniform vec4 uFall;   // its way, east and north; from the pool to the lip; half the width of the lip
uniform vec2 uStream; // m/s over the edge; how much water, 1 in dry weather
uniform ivec4 uParts; // so many signs behind, in the sheet, before it, and thrown up at its foot
uniform vec4 uStrikes[48]; // where it strikes rock, from the lip; w: how much of it
uniform int uStrikeCount;
uniform float uOnHer; // 0..1: how much of it breaks on her
out vec2 vAt;
flat out vec4 vColour;
flat out float vGlyph;
const float LANES = 64.0, MOMENTS = 128.0, MOMENT_S = 1.0 / 48.0;
const float SHUTTER_S = 1.0 / 17.0;
vec4 way_at(float lane, float age) {
    return textureLod(uFallWays, vec2((clamp(age / MOMENT_S, 0.0, MOMENTS - 1.0) + 0.5) / MOMENTS, clamp(lane, 0.5, LANES - 0.5) / LANES), 0.0);
}
vec2 middle_of(vec3 a, vec3 b) { return 0.5 * (a.xy + b.xy); }
float far_lit(vec3 pos) { // one look at the far shadow map: the rock's
    vec3 at = (to_shadow[1] * vec4(pos, 1.0)).xyz * 0.5 + 0.5;
    return mix(1.0, textureLod(uShadowFar, vec3(at.xy, at.z - 0.0016), 0.0), to_light.w);
}
void main() {
    const vec2 CORNER[4] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 corner = CORNER[gl_VertexID & 3];
    int id = gl_VertexID >> 2, kind = 0;
    for (int i = 0; i < 3 && id >= uParts[i]; i++) { id -= uParts[i]; kind++; }
    uint name = hash_at(ivec2(id, kind), 0xfa11u);
    float period = kind == 3 ? mix(0.50, 1.15, unit(hash_u(name ^ 9u))) : 2.68, turns = screen.w / period + unit(name), age = fract(turns) * period;
    uint own = hash_u(name ^ uint(int(floor(turns))) * 0x9e3779b1u), more = hash_u(own), most = hash_u(more);
    float a = unit(own), b = unit(more), c = unit(most), d = unit(hash_u(most));
    vec3 down = vec3(uFall.xy, 0.0), side = vec3(-uFall.y, uFall.x, 0.0), head, tail;
    float thick, light = 1.0, broken = 1.0, shown = 1.0, glyph, amount = 0.5;
    vec4 colour = vec4(1.0);
    if (kind < 3) {
        float lane = a * LANES, born = screen.w - age;
        if (kind == 2) age *= 0.94; // drops lag behind the sheet
        vec4 now = way_at(lane, age), before = way_at(lane, max(age - SHUTTER_S, 0.0));
        broken = now.w;
        amount = water_in(lane, born) + share_of(lane);
        float fell = -now.z;
        // a strand goes apart the farther it falls, and the wind takes what is thin
        float loose = broken * (kind == 2 ? 1.0 : 0.38), out_ = (c - 0.5) * loose * (0.5 + 0.10 * fell), beside = (d - 0.5) * loose * (0.35 + 0.09 * fell);
        float outer = smoothstep(0.74, 0.98, abs(a * 2.0 - 1.0)); // the thin strands at both ends: the wind has them
        vec3 blown = vec3(wind.zw, 0.0) * age * age * (kind == 2 ? 0.055 : 0.014 + 0.05 * outer * d) * broken;
        vec3 off = down * (out_ + (kind == 0 ? -0.10 : kind == 2 ? 0.16 * broken : 0.03)) + side * beside + blown;
        head = now.xyz + off;
        tail = before.xyz + off;
        // what the sheet still is: whole and clear above, then more and more of it holes
        float hole = hole_of(broken) + (kind == 0 ? -0.10 : 0.05 * outer * broken);
        shown = smoothstep(hole, hole + 0.05, amount) * smoothstep(0.0, 0.10, age);
        shown *= step(-uFall.z + 0.02, now.z); // it is in the pool
        float clot = smoothstep(hole + 0.03, hole + 0.17, amount), rim = smoothstep(0.86, 0.98, abs(a * 2.0 - 1.0));
        float white = mix(0.07, 0.24 + 1.15 * clot * clot, broken) + 0.25 * rim;
        if (kind == 0) white = 0.10 + 0.16 * clot; // deep in the shade behind the others
        if (kind == 2) white = mix(0.5, 1.25, b);
        light = white * mix(0.55, 1.35, c);
        colour.rgb = mix(vec3(0.34, 0.52, 0.58), vec3(0.86, 0.94, 1.0), smoothstep(0.1, 0.6, white));
        thick = kind == 2 ? mix(0.014, 0.036, d * d) : kind == 0 ? mix(0.030, 0.060, b) : mix(0.014, 0.048, b * b);
        // | l ! 1 I i above; heavier ones where it is white
        uint pick = most >> 5;
        glyph = broken < 0.35 || kind == 0 ? one_of(FOUR(92, 76, 1, 92), pick)
              : kind == 2 ? one_of((pick & 4u) == 0u ? FOUR(14, 7, 7, 12) : FOUR(1, 26, 92, 14), pick) // . ' ' , ! : | .
              : one_of((pick & 12u) != 0u ? FOUR(92, 76, 1, 92) : FOUR(15, 73, 7, 76), pick); // | l ! |, now and then / i ' l
    } else { // thrown up where it lands, and where it strikes a ledge
        bool on_ledge = uStrikeCount > 0 && (id & 3) == 0;
        vec4 strike = uStrikes[on_ledge ? int(a * float(uStrikeCount)) : 0];
        float lane = a * LANES, up = mix(1.2, 4.6, b * b), turn = 6.2831853 * c;
        vec3 at = on_ledge ? strike.xyz : textureLod(uFallWays, vec2(1.0 - 0.5 / MOMENTS, lane / LANES), 0.0).xyz + down * (d - 0.35) * 0.9;
        amount = on_ledge ? 0.7 : water_in(lane, screen.w - age - 1.45) + share_of(lane);
        vec3 vel = (down * (0.55 + cos(turn)) + side * sin(turn)) * mix(0.5, 2.1, d) + vec3(0.0, 0.0, up) + vec3(wind.zw, 0.0) * 0.12;
        // a ledge throws it out and down in a fan, not up
        if (on_ledge) vel = down * mix(0.5, 2.9, d) + side * (c - 0.42) * 2.6 + vec3(0.0, 0.0, mix(-1.2, 1.3, b * b));
        head = at + vel * age - vec3(0.0, 0.0, 4.9 * age * age);
        float then = max(age - SHUTTER_S, 0.0);
        tail = at + vel * then - vec3(0.0, 0.0, 4.9 * then * then);
        shown = smoothstep(0.0, 0.05, age) * smoothstep(0.18, 0.34, amount) * step(-uFall.z, head.z);
        bool on_her = uOnHer > 0.0 && (id & 7) == 5;
        if (on_her) { // it bursts on her head and shoulders and flies off all round
            float shoulder = c > 0.4 ? 1.0 : 0.0;
            at = her.xyz - uLip + vec3(vec2(cos(turn), sin(turn)) * mix(0.08, 0.24, shoulder), mix(1.60, 1.36, shoulder));
            vel = vec3(vec2(cos(turn), sin(turn)) * mix(0.7, 2.6, d), mix(0.2, 2.1, b * b));
            amount = 0.16 + 0.35 * uOnHer;
            head = at + vel * age - vec3(0.0, 0.0, 4.9 * age * age);
            tail = at + vel * then - vec3(0.0, 0.0, 4.9 * then * then);
            shown = smoothstep(0.0, 0.03, age) * smoothstep(0.14, 0.40, amount) * step(-uFall.z, head.z);
        }
        light = mix(0.55, 1.3, b);
        thick = mix(0.012, 0.034, d * d);
        glyph = one_of((most & 4u) == 0u ? FOUR(10, 7, 14, 79) : FOUR(7, 11, 10, 12), most >> 7); // * ' . o ' + * ,
        colour.rgb = vec3(0.90, 0.96, 1.0);
    }
    head += uLip; tail += uLip;
    // it does not go through her: what comes down on her runs off round her
    vec2 beside_her = middle_of(head, tail) - her.xy;
    float from_her = length(beside_her), low = smoothstep(her.z + 1.72, her.z + 1.45, head.z) * step(her.z - 0.5, head.z) * her.w;
    vec2 push = beside_her / max(from_her, 0.01) * max(0.34 - from_her, 0.0) * low;
    head.xy += push; tail.xy += push;
    vec3 middle = 0.5 * (head + tail), to_eye = normalize(eye.xyz - middle), along = head - tail;
    float px = length(eye.xyz - middle) / screen.z;
    thick = max(thick, 2.0 * px);
    float long_ = max(length(along), thick * 2.0);
    along = length(along) > 1e-4 ? normalize(along) : vec3(0.0, 0.0, -1.0);
    vec3 across = normalize(cross(along, to_eye));
    vec3 pos = middle + across * corner.x * thick * 0.5 * 1.9 + along * corner.y * (0.5 * long_ + 0.3 * thick);
    float not_shaded = far_lit(middle + down * 0.3);
    vec3 stage = on_foam(not_shaded * mix(0.75, 1.0, broken));
    // drops throw the light on: against it they shine most
    float against = pow(max(dot(-to_eye, to_light.xyz), 0.0), 4.0);
    stage *= mix(1.0, 1.0 + 0.8 * against, not_shaded) * mix(1.75, 0.80, lit_rgb.w);
    vColour = vec4(colour.rgb * stage * light, clamp(0.35 + light, 0.0, 1.0) * (kind == 0 ? 0.6 : 0.95));
    vAt = corner * 0.5 + 0.5;
    vGlyph = glyph;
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
