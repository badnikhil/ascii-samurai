#!/usr/bin/env python3
"""Writes assets/moves/practice_cut.bvh: a cut from above with a step, put together from a few
postures. It is no recording; it is there so that the way from a BVH file to our people can be
tried and tested without one. Centimetres, y up, he looks along z, his left is x."""
import math

FPS, END_S = 60, 2.6
THIGH, SHANK, ANKLE, FOOT = 43, 42, 8, 14
HIPS, SHOULDERS, UPPER, FORE, PALM = 9.5, 18, 29, 26, 8
SPINE = [(10, "Spine"), (14, "Spine1"), (24, "Neck"), (9, "Head")]

# time: hips x y z, yaw of hips and chest (to his left), lean ahead, right fist from the neck,
# way of the blade
POSTURES = [
    (0.00, (0, 86, 0), 12, 4, 4, (-3, -38, 40), (0, 0.55, 0.85)),
    (0.35, (0, 87, -5), 0, -10, 0, (-6, -8, 34), (0, 0.95, 0.30)),
    (0.62, (-1, 88, -9), -16, -32, -5, (-9, 24, 4), (-0.10, 0.60, -0.80)),
    (0.74, (-1, 85, -5), -18, -36, -6, (-9, 25, 0), (-0.12, 0.45, -0.88)),
    (0.82, (0, 80, 14), -4, -14, 6, (-6, 14, 34), (-0.05, 0.75, 0.66)),
    (0.88, (1, 77, 26), 8, 6, 14, (-1, -12, 52), (0.03, 0.05, 1.00)),
    (0.96, (2, 74, 34), 16, 20, 22, (6, -42, 40), (0.20, -0.62, 0.76)),
    (1.12, (2, 73, 42), 20, 28, 24, (13, -56, 22), (0.42, -0.80, 0.42)),
    (1.40, (2, 74, 45), 18, 24, 22, (12, -54, 24), (0.38, -0.76, 0.52)),
    (2.05, (0, 85, 46), 12, 4, 5, (-3, -38, 40), (0, 0.50, 0.87)),
    (END_S, (0, 86, 46), 12, 4, 4, (-3, -38, 40), (0, 0.55, 0.85)),
]
# side: (from s, to s, from x z, to x z, how high)
STEPS = {1: [(0.70, 0.88, (-9, 26), (-8, 78), 7)], -1: [(0.90, 1.16, (11, -26), (11, 14), 3)]}
STEPS = {"Right": STEPS[1], "Left": STEPS[-1]}
YAW = {"Right": 0, "Left": 28}


def add(a, b, k=1): return tuple(x + k * y for x, y in zip(a, b))
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def unit(a): return tuple(x / math.sqrt(dot(a, a)) for x in a)
def smooth(x): x = min(max(x, 0), 1); return x * x * (3 - 2 * x)


def between(t, column, part=None):
    """a smooth curve through the postures that never swings past one"""
    at = [p[0] for p in POSTURES]
    y = [p[column] if part is None else p[column][part] for p in POSTURES]
    d = [(y[i + 1] - y[i]) / (at[i + 1] - at[i]) for i in range(len(y) - 1)]
    m = [0] + [0 if d[i - 1] * d[i] <= 0 else 2 * d[i - 1] * d[i] / (d[i - 1] + d[i])
               for i in range(1, len(d))] + [0]
    i = max(k for k in range(len(d)) if t >= at[k]) if t > 0 else 0
    h = at[i + 1] - at[i]; s = min((t - at[i]) / h, 1)
    return (y[i] * (2 * s**3 - 3 * s**2 + 1) + y[i + 1] * (3 * s**2 - 2 * s**3)
            + h * (m[i] * (s**3 - 2 * s**2 + s) + m[i + 1] * (s**3 - s**2)))


def axes(yaw_deg, lean_deg):
    """x to his left, y up his spine, z ahead"""
    yaw, lean = math.radians(yaw_deg), math.radians(lean_deg)
    level = (math.sin(yaw), 0, math.cos(yaw))
    up = unit((level[0] * math.sin(lean), math.cos(lean), level[2] * math.sin(lean)))
    left = unit(cross(up, level))
    return left, up, cross(left, up)


def middle(root, end, a, b, pole):
    way = add(end, root, -1); far = min(math.sqrt(dot(way, way)), 0.999 * (a + b)); way = unit(way)
    along = (far * far + a * a - b * b) / (2 * far); out = math.sqrt(max(a * a - along * along, 0))
    side = unit(add(pole, way, -dot(pole, way)))
    return add(add(root, way, along), side, out), add(root, way, far)


def bone(y_goes, x_near):
    """axes of a joint whose bone at rest lies along y"""
    x = unit(add(x_near, y_goes, -dot(x_near, y_goes)))
    return x, y_goes, cross(x, y_goes)


def local(parent, own):  # as columns
    return [[dot(parent[r], own[c]) for c in range(3)] for r in range(3)]


def euler(m):  # Zrotation Xrotation Yrotation
    return [math.degrees(v) for v in (math.atan2(-m[0][1], m[1][1]),
                                      math.asin(max(-1, min(1, m[2][1]))),
                                      math.atan2(-m[2][0], m[2][2]))]


def foot_at(side, t):
    begin = STEPS[side][0]
    share = smooth((t - begin[0]) / (begin[1] - begin[0]))
    x, z = (begin[2][k] + share * (begin[3][k] - begin[2][k]) for k in range(2))
    return x, begin[4] * math.sin(math.pi * share) ** 2, z


def frame(t):
    hips = tuple(between(t, 1, k) for k in range(3))
    pelvis, chest = axes(between(t, 2), 0.4 * between(t, 4)), axes(between(t, 3), between(t, 4))
    head = axes(0.25 * between(t, 3), 6)
    turns = [euler(local(((1, 0, 0), (0, 1, 0), (0, 0, 1)), pelvis))]
    loin = axes((between(t, 2) + between(t, 3)) / 2, 0.7 * between(t, 4))
    turns += [euler(local(pelvis, loin)), euler(local(loin, chest)),
              euler(local(chest, chest)), euler(local(chest, head))]
    neck = add(add(add(hips, pelvis[1], 10), loin[1], 14), chest[1], 24)
    ahead, left = axes(between(t, 3) * 0.6, 0)[2], axes(between(t, 3) * 0.6, 0)[0]
    f = [between(t, 5, k) for k in range(3)]
    right_fist = add(add(add(neck, left, f[0]), (0, 1, 0), f[1]), ahead, f[2])
    b = [between(t, 6, k) for k in range(3)]
    blade = unit(add(add(add((0, 0, 0), left, b[0]), (0, 1, 0), b[1]), ahead, b[2]))
    fists = {"Right": right_fist, "Left": add(right_fist, blade, -17)}
    for side, out in (("Left", 1), ("Right", -1)):
        shoulder = add(add(neck, chest[0], out * SHOULDERS), chest[1], -3)
        elbow, fist = middle(shoulder, fists[side], UPPER, FORE + PALM,
                             add((0, -1, 0), chest[0], 0.45 * out))
        # arms at rest lie to the side: the bone is x (left) or -x (right)
        joints = []
        for goes in (unit(add(elbow, shoulder, -1)), unit(add(fist, elbow, -1))):
            x = goes if out > 0 else tuple(-v for v in goes)
            y = unit(add((0, 1, 0.01), x, -dot((0, 1, 0.01), x)))
            joints.append((x, y, cross(x, y)))
        turns += [euler(local(chest, joints[0])), euler(local(joints[0], joints[1])), [0, 0, 0]]
    for side, out in (("Left", 1), ("Right", -1)):
        hip = add(hips, pelvis[0], out * HIPS)
        x, up, z = foot_at(side, t)
        yaw = math.radians(YAW[side]); along = (math.sin(yaw), 0, math.cos(yaw))
        far = math.dist(hip, (x, ANKLE + up, z)); lifts = max(far - 0.985 * (THIGH + SHANK), 0) * 1.6
        tilt = math.asin(min(lifts / FOOT, 0.9))
        ankle = (x + along[0] * FOOT * (1 - math.cos(tilt)), ANKLE + up + FOOT * math.sin(tilt),
                 z + along[2] * FOOT * (1 - math.cos(tilt)))
        knee, ankle = middle(hip, ankle, THIGH, SHANK, add(along, (0, 0.1, 0)))
        parts = [bone(tuple(-v for v in unit(add(b, a, -1))), (along[2], 0, -along[0]))
                 for a, b in ((hip, knee), (knee, ankle))]
        sole = (along[0] * math.cos(tilt), -math.sin(tilt), along[2] * math.cos(tilt))
        flat = (along[2], 0, -along[0])
        foot = (flat, cross(sole, flat), sole)
        turns += [euler(local(pelvis, parts[0])), euler(local(parts[0], parts[1])),
                  euler(local(parts[1], foot)), [0, 0, 0]]
    return list(hips) + [v for turn in turns for v in turn]


def hierarchy():
    lines, depth = ["HIERARCHY"], 0

    def begin(kind, name, off, channels=True):
        nonlocal depth
        lines.append("\t" * depth + f"{kind} {name}"); lines.append("\t" * depth + "{"); depth += 1
        lines.append("\t" * depth + "OFFSET %g %g %g" % off)
        if kind == "ROOT":
            lines.append("\tCHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation")
        elif kind == "JOINT":
            lines.append("\t" * depth + "CHANNELS 3 Zrotation Xrotation Yrotation")

    def end(count=1):
        nonlocal depth
        for _ in range(count):
            depth -= 1; lines.append("\t" * depth + "}")

    begin("ROOT", "Hips", (0, 0, 0))
    begin("JOINT", "Spine", (0, 10, 0)); begin("JOINT", "Spine1", (0, 14, 0))
    begin("JOINT", "Neck", (0, 24, 0)); begin("JOINT", "Head", (0, 9, 0))
    begin("End", "Site", (0, 18, 0)); end(3)
    for side, out in (("Left", 1), ("Right", -1)):
        begin("JOINT", side + "Arm", (out * SHOULDERS, 21, 0))
        begin("JOINT", side + "ForeArm", (out * UPPER, 0, 0))
        begin("JOINT", side + "Hand", (out * FORE, 0, 0))
        begin("End", "Site", (out * PALM, 0, 0)); end(4)
    end(2)
    for side, out in (("Left", 1), ("Right", -1)):
        begin("JOINT", side + "UpLeg", (out * HIPS, 0, 0))
        begin("JOINT", side + "Leg", (0, -THIGH, 0)); begin("JOINT", side + "Foot", (0, -SHANK, 0))
        begin("JOINT", side + "ToeBase", (0, -ANKLE + 2, FOOT)); begin("End", "Site", (0, 0, 7)); end(5)
    end()
    return lines


count = round(END_S * FPS) + 1
out = hierarchy() + ["MOTION", f"Frames: {count}", "Frame Time: %.7f" % (1 / FPS)]
out += [" ".join("%.2f" % v for v in frame(i / FPS)) for i in range(count)]
open("assets/moves/practice_cut.bvh", "w").write("\n".join(out) + "\n")
