// what a lamp sees, one way at a time: only how far away it is
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 3) in uint aStuff;
layout(location = 5) in uint aPart;
uniform vec3 uFrom; // where the mesh lies
uniform int uLight, uFace; // uFace below 0: through a door
void main() {
    int stuff = int(aStuff);
    vec3 pos = swung(aPos + uFrom, is_thing(stuff) ? aPart : 0u);
    vec3 seen = uFace < 0 ? on_door(uLight, pos) : on_face(pos - lamp_now[uLight].xyz, uFace) / vec3(LAMP_WIDER, LAMP_WIDER, 1.0);
    gl_Position = lamp_clip(seen, uFace < 0 ? lamp_door[uLight].z : LAMP_NEAR_M);
    if (lets_light_through(stuff)) gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // or a lantern would shade all round it
}
#else
void main() {}
#endif
