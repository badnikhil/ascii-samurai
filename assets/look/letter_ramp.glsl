// The letters of a surface by the light on it, thin to dense (code - 32). They stand side by side by chance,
// so there is no vowel among them, no P and no S: nothing here can spell a word. The same in things.glsl.
//                        :   ;   ~   +   =   <   x   z   v   Z   X   N   #
const int RAMP_CLOTH[13] = int[](26, 27, 94, 11, 29, 28, 88, 90, 86, 58, 56, 46, 3);
//                        :   ;   !   |   /   \   ]   1   H   N   W   M   #
const int RAMP_FOLDS[13] = int[](26, 27, 1, 92, 15, 60, 61, 17, 40, 46, 55, 45, 3);
//                        .   '   -   :   ~   =   c   v   x   z   X   %   #
const int RAMP_SKIN[13] = int[](14, 7, 13, 26, 94, 29, 67, 86, 88, 90, 56, 5, 3);

float ramp_at(int ramp, int i) {
    if (ramp == 0) return float(RAMP_CLOTH[i]);
    if (ramp == 1) return float(RAMP_FOLDS[i]);
    return float(RAMP_SKIN[i]);
}
// Two neighbours and how much of the second one. Near the border both are half there, so that a
// letter never jumps back and forth: the picture has no memory in which to hold it.
vec3 ramp_pick(int ramp, float light, float jitter) {
    float at = clamp(light * 12.0 + jitter, 0.0, 12.0);
    int i = min(int(at), 11);
    return vec3(ramp_at(ramp, i), ramp_at(ramp, i + 1), smoothstep(0.70, 1.0, at - float(i)));
}
float ink_of(vec3 pick, vec2 at) {
    return mix(ink_at(pick.x, at), ink_at(pick.y, at), pick.z);
}
