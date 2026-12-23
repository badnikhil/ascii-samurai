// blades: chains of three strokes in space, dark at the foot, bright at the tip, bent by the wind
#ifdef VERTEX
layout(location = 0) in vec2 aTile;
uniform int uPass, uBlades;
uniform float uWide;
uniform vec2 uThin; // from this blade on they are the ones that fade out, between these distances
out vec2 vAt;
out vec3 vColour;
flat out float vGlyph;
const int PARTS = 3;
const float TILE_M = 2.0;
void main() {
    int blade = gl_VertexID / (PARTS * 6), part = gl_VertexID / 6 % PARTS, corner = gl_VertexID % 6;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vColour = vec3(0.0); vGlyph = 0.0;
    uint seed = hash_at(ivec2(aTile), 1000u + uint(blade));
    uint more = hash_u(seed), most = hash_u(more);
    vec2 xy = aTile - origin.xy + TILE_M * vec2(unit(seed), unit(more));
    vec2 near_uv = (xy - awake.xy) / awake.zw;
    bool is_near = all(greaterThan(near_uv, vec2(0.002))) && all(lessThan(near_uv, vec2(0.998)));
    // of a cell close by, not always its own: the fields end in tufts and not along the cells' edges
    vec2 aside = (vec2(unit(hash_u(seed ^ 0x31u)), unit(hash_u(seed ^ 0x32u))) - 0.5) * 0.6;
    vec4 tuft = is_near ? texture(uTuftNear, near_uv + aside / awake.zw) : texture(uTuftMap, (xy + aside - map.xy) / map.zw);
    float pick = unit(most);
    if (pick > tuft.r * 1.05 || tuft.g < 0.012) return;
    vec3 root = vec3(xy, height_at(xy));
    float far = length(root - eye.xyz);
    float share = float(blade) / float(uBlades);
    float grown = 1.0 - smoothstep(0.7, 1.0, share + smoothstep(uThin.x, uThin.y, far) * 0.75);
    if (grown <= 0.0 || far < 0.9) return;
    float tall = tuft.g * 2.55 * mix(0.55, 1.12, unit(hash_u(most))) * mix(0.35, 1.0, grown);

    vec2 lean, lies = vec2(0.0);
    vec2 blow = wind_at(xy);
    if (is_near) {
        vec4 sway = texture(uLean, near_uv);
        lean = sway.xy; lies = sway.zw;
    } else {
        float mps = length(blow) * 0.62;
        lean = blow / max(length(blow), 0.01) * lean_of_wind(mps);
    }
    float turn = unit(seed ^ 0x55u) * 6.2831853;
    vec2 own = vec2(cos(turn), sin(turn)) * mix(0.10, 0.48, unit(more ^ 0x77u));
    vec2 bend = lean * 1.25 + own;
    float flat_ = pick < tuft.a * tuft.r ? 1.0 : 0.0;
    if (flat_ > 0.0) bend = lies * 1.35 + own * 0.6;
    float angle = min(length(bend), 1.5);
    vec2 dir = length(bend) > 0.001 ? normalize(bend) : vec2(1.0, 0.0);

    vec3 a = root, way = vec3(0.0, 0.0, 1.0);
    float seg = tall / float(PARTS);
    for (int i = 0; i <= part; i++) {
        float tilt = angle * (0.35 + 0.65 * float(i + 1) / float(PARTS)) * (flat_ > 0.0 ? 1.0 : 1.15);
        way = vec3(dir * sin(tilt), cos(tilt));
        if (i < part) a += way * seg;
    }
    vec3 look = normalize(uPass == 0 ? eye.xyz - a : to_light.xyz);
    vec3 side = normalize(cross(way, look));
    float px = far / screen.z;
    float wide = max(0.0095 * (0.8 + 0.5 * tall) * (1.15 - 0.22 * float(part)), 2.4 * px) * uWide;
    if (uPass != 0) wide = 0.012;
    bool is_tip = part == PARTS - 1;
    // the white heads of the tall grass, and what is a flower in the turf
    float head = unit(hash_u(seed ^ 0x1234u));
    // they stand in drifts
    vec2 drift_at = (xy + origin.xy) / 6.0;
    float drift = 0.5 + 0.25 * sin(drift_at.x * 1.9 + 1.3 * sin(drift_at.y * 1.1)) + 0.25 * sin(drift_at.y * 2.3 + 1.7 * sin(drift_at.x * 0.7));
    bool is_head = has(FLOWERS) && is_tip && head < 0.055 * pow(drift, 5.0) + 0.002 && uPass == 0;

    const vec2 CORNER[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
    vec2 c = CORNER[corner];
    vec3 pos = a + way * seg * (c.y * 1.12 - 0.06) + side * c.x * wide;
    vAt = vec2(c.x * 0.5 + 0.5, 1.0 - c.y);
    vGlyph = 92.0;
    if (is_head) {
        float r = min(max(0.014, 3.4 * px), 9.0 * px);
        pos = a + way * seg + (side * c.x + cross(look, side) * (c.y * 2.0 - 1.0)) * r;
        vGlyph = (more & 3u) == 0u ? 10.0 : 79.0;
    }
    gl_Position = (uPass == 0 ? to_screen : to_shadow[uPass - 1]) * vec4(pos, 1.0);
    if (uPass != 0) return;

    float along = (float(part) + c.y) / float(PARTS);
    vec3 young = vec3(0.125, 0.235, 0.030), dry = vec3(0.40, 0.33, 0.085), deep = vec3(0.032, 0.090, 0.026);
    float hue = unit(seed ^ 0xabcu);
    float field = unit(hash_at(ivec2(floor((xy + origin.xy) / 2.5)), 9u));
    vec3 colour = mix(deep, young, smoothstep(0.1, 0.8, hue * 0.7 + field * 0.3));
    colour = mix(colour, dry, smoothstep(0.80, 0.98, hue * 0.72 + tuft.g * 0.34));
    float lit = lit_at(a + vec3(0.0, 0.0, 0.05), vec3(0.0, 0.0, 1.0));
    float open = contact_at(a, vec3(0.0, 0.0, 1.0));
    // a bent blade shows its broad side to the sky, and light shines through it from behind
    // and it is the gust that shows, not the wind: in a gale all lie flat, yet one band runs brighter
    float gust = smoothstep(0.80, 1.35, length(blow) / max(length(wind.zw), 0.5));
    float sheen = 0.34 + 1.45 * smoothstep(0.15, 1.05, length(lean)) * mix(0.35, 1.25, gust);
    float through = 0.5 * pow(max(dot(normalize(a - eye.xyz), to_light.xyz), 0.0), 3.0);
    float up_ = max(to_light.z, 0.12);
    vec3 light = direct.rgb * lit * (0.35 + 0.65 * up_) * (sheen + through) + sky.rgb * (0.45 + 0.4 * sheen);
    float height_light = mix(0.03, 1.0, along * along) * mix(0.35, 1.0, open);
    vec3 seen = colour * light * height_light * 1.9;
    if (is_tip) seen += vec3(0.75, 0.85, 0.45) * direct.rgb * lit * pow(sheen * 0.62, 4.0) * along * 0.42;
    if (is_head) seen = (tuft.g > 0.12 ? vec3(0.95, 0.93, 0.80) : hue < 0.5 ? vec3(0.95, 0.75, 0.25) : vec3(0.85, 0.86, 0.95))
                        * (direct.rgb * lit * 0.9 + sky.rgb);
    if (flat_ > 0.0) seen *= 0.55;
    vColour = haze(seen, a);
}
#else
in vec2 vAt;
in vec3 vColour;
flat in float vGlyph;
uniform int uPass;
out vec4 outColour;
void main() {
    if (uPass != 0) { outColour = vec4(1.0); return; }
    float ink = ink_at(vGlyph, vAt);
    if (ink < 0.12) discard;
    outColour = vec4(vColour, ink);
}
#endif
