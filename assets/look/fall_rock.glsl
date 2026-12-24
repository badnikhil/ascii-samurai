// the rock of the waterfall: columns of basalt, each a closed dark body with signs on it
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aOn;
layout(location = 3) in vec2 aSize;
layout(location = 4) in uint aBits;
uniform int uPass;
uniform vec3 uLip; // the middle of the edge, from the origin
out vec3 vPos;
out vec2 vOn;
flat out vec3 vNormal;
flat out vec2 vSize;
flat out uint vBits;
void main() {
    vPos = aPos + uLip; vOn = aOn; vNormal = aNormal; vSize = aSize; vBits = aBits;
    // a column stands on the bed: its mirror image begins at the surface, or a part of it would lie before the foam
    if (uMirror > 0.0) vPos.z = max(vPos.z, water_z());
    gl_Position = uPass == 1 || uPass == 2 ? to_shadow[uPass - 1] * vec4(vPos, 1.0) : mirrored_on_screen(vPos);
    // what turns its back to the camera is never seen, and costs nothing if it is not there
    if ((uPass == 0 || uPass == 4) && uMirror == 0.0 && dot(aNormal, eye.xyz - vPos) < 0.0) gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
}
#else
in vec3 vPos;
in vec2 vOn;
flat in vec3 vNormal;
flat in vec2 vSize;
flat in uint vBits;
uniform int uPass;
uniform vec3 uLip;
uniform vec4 uFall; // its way, east and north; from the pool to the lip; half the width of the lip
uniform vec2 uStream; // over the edge, m/s; how much water, 1 in dry weather
out vec4 outColour;
vec2 to_fall(vec2 xy) { vec2 off = xy - uLip.xy; return vec2(dot(off, uFall.xy), dot(off, vec2(-uFall.y, uFall.x))); }
// as lit_at, but the columns are no thicker than the step that it takes off a surface for the far map
float lit_on_rock(vec3 pos, vec3 normal) {
    vec3 at = (to_shadow[0] * vec4(pos + normal * 0.022, 1.0)).xyz * 0.5 + 0.5;
    float lit = 1.0;
    if (all(greaterThan(at, vec3(0.02))) && all(lessThan(at, vec3(0.98)))) lit = shadow_tap(uShadowNear, vec3(at.xy, at.z - 0.0006));
    at = (to_shadow[1] * vec4(pos + normal * 0.07, 1.0)).xyz * 0.5 + 0.5;
    float far = air.z > 0.0 ? textureLod(uShadowFar, vec3(at.xy, at.z - 0.0016), 0.0) : shadow_tap(uShadowFar, vec3(at.xy, at.z - 0.0016)); // the light picture: one look
    return mix(1.0, min(lit, far), has(SHADOW) ? to_light.w : 0.0);
}
float bump(float x, float half_) { return smoothstep(half_, 0.0, abs(x)); }
void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    if (uMirror > 0.0 && vPos.z < water_z() + 0.001) discard;
    if (uMirror > 0.0) { // PERF: most of the pool shows no mirror; there it is not worked out
        // vPos is the thing itself; its image lies where the eye meets the water on the way to it
        vec3 image = vec3(vPos.xy, 2.0 * water_z() - vPos.z) - eye.xyz;
        vec2 on_water = eye.xy + image.xy * ((water_z() - eye.z) / image.z);
        vec2 at = to_fall(on_water);
        if (at.x < 7.4 && pool_mirror(on_water + mod(origin.xy, 1024.0), at, from_landing(at)) <= 0.0) discard;
    }
    if (is_torn(-0.10)) discard;
    vec2 local = to_fall(vPos.xy), place = vPos.xy + mod(origin.xy, 1024.0);
    bool is_top = vSize.y == 0.0;
    float far = length(vPos - eye.xyz), px_m = far / screen.z, up_m = vPos.z - uLip.z + uFall.z;
    uint own = hash_u(vBits & 0xfffffff8u);
    float any = unit(own), other = unit(hash_u(own));
    // where the water keeps it wet: beside and behind the sheet, and in the spray round its foot
    float beside = abs(local.y) - uFall.w, spray = exp(-0.10 * dot(vPos - uLip + vec3(-uFall.xy * 2.0, uFall.z), vPos - uLip + vec3(-uFall.xy * 2.0, uFall.z)));
    float patches = rough_at(vec2(dot(place, vec2(0.8, 0.6)), vPos.z * 0.45), 6.5);
    float wet = clamp(max(smoothstep(1.7, 0.5, beside + 1.5 * (patches - 0.5)), 1.4 * spray), 0.0, 1.0);
    wet = max(wet, smoothstep(0.35, 0.05, up_m));
    float broad = rough_at(place + 0.6 * vPos.z, 31.0); // whole parts of the face are darker
    // it broke across, too: every drum of a column has a colour of its own
    float drum_m = mix(0.55, 1.15, any), down = is_top ? 0.0 : vOn.y + 0.31 * any, drum = floor(down / drum_m), in_drum = down - drum * drum_m;
    float tone = 0.62 + 0.55 * unit(hash_u(own ^ uint(int(drum) * 77 + 5))) + 0.35 * (patches - 0.5);
    vec3 paint = mix(vec3(0.118, 0.126, 0.146), vec3(0.168, 0.140, 0.112), smoothstep(0.62, 0.95, other)) * tone * (0.55 + 0.9 * broad);
    if (uMirror > 0.0) { // only pieces of it are seen, dim and torn: one lot of signs, and no look at the shadows
        vec2 on = is_top ? place : vec2(vOn.x + 7.3 * any, -vOn.y);
        vec2 mark = signs_on(on, px_m, vec2(0.066, 0.052) * coarse_at(px_m), vec2(0.0, 1.0), 0.6, 0.85, 73u, FOUR(40, 3, 73, 92)); // H # i |
        vec3 dim = paint * mix(shade_rgb.rgb * 1.6, less_orange(lit_rgb.rgb), 0.55) * mix(0.18, 0.5 + 0.7 * mark.y, mark.x) * smoothstep(-0.01, 0.05, is_top ? 1.0 : min(vOn.x, vSize.x - vOn.x));
        outColour = vec4((BLACK + mix(luminance(dim) * vec3(0.62, 0.98, 1.70), dim, mix(0.3, 1.0, lit_rgb.w))) * in_water(), 1.0);
        return;
    }
    vec3 normal = vNormal;
    float lit = lit_on_rock(vPos, normal);
    vec3 stage = less_orange(stage_with(lit, vPos, normal));
    // the open sky lights the shaded wall, most what looks up
    stage += (0.75 * shade_rgb.rgb + 0.10 * luminance(shade_rgb.rgb)) * (0.8 + 1.4 * max(normal.z, 0.0)) * lit_rgb.w;
    float gain = mix(2.3, 0.80, lit_rgb.w);
    vec2 cell = vec2(0.056, 0.074) * coarse_at(px_m), worn, rim = vec2(0.0);
    float edge, open_ = 1.0, line;
    if (is_top) {
        vec2 seen = vec2(dot(place, right.xy), dot(place, normalize(fwd.xy)));
        worn = signs_on(seen, px_m, cell, vec2(0.92, 0.39), 2.6, 0.86, 71u, FOUR(6, 32, 5, 24)); // & @ % 8
        if (vOn.y < 0.075) rim = signs_on(vOn, px_m, vec2(0.066, 0.036) * coarse_at(px_m), vec2(1.0, 0.0), 0.0, 1.0, 72u, FOUR(29, 13, 29, 29)); // = - = =
        edge = vOn.y;
        line = smoothstep(0.075, 0.05, edge);
    } else {
        vec2 on = vec2(vOn.x + 7.3 * any, -vOn.y);
        worn = signs_on(on, px_m, cell.yx * vec2(1.0, 0.8), vec2(0.0, 1.0), 0.55, 0.88, 73u, (own & 1u) == 0u ? FOUR(40, 3, 73, 92) : FOUR(5, 40, 1, 57)); // H # i | and % H ! Y
        edge = min(vOn.x, vSize.x - vOn.x);
        if (vOn.y < 0.070) rim = signs_on(vec2(on.y, on.x), px_m, vec2(0.036, 0.062) * coarse_at(px_m), vec2(0.0, 1.0), 0.0, 1.0, 74u, FOUR(29, 13, 29, 29));
        line = smoothstep(0.070, 0.045, vOn.y); // the lip of the break catches the light
        float joint = bump(in_drum, 0.030) * step(0.5, drum + any), under = smoothstep(0.03, 0.10, in_drum) * smoothstep(0.17, 0.10, in_drum);
        open_ = (1.0 - 0.85 * joint) * (1.0 + 0.30 * under) * mix(0.25, 1.0, smoothstep(0.0, 0.055, edge));
        open_ *= mix(0.30, 1.0, smoothstep(0.0, 0.55, vSize.y - vOn.y)); // at its foot others hide the sky
    }
    // moss where it is damp and no stream takes it away, on what looks up
    float damp = smoothstep(4.5, 0.5, beside) * smoothstep(-0.2, 0.9, beside), green = rough_at(place * vec2(1.0, 1.0) + vPos.z * 0.7, 3.3);
    float moss = smoothstep(0.54, 0.68, green + (is_top ? 0.12 : -0.10 + 0.20 * smoothstep(0.5, 0.0, vOn.y)) + 0.10 * damp) * smoothstep(0.1, 0.8, up_m) * (1.0 - smoothstep(0.2, -0.3, beside));
    paint = mix(paint, mix(vec3(0.078, 0.118, 0.036), vec3(0.040, 0.082, 0.040), other), 0.80 * moss);
    paint *= mix(1.0, 0.40, wet * (1.0 - moss));
    float seen_ = mix(mix(0.16, 0.42 + 0.75 * worn.y, worn.x), mix(0.14, 1.75, rim.x), line);
    vec3 seen = paint * (stage + 0.04) * seen_ * open_ * gain * (is_top ? 1.25 : 1.0);
    // wet rock shines: the sky in it, and the sun where a face throws it into the eye
    if (wet > 0.03) {
    vec3 way = normalize(vPos - eye.xyz), back = reflect(way, normalize(normal + 0.25 * vec3(worn.y - 0.5, patches - 0.5, 0.0)));
    float glint = pow(max(dot(back, to_light.xyz), 0.0), 14.0) * lit * to_light.w, sky_in = 0.05 + 0.4 * pow(1.0 + min(dot(way, normal), 0.0), 3.0);
    float trickle = air.z > 0.0 ? 0.3 : smoothstep(0.52, 0.60, rough_at(vec2(dot(place, right.xy) * 2.2, vPos.z * 0.30 + 0.55 * screen.w), 4.1));
    seen += wet * (1.0 - 0.6 * moss) * worn.x * open_ * (less_orange(lit_rgb.rgb) * (0.55 * glint + 0.10 * trickle * lit) + sky_colour(vec3(back.xy, abs(back.z))) * sky_in * 0.35) * mix(1.6, 1.0, lit_rgb.w);
    }
    // thin threads of water find their way down some of the faces
    if (!is_top && (own & 15u) < 3u && beside > -0.2 && beside < 5.5 && normal.z < 0.3) {
        vec2 thread_at = vec2((vOn.x - vSize.x * (0.35 + 0.3 * other)) / 0.055 + 0.6 * sin(vOn.y * 3.0 + 9.0 * any) + 0.5, (vOn.y - 1.7 * screen.w) / 0.21 + 40.0 * any);
        uint drop = hash_u(uint(int(floor(thread_at.y)) + 90000));
        float ink = thread_at.x > 0.0 && thread_at.x < 1.0 ? smoothstep(0.10, 0.44, textureLod(uGlyphs, vec3(thread_at.x, fract(thread_at.y), one_of(FOUR(92, 1, 76, 26), drop)), max(log2(24.0 * px_m / 0.055), 0.0)).r) : 0.0; // | ! l :
        seen += ink * mix(0.15, 1.0, unit(hash_u(drop))) * on_foam(lit) * vec3(0.24, 0.31, 0.34) * mix(1.6, 0.8, lit_rgb.w);
    }
    // the stream runs over the topmost ones to the edge; one sees them through it
    float in_stream = is_top && local.x < 0.7 && up_m > uFall.z - 0.4 ? smoothstep(uFall.w + 0.1, uFall.w - 0.35, abs(local.y) + 0.7 * (patches - 0.5)) : 0.0;
    if (in_stream > 0.0) {
        vec2 on = vec2(local.x - uStream.x * screen.w, local.y);
        float drawn = 0.6 * rough_at(on * vec2(0.35, 2.2), 7.0) + 0.4 * rough_at(on * vec2(0.6, 3.1) + 3.0, 5.0);
        vec2 mark = signs_on(on, px_m, vec2(0.100, 0.055) * coarse_at(px_m), vec2(1.0, 0.0), 0.25, 0.9, 75u, FOUR(94, 29, 13, 94));
        vec3 light = less_orange(stage_with(lit, vPos, vec3(0.0, 0.0, 1.0))) * mix(3.0, 1.0, lit_rgb.w);
        float bright = smoothstep(0.50, 0.60, drawn + 0.10 * smoothstep(-0.5, 0.3, local.x));
        vec3 water = seen * vec3(0.55, 0.75, 0.80) + vec3(0.010, 0.030, 0.036) * light;
        water += mark.x * (0.35 + 0.8 * mark.y) * light * mix(vec3(0.06, 0.12, 0.14), vec3(0.55, 0.64, 0.68), bright);
        seen = mix(seen, water, in_stream);
    }
    seen = mix(mix(luminance(seen) * vec3(0.62, 0.98, 1.70), seen, 0.30), seen, lit_rgb.w); // little colour by the moon
    outColour = vec4((BLACK + seen) * in_water(), 1.0);
}
#endif
