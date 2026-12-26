// The house she is in, laid open: look_house.h says where. For the picture alone; light and shadow know the whole house.
uniform vec4 uCutIn, uCutOut;
bool is_cut_away(vec3 pos) {
    if (pos.z < uCutIn.w || uMirror > 0.0) return false;
    if (pos.x < uCutOut.x || pos.x > uCutIn.z || pos.y < uCutOut.y || pos.y > uCutOut.z) return false;
    return pos.x < uCutIn.x || pos.y < uCutIn.y || pos.z > uCutOut.w;
}
