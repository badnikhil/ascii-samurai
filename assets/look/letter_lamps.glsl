// The light of the lamps on every letter of the things, once a frame: things.glsl draws each of them with six
// corners, and once more in the pond. Nothing is painted: glr_lamps.c keeps what the vertices say.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 6) in uint aStuff;
layout(location = 7) in uint aLamp;
uniform vec3 uFrom;
out vec2 vLamps; // now; and as if nothing moved or stood in the way
void main() {
    vLamps = vec2(lamp_sum(swung(aPos + uFrom, aLamp) + aNormal * 0.02, aNormal, 0.10), lamp_sum_still(aPos + uFrom, aNormal));
    if (int(aStuff) == SHOJI) vLamps.x = light_behind(swung(aPos + uFrom, aLamp), aNormal);
    gl_Position = vec4(0.0);
}
#else
void main() {}
#endif
