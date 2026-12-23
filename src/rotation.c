#include "rotation.h"

Vec3 rotation_apply(Vec3 rotation, Vec3 v) {
    (void)rotation;
    return v;
}

Vec3 rotation_between(const BodyAxes *from, const BodyAxes *to) {
    (void)from;
    (void)to;
    return (Vec3){ 0 };
}
