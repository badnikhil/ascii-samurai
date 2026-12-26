// The light of the lamps on every letter of the things, once a frame: things.glsl draws each of them with six
// corners, and once more in the pond. Nothing is painted: glr_lamps.c keeps what the vertices say.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 6) in uint aStuff;
layout(location = 7) in uint aLamp;
uniform vec3 uFrom;
out vec2 vLamps; // now; and as if nothing moved or stood in the way
// Paper of a door, seen from outside: how much of the light of the room comes to it from behind. Who walks there is a shadow on it.
float light_behind(vec3 pos) {
    float all = 1e-4, there = 1e-4;
    for (int i = 0; i < min(lamp_count.x, LAMPS_WITH_SHADOW); i++) {
        vec3 way = lamp_rest[i].xyz - pos;
        float far2 = dot(way, way);
        if (lamp_door[i].w < 0.5 || dot(way, aNormal) > 0.0 || far2 > LAMP_REACH_M * LAMP_REACH_M) continue;
        float falls = lamp_falls(far2);
        all += lamp_rest[i].w * falls;
        there += lamp_now[i].w * falls * lamp_free(i, pos - aNormal * 0.10, lamp_now[i].xyz);
    }
    return there / all;
}
void main() {
    vLamps = vec2(lamp_sum(swung(aPos + uFrom, aLamp) + aNormal * 0.02, aNormal, 0.10), lamp_sum_still(aPos + uFrom, aNormal));
    if (int(aStuff) == SHOJI) vLamps.x = light_behind(swung(aPos + uFrom, aLamp));
    gl_Position = vec4(0.0);
}
#else
void main() {}
#endif
