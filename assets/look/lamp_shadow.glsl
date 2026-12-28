// what a lamp sees, one way at a time: only how far away it is
#ifdef VERTEX
uniform vec3 uFrom; // where the mesh lies
uniform int uLight, uFace; // uFace below 0: through a door
#ifdef VILLAGE
layout(location = 0) in vec3 aCorner[4]; // a VillageFace, or the part that is left of one
layout(location = 5) in uvec4 aKind;
layout(location = 7) in vec4 aAbovePart;
layout(location = 8) in vec4 aBelowPart;
flat out int vDoor; // 1 + its number in Screens; 0: something else
out vec2 vOnDoor;
const int stuff = 0;
vec3 place() {
    vec2 part[4] = vec2[](aAbovePart.xy, aAbovePart.zw, aBelowPart.xy, aBelowPart.zw), share = part[int[](0, 1, 2, 2, 1, 3)[gl_VertexID % 6]];
    bool is_back = aKind.x == 24u; // FACE_SHOJI_BACK
    vDoor = aKind.x == 23u || is_back ? int(aKind.w) : 0;
    vOnDoor = vDoor == 0 ? vec2(0.0) : vec2(share.x, is_back ? 1.0 - share.y : share.y) * screen_door[vDoor - 1].xy;
    if (aKind.x == 19u || aKind.x == 21u) return vec3(0.0, 0.0, -1000.0); // the paper of a lantern: the light comes from in it
    return mix(mix(aCorner[0], aCorner[1], share.x), mix(aCorner[2], aCorner[3], share.x), share.y) + uFrom;
}
#else
layout(location = 0) in vec3 aPos;
layout(location = 3) in uint aStuff;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
int stuff = int(aStuff);
vec3 place() { return is_thing(stuff) ? swung(aPos + uFrom, aPart) : carried(aPos, aPart, aShare); }
#endif
void main() {
    vec3 pos = place();
    vec3 seen = uFace < 0 ? on_door(uLight, pos) : on_face(pos - lamp_now[uLight].xyz, uFace) / vec3(LAMP_WIDER, LAMP_WIDER, 1.0);
    gl_Position = lamp_clip(seen, uFace < 0 ? lamp_door[uLight].z : LAMP_NEAR_M);
    if (lets_light_through(stuff)) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // or a lantern would shade all round it
}
#else
#ifdef VILLAGE
flat in int vDoor;
in vec2 vOnDoor;
#endif
uniform float uThere; // below 1 it is a sieve with so much left, which the soft edges make into a paler shadow
void main() {
#ifdef VILLAGE
    if (vDoor > 0 && is_through(vDoor - 1, vOnDoor)) discard;
#endif
    ivec2 at = ivec2(gl_FragCoord.xy) & 3;
    int odd = at.x ^ at.y, own = (odd & 1) << 3 | (at.y & 1) << 2 | (odd & 2) | at.y >> 1; // 0 to 15, neighbours far apart
    if ((float(own) + 0.5) / 16.0 > uThere) discard;
}
#endif
