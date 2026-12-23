// the letters of a surface by the light on it, thin to dense (code - 32)
//                         :   ;   ~   +   =   <   c   z   s   S   8   N   #
const int RAMP_CLOTH[13] = int[](26, 27, 94, 11, 29, 28, 67, 90, 83, 51, 24, 46, 3);
//                         :   ;   |   !   i   l   /   I   J   1   H   W   M
const int RAMP_FOLDS[13] = int[](26, 27, 92, 1, 73, 76, 15, 41, 42, 17, 40, 55, 45);
//                         .   '   -   :   ~   =   c   o   v   x   S   8   #
const int RAMP_SKIN[13] = int[](14, 7, 13, 26, 94, 29, 67, 79, 86, 88, 51, 24, 3);
//                          .   :   ;   ~   +   =   <   c   v   z   s   x   S
const int RAMP_GROUND[13] = int[](14, 26, 27, 94, 11, 29, 28, 67, 86, 90, 83, 88, 51);

float ramp_at(int ramp, int i) {
    if (ramp == 0) return float(RAMP_CLOTH[i]);
    if (ramp == 1) return float(RAMP_FOLDS[i]);
    if (ramp == 2) return float(RAMP_SKIN[i]);
    return float(RAMP_GROUND[i]);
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
