// Grass as fur: short strokes, all about as long and as thick on the screen, with black between them.
// Neighbours lean nearly the same way, whole patches swirl, and the wind bends the patches further.
#ifdef VERTEX
layout(location = 0) in vec2 aTile;
uniform int uStrokes; // on a tile
uniform float uLong;  // of a stroke, metres
out vec2 vAt;         // from the middle of the stroke, in halves of its breadth
flat out float vReach, vBow, vGlyph;
flat out vec3 vColour;
const float TILE_M = 2.0;

// the way the fur is combed: a slow swirl over the land
vec2 combed(vec2 at) {
    vec2 bent = at + 1.1 * sin(at.yx * 0.71 + vec2(0.0, 2.0));
    float turn = 2.4 * sin(bent.x * 0.62 + 1.3 * sin(bent.y * 0.47)) + 1.9 * sin(bent.y * 0.81 + 0.7 * sin(bent.x * 0.93));
    return vec2(cos(turn), sin(turn)) * (0.21 + 0.10 * sin(at.x * 0.9 - at.y * 0.6));
}
// 0..1 in patches of a few metres
float patches(vec2 at, float per_m) {
    at *= per_m;
    return 0.5 + 0.25 * sin(at.x + 1.7 * sin(at.y * 0.63)) + 0.25 * sin(at.y * 1.27 + 1.4 * sin(at.x * 0.77));
}
void main() {
    int corner = gl_VertexID % 6;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vAt = vec2(0.0); vReach = vBow = vGlyph = 0.0; vColour = vec3(0.0);
    uint seed = hash_at(ivec2(aTile), 1000u + uint(gl_VertexID / 6));
    uint more = hash_u(seed), most = hash_u(more);
    vec2 xy = aTile - origin.xy + TILE_M * vec2(unit(seed), unit(more)), at = xy + origin.xy;

    vec2 near_uv = (xy - awake.xy) / awake.zw;
    bool is_near = all(greaterThan(near_uv, vec2(0.002))) && all(lessThan(near_uv, vec2(0.998)));
    // of a cell close by, not always its own: the fields end in tufts and not along the cells' edges
    vec2 aside = (vec2(unit(hash_u(seed ^ 0x31u)), unit(hash_u(seed ^ 0x32u))) - 0.5) * 0.6;
    vec4 tuft = is_near ? texture(uTuftNear, near_uv + aside / awake.zw) : texture(uTuftMap, (xy + aside - map.xy) / map.zw);
    if (unit(most) > tuft.r * 3.0 || tuft.g < 0.012 || pond_at(xy) < 1.02) return;

    vec2 lean;
    if (is_near) {
        lean = texture(uLean, near_uv).xy * 2.0; // LOOK_LEAN_MAX_RAD
    } else {
        vec2 blow = wind_at(xy);
        lean = blow / max(length(blow), 0.01) * lean_of_wind(length(blow) * 0.62);
    }
    float gust = clamp(gust_at(xy), -0.8, 1.6);
    float turn = unit(seed ^ 0x55u) * 6.2831853;
    lean = combed(at) + lean * 1.3 + gusts.xy * max(gust, 0.0) * 0.85 + 0.42 * unit(more ^ 0x77u) * vec2(cos(turn), sin(turn));

    // tall grass is strokes over one another
    float storeys = clamp(floor(tuft.g * 2.55 / uLong * 0.8), 1.0, 4.0);
    float storey = floor(unit(hash_u(most)) * storeys);
    vec3 way = normalize(vec3(lean, 1.0));
    vec3 root = vec3(xy, height_at(xy)) + way * uLong * 0.75 * storey;

    vec4 foot = to_screen * vec4(root, 1.0), tip = to_screen * vec4(root + way * 0.1, 1.0);
    vec2 up_ = (tip.xy / tip.w - foot.xy / foot.w) * screen.xy;
    up_ = up_ / max(length(up_), 1e-4);
    vec2 side = vec2(up_.y, -up_.x);
    float px_per_m = screen.z / foot.w;
    float thick = max(0.0068 * px_per_m, 0.9); // half of it, pixels
    float half_long = 0.5 * uLong * px_per_m * (0.82 + 0.36 * unit(hash_u(seed ^ 0x99u)));

    // flowers lie in it: small, few, in drifts
    // some half a yard wide, a `*` or two and an `o`
    float kind = unit(hash_u(seed ^ 0x1234u)), group = unit(hash_at(ivec2(floor(at / 0.45)), 7u));
    bool is_flower = has(FLOWERS) && storey == storeys - 1.0 && kind < (group < 0.05 + 0.05 * patches(at + 31.0, 0.7) ? 0.075 : 0.0012);
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 c = CORNER[corner], off;
    if (is_flower) {
        vGlyph = (more >> 9 & 7u) > 2u ? 10.0 : 79.0;
        vAt = vec2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5);
        off = c * vec2(0.40, 0.66) * uLong * px_per_m;
    } else {
        vReach = half_long / thick;
        vBow = (unit(hash_u(seed ^ 0x77u)) - 0.5) * 2.4;
        vAt = c * vec2(2.6, vReach + 1.5);
        off = (side * vAt.x + up_ * vAt.y) * thick + up_ * half_long;
    }
    gl_Position = foot;
    gl_Position.xy += off * 2.0 / screen.xy * foot.w;
    if (is_flower) gl_Position.z -= nearer_z(0.12, foot.w); // on the strokes, not among them

    // the colour is the patch's, not the stroke's
    float hue = patches(at, 0.55) + 0.16 * (unit(seed ^ 0xabcu) - 0.5);
    vec3 colour = hue < 0.42 ? vec3(0.020, 0.150, 0.092) : hue < 0.70 ? vec3(0.026, 0.165, 0.074) : vec3(0.042, 0.200, 0.080);
    if (patches(at + 57.0, 0.83) + 0.12 * unit(seed ^ 0xabdu) > 1.03) colour = vec3(0.150, 0.215, 0.058);
    if (is_flower) colour = vec3(0.95, 1.05, 1.10);
    float value = is_flower ? 1.0 : (more & 3u) == 0u ? 0.30 : (more & 3u) == 1u ? 1.5 : 0.85;
    value *= mix(0.62, 1.0, (storey + 1.0) / storeys) * (1.0 + 0.45 * clamp(gust, -0.6, 1.4));
    vec3 up_way = vec3(0.0, 0.0, 1.0);
    vColour = colour * value * stage_of(root, up_way);
}
#else
in vec2 vAt;
flat in float vReach, vBow, vGlyph;
flat in vec3 vColour;
out vec4 outColour;
void main() {
    float letter = ink_at(vGlyph, vAt);
    float along = clamp(vAt.y, -vReach, vReach), share = vReach > 0.0 ? along / vReach : 0.0;
    float off = length(vec2(vAt.x - vBow * (share * share - 0.5), vAt.y - along));
    float soft = max(fwidth(vAt.x), 0.05);
    float ink = vGlyph > 0.0 ? letter : smoothstep(1.0 + soft, 1.0 - soft, off);
    if (ink < 0.1) discard;
    outColour = vec4(vColour, ink);
}
#endif
