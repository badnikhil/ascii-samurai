// what a lamp sees, one way at a time: only how far away it is
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 3) in uint aStuff;
layout(location = 5) in uint aPart;
layout(location = 6) in float aShare;
uniform vec3 uFrom; // where the mesh lies
uniform int uLight, uFace; // uFace below 0: through a door
void main() {
    int stuff = int(aStuff);
    vec3 pos = is_thing(stuff) ? swung(aPos + uFrom, aPart) : carried(aPos, aPart, aShare);
    vec3 seen = uFace < 0 ? on_door(uLight, pos) : on_face(pos - lamp_now[uLight].xyz, uFace) / vec3(LAMP_WIDER, LAMP_WIDER, 1.0);
    gl_Position = lamp_clip(seen, uFace < 0 ? lamp_door[uLight].z : LAMP_NEAR_M);
    if (lets_light_through(stuff)) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // or a lantern would shade all round it
}
#else
uniform float uThere; // below 1 it is a sieve with so much left, which the soft edges make into a paler shadow
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy) & 3;
    int odd = at.x ^ at.y, own = (odd & 1) << 3 | (at.y & 1) << 2 | (odd & 2) | at.y >> 1; // 0 to 15, neighbours far apart
    if ((float(own) + 0.5) / 16.0 > uThere) discard;
}
#endif
