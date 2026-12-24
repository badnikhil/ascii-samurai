// The water of the pool, from the foot of the fall to where the stream leaves it: churned white and green under the fall,
// farther out dark and deep, with torn pieces of a mirror in the calm of its bays. Drawn over what wild_land.glsl and the
// mirror images have laid there; at the sill it goes over into the river that the land draws.
#ifdef VERTEX
uniform vec3 uLip;
uniform vec4 uFall;
out vec3 vPos;
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-2.6, -7), vec2(10.6, -7), vec2(10.6, 7), vec2(-2.6, -7), vec2(10.6, 7), vec2(-2.6, 7));
    vec2 local = CORNER[gl_VertexID % 6];
    vPos = uLip + vec3(uFall.xy * local.x + vec2(-uFall.y, uFall.x) * local.y, -uFall.z);
    gl_Position = to_screen * vec4(vPos, 1.0);
    gl_Position.z -= nearer_z(0.03, gl_Position.w); // over the mirror images, which lie in this plane too
}
#else
in vec3 vPos;
uniform vec3 uLip;
uniform vec4 uFall;
uniform vec2 uStream;
out vec4 outColour;
void main() {
    vec2 off = vPos.xy - uLip.xy, place = vPos.xy + mod(origin.xy, 1024.0);
    vec2 local = vec2(dot(off, uFall.xy), dot(off, vec2(-uFall.y, uFall.x)));
    float rough_ = rough_at(place, 4.6), t = screen.w, deep = vPos.z - height_at(vPos.xy) + 0.10 * (rough_ - 0.5);
    if (deep < 0.0) discard;
    vec3 way = vPos - eye.xyz;
    float far = length(way), px_m = far / screen.z;
    way /= far;
    // out from the line on which the water comes down
    vec2 from = vec2(local.x - 1.7, sign(local.y) * max(abs(local.y) - 2.0, 0.0));
    float r = length(from), turn = atan(from.y, from.x) + 0.12 * local.y, churn = exp(-r * r / 3.2);
    // what runs away from there: long threads, and waves whose crests no two are alike
    float threads_ = 0.55 * rough_at(vec2(turn * 1.7 + 0.041 * t, (r - 0.62 * t) * 0.55), 5.0) + 0.45 * rough_at(vec2(turn * 3.1 + 7.0, (r - 0.80 * t) * 0.8), 5.0);
    float bent = rough_at(place + vec2(0.11, -0.07) * t, 9.0), phase = r / 0.52 + 2.2 * bent - 1.7 * t;
    float set_ = rough_at(vec2(floor(phase) * 0.77, turn * 0.8), 5.0), crest = pow(0.5 + 0.5 * sin(6.2831853 * phase), 3.0) * smoothstep(0.25, 0.65, set_);
    crest *= exp(-0.24 * r) * smoothstep(0.3, 1.2, r);
    crest = max(crest, 0.8 * ring_round_her(vPos.xy, vPos.z));
    // to the river: over the sill, two metres of one in the other
    float out_ = smoothstep(6.0, 9.2, local.x + 1.3 * (rough_at(place, 2.9) - 0.5) + 0.06 * local.y * local.y);
    vec2 flow = normalize(mix(from / max(r, 0.1), uFall.xy * 0.0 + vec2(1.0, 0.0), smoothstep(4.5, 7.0, local.x)) + 1e-4);
    float run = rough_at(vec2(local.y * 2.4, (local.x - 0.85 * t) * 0.5), 5.0);
    threads_ = mix(threads_, run, smoothstep(4.5, 7.5, local.x));
    float sill = 7.2 - 0.09 * local.y * local.y + 0.5 * (bent - 0.5), over = exp(-pow((local.x - sill) / 0.30, 2.0)) * smoothstep(2.3, 1.5, abs(local.y));

    float lit = lit_at(vPos, vec3(0.0, 0.0, 1.0));
    vec3 light = on_foam(lit) * mix(1.6, 0.85, lit_rgb.w), above = sky_colour(reflect(way, vec3(0.0, 0.0, 1.0)));
    vec3 heaven = mix(above / max(luminance(above), 1e-3), vec3(0.50, 1.12, 1.06), 0.72) * mix(0.030, 0.060, direct.w); // the green of the water over the blue of the sky
    float milk = clamp(churn * (0.35 + 1.3 * threads_) + 0.35 * exp(-0.55 * r) * smoothstep(0.40, 0.75, threads_), 0.0, 1.0);
    vec3 body = mix(vec3(0.0050, 0.0200, 0.0215) + 0.10 * heaven, vec3(0.085, 0.200, 0.190), milk) * mix(vec3(1.0), light, 0.35 + 0.65 * milk) * (0.6 + 0.8 * threads_);
    body += above * (0.02 + 0.98 * pow(1.0 - max(-way.z, 0.0), 5.0)) * 0.6;
    // signs: along the crests, and with the stream at the sill
    vec2 across = normalize(vec2(-flow.y, flow.x)), dir = mix(across, flow, smoothstep(5.0, 7.0, local.x));
    dir = normalize(uFall.xy * dir.x + vec2(-uFall.y, uFall.x) * dir.y);
    vec2 mark = signs_on(place, px_m, vec2(0.092, 0.058) * coarse_at(px_m), dir, 0.5, 0.92, 81u, churn > 0.45 ? FOUR(79, 94, 14, 67) : FOUR(94, 29, 13, 94)); // o ~ . c, ~ = - ~
    float bright = max(max(crest, smoothstep(0.50, 0.68, threads_) * (0.25 + 0.75 * max(churn, smoothstep(5.0, 7.5, local.x)))), over * smoothstep(0.30, 0.55, run + 0.2 * mark.y));
    vec3 ink = mix(body * 1.7 + heaven * mix(0.20, 0.55, threads_ * threads_ + 0.5 * smoothstep(5.0, 8.0, local.x)), vec3(0.50, 0.64, 0.66) * light, clamp(bright, 0.0, 1.0));
    float share = sun_share(way, 0.035), spark = sun_spark(share, mark.y, crest + 0.5 * threads_);
    vec3 seen = mix(body, ink * (0.6 + 0.7 * mark.y), mark.x) + sun_on_water() * lit * share * (0.03 + 1.2 * spark * mark.x);
    // the mirror lies whole only between the waves and away from the fall, in pieces longer across than deep
    vec2 seen_at = vec2(dot(place, right.xy), dot(place, normalize(fwd.xy)));
    float piece = 0.6 * rough_at(seen_at * vec2(0.45, 2.1) + vec2(0.05, 0.10) * t, 6.0) + 0.4 * rough_at(seen_at * vec2(0.9, 4.7) - vec2(0.07, 0.16) * t, 6.0);
    float calm = smoothstep(1.6, 4.2, r) * (1.0 - smoothstep(5.0, 6.6, local.x)), lens = smoothstep(0.42, 0.52, piece - 0.25 * crest) * calm;
    float cover = mix(0.96, 0.30, lens) * mix(0.55, 1.0, smoothstep(0.0, 0.22, deep));
    outColour = vec4(seen, max(cover, 0.9 * mark.x * bright) * (1.0 - smoothstep(0.30, 0.75, out_ + 0.35 * (mark.y - 0.5) * step(0.4, mark.x))));
}
#endif
