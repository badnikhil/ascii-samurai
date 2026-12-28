// Lumps of the slab that has slid off a roof: blocks with corners knocked off, closed by the signs of snow.
#ifdef VERTEX
layout(location = 0) in vec4 aAt;   // w: how far it has turned over, rad
layout(location = 1) in vec4 aHalf; // along the eaves, the way it goes, thick; w: a number of its own
layout(location = 2) in vec2 aWay;  // unit, level: the way it goes
out vec3 vPos;
out vec2 vOn; // metres on its side
flat out vec3 vNormal;
flat out uint vSeed;
vec3 turned(vec3 on) {
    float aside = 1.3 * (fract(aHalf.w * 7.0) - 0.5); // none lies quite square to the eaves
    vec2 way = aWay * cos(aside) + vec2(-aWay.y, aWay.x) * sin(aside);
    vec3 ahead = vec3(way, 0.0) * cos(aAt.w) + vec3(0.0, 0.0, sin(aAt.w)), left_ = vec3(-way.y, way.x, 0.0);
    return left_ * on.x + ahead * on.y + cross(left_, ahead) * -on.z;
}
void main() {
    const vec2 CORNER[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    int side = gl_VertexID / 6, axis = side / 2;
    vec2 at = CORNER[gl_VertexID % 6];
    float out_ = (side & 1) == 0 ? 1.0 : -1.0;
    vec3 corner = axis == 0 ? vec3(out_, at) : axis == 1 ? vec3(at.x, out_, at.y) : vec3(at, out_);
    ivec3 which = ivec3(corner * 0.5 + 0.75);
    uint own = hash_u(uint(aHalf.w * 65535.0) + uint(which.x + 2 * which.y + 4 * which.z) * 977u);
    vec3 on = corner * aHalf.xyz * (0.42 + 0.78 * vec3(chance(own, 0u), chance(own, 8u), chance(own, 16u)));
    vPos = aAt.xyz + turned(on);
    vNormal = turned(axis == 0 ? vec3(out_, 0.0, 0.0) : axis == 1 ? vec3(0.0, out_, 0.0) : vec3(0.0, 0.0, out_));
    vOn = axis == 0 ? on.yz : axis == 1 ? on.xz : on.xy;
    vSeed = own + uint(side);
    gl_Position = to_screen * vec4(vPos, 1.0);
}
#else
in vec3 vPos;
in vec2 vOn;
flat in vec3 vNormal;
flat in uint vSeed;
out vec4 outColour;
void main() {
    float px_per_m = screen.z / max(dot(vPos - eye.xyz, fwd.xyz), 0.1);
    vec2 step_m = vec2(0.040, 0.062) * exp2(max(ceil(log2(9.0 / (0.062 * px_per_m))), 0.0));
    vec2 at = vOn / step_m, cell = floor(at);
    uint own = hash_at(ivec2(cell), 41u);
    vec3 normal = normalize(vNormal);
    float ink = ink_at(snow_sign(own), vec2(fract(at.x), 1.0 - fract(at.y)));
    vec3 light = 2.2 * snow_light(stage_of(vPos + vec3(0.0, 0.0, 0.3), vec3(0.0, 0.0, 1.0)), 1.0, normalize(normal + vec3(0.0, 0.0, 0.9)));
    light = mix(vec3(luminance(light)), light, 0.55); // broken snow is whiter than what lies in the shade
    outColour = vec4(snow_seen(light, vec2(ink, chance(own, 8u))) * world_left(), 1.0);
}
#endif
