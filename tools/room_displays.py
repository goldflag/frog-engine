"""Render the foreground layers for rooms.py. Run with Blender. See rooms.md."""

import random
import sys
from collections import defaultdict
from math import cos, pi, sin
from pathlib import Path

import bpy
from mathutils import Euler, Vector

DEST = Path(__file__).resolve().parents[1] / ".build" / "rooms" / "displays"
TAU = pi * 2
STEEL, BRASS = 0xB9BAAE, 0xC39E58
EBONY, IVORY, CERAMIC = 0x1B1A19, 0xE4D7BE, 0xD6D4C9
OAK, WALNUT, SADDLE = 0xA76C3E, 0x512E21, 0x864029
EMERALD, BURGUNDY = 0x1B4537, 0x672131
LEAVES = (0x264229, 0x385B33, 0x507639, 0x697B44, 0x365D43)
FABRIC = (0x283039, 0xB7A791, 0xD0C3AC, 0x61685F, 0x475557, 0x753332)
rng = random.Random()
batches = defaultdict(lambda: ([], []))


def mesh(color, verts, faces, bevel=False):
    points, polygons = batches[color, bevel]
    offset = len(points)
    points.extend(verts)
    polygons.extend([i + offset for i in f] for f in faces)


def box(x, y, z, w, d, h, color, tilt=0, yaw=0):
    rotation = Euler((0, tilt, yaw)).to_matrix()
    verts = [
        Vector((x, y, z)) + rotation @ Vector((a * w / 2, b * d / 2, c * h / 2))
        for c in (-1, 1)
        for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))
    ]
    faces = [(3, 2, 1, 0), (4, 5, 6, 7)] + wrap(0, 4)
    mesh(color, verts, faces, True)


def wrap(i, n):
    return [(i + j, i + (j + 1) % n, i + (j + 1) % n + n, i + j + n) for j in range(n)]


def spindle(x, y, z, profile, color, squash=1, folds=0, n=24):
    """Lathed objects and elliptical drapery, optionally gathered at the shoulder."""
    verts, faces = [], []
    for row, (h, r) in enumerate(profile):
        if row:
            faces.extend(wrap(len(verts) - n, n))
        for j in range(n):
            a = TAU * j / n
            wave = cos(a * 9 + row * 0.32) + 0.44 * sin(a * 6 - row * 0.25)
            radius = r * (1 + folds * wave)
            verts.append((x + radius * cos(a), y + radius * sin(a) * squash, z + h))
    faces += [list(reversed(range(n))), list(range(len(verts) - n, len(verts)))]
    mesh(color, verts, faces)


def tube(points, radius, color, n=8):
    path = [Vector(p) for p in points]
    axis = (path[1] - path[0]).normalized()
    u = axis.orthogonal().normalized()
    verts, faces = [], []
    for j, p in enumerate(path):
        axis = (path[min(len(path) - 1, j + 1)] - path[max(0, j - 1)]).normalized()
        v = axis.cross(u).normalized()
        u = v.cross(axis).normalized()
        if j:
            faces.extend(wrap(len(verts) - n, n))
        for k in range(n):
            a = k * TAU / n
            verts.append(p + radius * (u * cos(a) + v * sin(a)))
    mesh(color, verts, faces)


def pot(x, y, z, radius, height, color):
    spindle(
        x,
        y,
        z,
        [
            (0, radius * 0.71),
            (0.014, radius * 0.75),
            (height * 0.94, radius),
            (height, radius * 0.99),
            (height - 0.018, radius * 0.88),
        ],
        color,
    )
    spindle(x, y, z + height - 0.013, [(0, radius * 0.88), (0.002, radius * 0.88)], WALNUT)


def plant(x, y, z, size, color=CERAMIC, flowers=False):
    pot(x, y, z, 0.165 * size, 0.33 * size, color)
    z += 0.32 * size
    for i in range(34):
        a = TAU * i / 34 + rng.uniform(-0.12, 0.12)
        opening = rng.uniform(0.11, 0.47)
        height = size * (1.19 - 1.72 * opening) * rng.uniform(0.69, 1.09)
        p = Vector((x, y, z))
        reach = Vector((cos(a), sin(a), 0)) * size * opening
        across = Vector((-sin(a), cos(a), 0)) * rng.uniform(0.03, 0.086) * size
        stalk = p + reach * 0.32 + Vector((0, 0, height * 0.43))
        tube([p, stalk], 0.005 * size, LEAVES[0], 4)
        verts, faces = [], []
        fold = rng.uniform(0.131, 0.429)
        bend = rng.uniform(-0.46, 0.46)
        for j in range(12):
            s = j / 11
            line = stalk + 0.68 * s * reach + across * bend * s * s
            line.z += height * (0.53 * s + fold * sin(s * pi))
            width = sin(pi * s) ** 0.76
            for c in range(5):
                u = (c - 2) * 0.5
                leaf = line + across * (width * u)
                leaf.z += size * width * (0.021 * u * u + 0.012 * u * bend + 0.005 * cos(s * 26.0))
                verts.append(leaf)
                if j and c:
                    k = 5 * j + c
                    faces.append((k - 6, k - 5, k, k - 1))
        mesh(rng.choice(LEAVES), verts, faces)
    if flowers:
        for _ in range(18):
            u, v = x + rng.uniform(-0.234, 0.234) * size, y + rng.uniform(-0.23, 0.23) * size
            t = z + rng.uniform(0.51, 0.89) * size
            tube([(x, y, z), (u, v, t)], 0.004 * size, LEAVES[2], 4)
            tint = rng.choice((0x902637, 0xD1575E, 0xD97947, 0xEEE0C8, 0xE4A399))
            spindle(
                u,
                v,
                t,
                [(0, 0.028 * size), (0.04 * size, 0.063 * size), (0.069 * size, 0.04 * size)],
                tint,
                1,
                0.28,
                16,
            )


def wine(x, y, z, tint=None):
    shade = tint or rng.choice((0x213227, 0x291A18, 0x594324, 0x0D2317))
    spindle(
        x, y, z, [(0, 0.035), (0.187, 0.037), (0.211, 0.032), (0.233, 0.014), (0.307, 0.013)], shade, n=16
    )
    spindle(x, y, z, [(0.053, 0.038), (0.149, 0.038)], rng.choice((IVORY, OAK, 0xCABC9B, EBONY)), n=16)
    spindle(x, y, z, [(0.26, 0.014), (0.308, 0.015)], rng.choice((BRASS, EBONY, BURGUNDY)), n=12)
    box(x, y - 0.038, z + 0.103, 0.031, 0.003, 0.021, shade)


def wines():
    box(0, 0.035, 0.37, 2.07, 0.45, 0.74, WALNUT)
    for k in range(3):
        z = 0.75 + 0.404 * k
        box(0, 0, z, 2.12, 0.53, 0.045, OAK)
        box(0, -0.268, z - 0.008, 2.109, 0.008, 0.016, BRASS)
        for group in range(4):
            tint = rng.choice((0x253325, 0x341F18, 0x514B21))
            for i in range(rng.randint(3, 5)):
                wine(-0.948 + 0.516 * group + i * 0.089, -0.1, z + 0.023, tint)
    for x in (-1.03, 1.03):
        box(x, 0.11, 1.21, 0.027, 0.062, 1.56, EBONY)


def books():
    colors = (0x80382A, 0x426066, 0xE2BE7A, 0xCA9475, 0xB14A32, 0xA1987E, 0xCEB496, 0x384043, 0x44563A)
    box(-0.28, 0, 0.275, 1.45, 0.43, 0.55, WALNUT)
    for x in (-0.971, 0.414):
        box(x, 0, 0.936, 0.025, 0.389, 1.12, OAK)
    for j in range(3):
        z = 0.56 + j * 0.34
        box(-0.28, 0, z, 1.43, 0.424, 0.046, OAK)
        x = -0.946
        while x < 0.262:
            w, h = rng.uniform(0.022, 0.072), rng.uniform(0.178, 0.298)
            box(x + w * 0.5, -0.057, z + 0.023 + 0.5 * h, w - 0.003, 0.212, h, rng.choice(colors))
            for a in (0.032, h - 0.041):
                box(x + w * 0.5, -0.164, z + 0.023 + a, w * 0.68, 0.002, 0.009, IVORY)
            x += w
    plant(0.76, 0, 0, 0.76, SADDLE)
    for i in range(4):
        box(-0.688, -0.06, 1.29 + i * 0.033, 0.32, 0.214, 0.032, rng.choice(colors), yaw=0.13 * i)
    plant(0.115, -0.03, 1.267, 0.407, EMERALD)


def pastry():
    box(0, 0.03, 0.345, 2.154, 0.48, 0.69, WALNUT)
    for j in range(2):
        z = 0.713 + j * 0.231
        box(0, 0, z, 2.15, 0.58, 0.029, OAK)
        for i in range(3):
            x = -0.687 + i * 0.685
            box(x, -0.086, z + 0.02, 0.657, 0.38, 0.024, EBONY)
            for k in range(4):
                tint = rng.choice((0xA24B1E, 0xD78C37, 0xB76A28, 0x9B5020))
                spindle(
                    x - 0.235 + 0.152 * k,
                    -0.15,
                    z + 0.032,
                    [(0, 0.053), (0.044, 0.075), (0.071, 0.05), (0.09, 0.021)],
                    tint,
                    1.39,
                    0.095,
                    14,
                )
            box(x, -0.296, z + 0.052, 0.083, 0.013, 0.052, IVORY, tilt=0.06)
    for x in (-1.04, -0.352, 0.352, 1.04):
        box(x, -0.269, 0.99, 0.022, 0.022, 0.54, STEEL)
    box(0, 0, 1.26, 2.15, 0.58, 0.03, STEEL)
    for i in range(7):
        x = -0.81 + 0.27 * i
        spindle(
            x,
            0,
            1.27,
            [(0, 0.071), (0.07, 0.09), (0.237, 0.09), (0.25, 0.076)],
            rng.choice((IVORY, OAK, WALNUT)),
        )
        spindle(x, 0, 1.52, [(0, 0.081), (0.03, 0.081)], EBONY)


def florists():
    for x, h, scale, color in [
        (-0.805, 0.64, 0.72, SADDLE),
        (-0.29, 0.16, 0.65, EMERALD),
        (0.131, 0.688, 0.84, CERAMIC),
        (0.76, 0.4, 0.786, SADDLE),
    ]:
        box(x, 0.102, h * 0.5, 0.346, 0.38, h, OAK)
        plant(x, 0.102, h, scale, color, True)
    for x in (-0.84, -0.51, -0.06, 0.427, 0.896):
        plant(x, -0.29, 0, rng.uniform(0.27, 0.46), CERAMIC, True)


def stool(x, y, h, color):
    for i in (-1, 1):
        for j in (-1, 1):
            tube(
                [(x + i * 0.176, y + j * 0.176, 0), (x + i * 0.135, y + j * 0.135, h - 0.014)], 0.018, color
            )
    spindle(x, y, h - 0.035, [(0, 0.198), (0.028, 0.214), (0.052, 0.208)], SADDLE)


def cafe():
    for x in (-0.662, 0.679):
        stool(x, -0.084, 0.464, WALNUT)
        points = []
        for j in range(17):
            a = pi * j / 16
            points.append((x + 0.175 * cos(a), -0.084 - 0.161 * sin(a), 0.449 + 0.456 * sin(a) ** 0.56))
        tube(points, 0.022, OAK)
        tube([(x + i * 0.127, -0.19, 0.702 + 0.057 * (1 - i * i)) for i in (-1, 0, 1)], 0.023, OAK)
    spindle(0, 0, 0, [(0, 0.253), (0.031, 0.26), (0.092, 0.083), (0.662, 0.044), (0.719, 0.177)], EBONY)
    spindle(0, 0, 0.711, [(0, 0.407), (0.029, 0.411), (0.039, 0.399)], IVORY)
    plant(-0.026, 0.07, 0.75, 0.266, EMERALD, True)
    for x in (-0.284, 0.251):
        spindle(x, -0.07, 0.75, [(0, 0.08), (0.009, 0.088), (0.025, 0.039), (0.097, 0.052)], CERAMIC)


def bar():
    box(0, 0.145, 1.076, 2.123, 0.364, 0.082, OAK)
    for x in (-0.97, 0.97):
        box(x, 0.11, 0.514, 0.043, 0.187, 1.04, EBONY)
    for x in (-0.73, 0, 0.76):
        stool(x, -0.136, 0.752, EBONY)
        box(x, -0.299, 0.287, 0.341, 0.022, 0.026, BRASS)
        wine(x - 0.124, 0.14, 1.118)
        spindle(
            x + 0.03,
            0.041,
            1.118,
            [(0, 0.035), (0.007, 0.035), (0.012, 0.005), (0.098, 0.005), (0.165, 0.045), (0.202, 0.041)],
            STEEL,
        )


def espresso():
    box(0, 0, 0.455, 2.14, 0.49, 0.91, EBONY)
    for i in range(42):
        box(-1.036 + i * 0.0506, -0.253, 0.469, 0.042, 0.024, 0.863, OAK)
    box(0, 0, 0.916, 2.18, 0.54, 0.046, IVORY)
    box(-0.205, 0.047, 1.192, 0.953, 0.361, 0.44, EMERALD)
    box(-0.205, 0.005, 1.323, 0.966, 0.439, 0.14, STEEL)
    for x in (-0.47, -0.125, 0.098):
        spindle(x, 0, 1.407, [(0, 0.048), (0.067, 0.038), (0.07, 0.052), (0.14, 0.037)], CERAMIC)
        box(x, -0.179, 1.216, 0.067, 0.121, 0.088, STEEL)
        box(x + 0.052, -0.183, 1.185, 0.187, 0.041, 0.029, EBONY)
    spindle(0.647, 0.031, 0.94, [(0, 0.12), (0.05, 0.09), (0.293, 0.073), (0.341, 0.102)], EBONY)
    spindle(0.647, 0.031, 1.26, [(0, 0.072), (0.095, 0.13), (0.293, 0.131)], WALNUT)
    spindle(0.647, 0.031, 1.55, [(0, 0.137), (0.021, 0.137)], EBONY)
    for x in (-0.841, 0.414, 0.912):
        spindle(x, -0.127, 0.94, [(0, 0.047), (0.219, 0.059)], IVORY)


def chair(x, y, color):
    for i in (-1, 1):
        for j in (-1, 1):
            box(x + 0.325 * i, y + 0.28 * j, 0.096, 0.058, 0.059, 0.192, WALNUT)
        box(x + 0.364 * i, y, 0.443, 0.117, 0.663, 0.425, color)
    box(x, y, 0.228, 0.731, 0.652, 0.193, color)
    box(x, y - 0.02, 0.394, 0.632, 0.602, 0.144, color)
    box(x, y + 0.262, 0.661, 0.707, 0.152, 0.561, color)
    box(x - 0.115, y + 0.086, 0.641, 0.349, 0.147, 0.341, SADDLE, tilt=-0.258)


def lamp(x, y, z):
    spindle(
        x,
        y,
        z,
        [(0, 0.092), (0.019, 0.092), (0.031, 0.043), (0.067, 0.018), (0.311, 0.012), (0.326, 0.052)],
        BRASS,
    )
    spindle(x, y, z, [(0.232, 0.156), (0.418, 0.103)], 0xF1C375)


def lounge():
    chair(-0.42, 0, BURGUNDY)
    spindle(
        0.497,
        0,
        0,
        [(0, 0.219), (0.024, 0.221), (0.05, 0.032), (0.528, 0.041), (0.534, 0.328), (0.587, 0.338)],
        WALNUT,
    )
    lamp(0.539, 0.01, 0.587)
    for i in range(2):
        box(0.377, -0.194, 0.603 + 0.031 * i, 0.244, 0.147, 0.03, (EMERALD, IVORY)[i], yaw=i * 0.28)


def tailor(x, z, color, jacket):
    spindle(x, 0, 0, [(0, 0.196), (0.023, 0.19), (0.032, 0.019), (0.952, 0.019)], BRASS)
    if jacket:
        profile = [
            (0.37, 0.278),
            (0.44, 0.273),
            (0.69, 0.219),
            (0.772, 0.171),
            (0.998, 0.219),
            (1.14, 0.224),
            (1.22, 0.096),
        ]
    else:
        profile = [
            (0.217, 0.321),
            (0.264, 0.308),
            (0.579, 0.237),
            (0.794, 0.124),
            (0.988, 0.186),
            (1.114, 0.159),
            (1.189, 0.078),
        ]
    spindle(x, 0, z, profile, color, 0.571, 0.059, 48)
    spindle(x, 0, z, [(1.162, 0.09), (1.247, 0.058), (1.277, 0.073), (1.339, 0.068)], IVORY)
    if jacket:
        for s in (-1, 1):
            tube(
                [
                    (x + s * 0.168, 0, z + 1.064),
                    (x + s * 0.262, 0, z + 0.976),
                    (x + s * 0.324, -0.031, z + 0.502),
                ],
                0.075,
                color,
                16,
            )
            box(x + s * 0.065, -0.122, z + 1.01, 0.068, 0.024, 0.358, EBONY, tilt=s * 0.344)
        for i in range(4):
            box(x, -0.117, z + 0.546 + i * 0.083, 0.024, 0.023, 0.024, BRASS)
    else:
        spindle(x, 0, z, [(0.762, 0.144), (0.791, 0.144)], BRASS, 0.581)


def window():
    tailor(-0.438, 0.532, 0x3F4848, True)
    tailor(0.338, 0.352, BURGUNDY, False)
    plant(0.876, 0.096, 0, 0.518, IVORY)


def rail():
    for x in (-0.866, 0.866):
        box(x, 0, 0.041, 0.061, 0.63, 0.082, BRASS)
        box(x, 0, 0.83, 0.028, 0.028, 1.65, BRASS)
    box(0, 0, 1.66, 1.783, 0.031, 0.031, BRASS)
    for j in range(14):
        x = -0.747 + 0.115 * j
        tint = FABRIC[j % len(FABRIC)]
        tube(
            [
                (x, 0.032, 1.66),
                (x, -0.018, 1.702),
                (x, -0.035, 1.658),
                (x, -0.035, 1.56),
                (x, -0.221, 1.464),
            ],
            0.01,
            STEEL,
        )
        extra = rng.uniform(-0.07, 0.189)
        spindle(
            x,
            0.026,
            0,
            [(0.391 + extra, 0.084), (0.919, 0.071), (1.314, 0.078), (1.49, 0.068), (1.56, 0.022)],
            tint,
            2.96,
            0.066,
            32,
        )
        box(x, -0.204, 1.147, 0.079, 0.079, 0.598, tint, tilt=0.033)
        if j % 3 == 1:
            box(x, -0.249, 1.274, 0.048, 0.005, 0.079, IVORY, tilt=0.23)
    box(0, 0.037, 0.22, 1.92, 0.639, 0.228, EBONY)


def bags():
    for j, (x, tint, h) in enumerate(
        ((-0.656, SADDLE, 0.859), (-0.08, EBONY, 0.599), (0.553, BURGUNDY, 1.096))
    ):
        box(x, 0.042, h * 0.5, 0.43, 0.4, h, IVORY)
        box(x, 0.042, h + 0.015, 0.43, 0.404, 0.026, BRASS)
        spindle(
            x, 0, h + 0.026, [(0, 0.168), (0.022, 0.186), (0.182, 0.173), (0.217, 0.16)], tint, 0.393, 0.017
        )
        for y in (-0.052, 0.052):
            tube(
                [
                    (x + 0.087 * cos(i * pi / 18), y, h + 0.211 + 0.143 * sin(i * pi / 18))
                    for i in range(19)
                ],
                0.011,
                tint,
            )
            for s in (-1, 1):
                box(x + s * 0.085, y, h + 0.205, 0.021, 0.047, 0.04, BRASS)
        box(x, -0.065, h + 0.159, 0.048, 0.032, 0.032, BRASS)


def palms():
    plant(-0.644, 0.113, 0, 1.187, SADDLE)
    plant(0.305, 0, 0, 1.38, EMERALD)
    plant(0.845, -0.27, 0, 0.532, IVORY)
    plant(-0.188, -0.236, 0, 0.64, IVORY, True)


def service():
    box(0.119, 0.04, 0.483, 1.773, 0.5, 0.966, WALNUT)
    for i in range(24):
        box(-0.726 + i * 0.071, -0.211, 0.504, 0.061, 0.028, 0.821, SADDLE)
    box(0.115, 0.007, 0.961, 1.826, 0.59, 0.063, IVORY)
    box(0.445, 0.005, 1.07, 0.043, 0.076, 0.198, STEEL)
    box(0.445, 0.005, 1.242, 0.547, 0.038, 0.336, EBONY, yaw=0.261)
    lamp(-0.498, 0.03, 0.993)
    plant(-0.923, -0.119, 0, 0.797, EMERALD)


def gateway():
    plant(-0.72, 0, 0, 1.432, CERAMIC)
    for x, w in ((0.282, 0.53), (0.774, 0.38)):
        box(x, 0, 0.354, w, 0.44, 0.69, EBONY)
        pot(x, 0.039, 0.698, w * 0.262, 0.412, BRASS)
        plant(x, 0, 1.08, w * 1.07, BRASS)


def lobby():
    chair(0.382, 0.035, 0x515856)
    plant(-0.577, 0.033, 0, 1.344, EBONY)
    plant(-0.194, -0.199, 0, 0.466, CERAMIC)


def blossoms():
    for x in (-0.91, 0.91):
        box(x, 0, 0.378, 0.052, 0.347, 0.755, EBONY)
    box(0, 0, 0.736, 1.908, 0.437, 0.103, WALNUT)
    plant(-0.517, 0, 0.788, 0.932, EMERALD, True)
    plant(0.094, 0, 0.788, 0.573, BRASS, True)
    lamp(0.676, 0, 0.788)


def ramen():
    # Lacquered sample dishes behind the window of a noodle shop.
    box(0, 0.0, 0.344, 2.11, 0.524, 0.689, 0x402820)
    for j in range(2):
        z = 0.717 + 0.342 * j
        box(0, 0, z, 2.13, 0.564, 0.054, OAK)
        for i in range(5):
            x = (i - 2) * 0.399
            bowl = (0x2C444B, IVORY, BURGUNDY)[(j * 2 + i) % 3]
            box(x, -0.061, z + 0.043, 0.354, 0.35, 0.029, EBONY)
            spindle(
                x,
                -0.056,
                z + 0.053,
                [(0, 0.063), (0.013, 0.061), (0.028, 0.087), (0.114, 0.135), (0.14, 0.144)],
                bowl,
            )
            spindle(x, -0.056, z + 0.17, [(0, 0.14), (0.009, 0.142)], BRASS)
            spindle(x, -0.056, z + 0.192, [(0, 0.133), (0.01, 0.131)], 0xC08335)
            for a in (-1, 1):
                egg = x + 0.053 * a
                spindle(egg, -0.094, z + 0.199, [(0, 0.039), (0.024, 0.034), (0.029, 0.028)], IVORY, 0.78)
                spindle(egg, -0.094, z + 0.228, [(0, 0.023), (0.005, 0.021)], 0xF09927, 0.78)
                box(x + 0.041 * a, 0.016, z + 0.23, 0.069, 0.011, 0.141, EMERALD, tilt=0.18 * a)
            for k in range(11):
                box(
                    x + rng.uniform(-0.064, 0.064),
                    -0.059,
                    z + 0.22 + rng.random() * 0.021,
                    0.018,
                    0.016,
                    0.011,
                    rng.choice(LEAVES),
                    yaw=k,
                )
            for a in (-1, 1):
                tube(
                    [(x + 0.122, 0.004, z + 0.214 + a * 0.009), (x + 0.19, 0.04, z + 0.384 + a * 0.017)],
                    0.005,
                    WALNUT,
                )
            box(x, -0.288, z + 0.044, 0.131, 0.016, 0.061, IVORY)
    for x in (-1.036, 1.036):
        box(x, -0.248, 1.093, 0.039, 0.04, 0.784, WALNUT)
    box(0, 0, 1.47, 2.135, 0.59, 0.081, WALNUT)
    box(0, -0.205, 1.413, 2.069, 0.049, 0.028, 0xF1C375)


def library():
    # Face-out books and stacks under a reading lamp.
    colors = (0x923831, 0x1E3542, 0xE0BA75, 0x80553A, 0x47313A, 0xDEC5A4, EMERALD)
    for level in range(4):
        z = 0.457 + 0.33 * level
        span = 1.902 - 0.183 * level
        box(-0.029, 0, z, span, 0.432, 0.048, OAK)
        for s in (-1, 1):
            box(-0.029 + s * (span * 0.5 - 0.062), 0, z - 0.178, 0.052, 0.338, 0.312, WALNUT)
        for i in range(5 - level):
            x = (i - (4 - level) * 0.5) * 0.26
            color = rng.choice(colors)
            if (level + i) % 4 == 0:
                for n in range(5):
                    box(
                        x,
                        -0.076,
                        z + 0.042 + n * 0.042,
                        0.205,
                        0.22,
                        0.04,
                        rng.choice(colors),
                        yaw=0.13 * sin(n * 4.7),
                    )
            else:
                height = rng.uniform(0.191, 0.263)
                box(x, -0.149, z + 0.024 + height * 0.5, 0.202, 0.062, height, color)
                box(x - 0.086, -0.183, z + 0.023 + height * 0.5, 0.009, 0.003, height * 0.98, IVORY)
                box(
                    x + 0.013,
                    -0.181,
                    z + 0.151,
                    0.14,
                    0.006,
                    0.088,
                    rng.choice(colors),
                    tilt=0.14 * sin(i + level),
                )
                box(x + 0.017, -0.183, z + 0.079, 0.124, 0.004, 0.012, IVORY)
    lamp(-0.772, 0.061, 0.811)
    for i in range(6):
        box(0.732, -0.024, 0.841 + i * 0.038, 0.257, 0.36, 0.038, rng.choice(colors), yaw=i * 0.08)


def cakes():
    box(0, 0.037, 0.303, 1.963, 0.436, 0.606, EBONY)
    box(0, 0.037, 0.628, 2.132, 0.61, 0.056, CERAMIC)
    for j in range(3):
        x = 0.63 * (j - 1)
        height = (0.252, 0.514, 0.331)[j]
        spindle(
            x,
            0,
            0.656,
            [
                (0, 0.163),
                (0.014, 0.153),
                (0.068, 0.035),
                (height - 0.04, 0.033),
                (height, 0.26),
                (height + 0.024, 0.265),
            ],
            BRASS,
        )
        z = height + 0.681
        layers = 2 if j == 1 else 1
        for k in range(layers):
            r = 0.207 - 0.077 * k
            sponge = [(0.0, r), (0.018, r + 0.005), (0.096, r), (0.113, r - 0.011)]
            color = (0x56392A, IVORY, 0xE6AE71)[j]
            spindle(x, 0, z, sponge, color, folds=0.017, n=48)
            spindle(x, 0, z, [(0.049, r + 0.004), (0.063, r + 0.004)], IVORY, n=48)
            spindle(x, 0, z, [(0.106, r), (0.122, r - 0.017)], IVORY, n=48)
            for i in range(16):
                a = TAU * i / 16
                spindle(
                    x + (r - 0.031) * cos(a),
                    (r - 0.031) * sin(a),
                    z + 0.116,
                    [(0, 0.013), (0.023, 0.022), (0.044, 0.009)],
                    0xAB2930 if i % 2 else BURGUNDY,
                    n=9,
                )
            z += 0.123
        box(x, -0.291, 0.703, 0.166, 0.018, 0.092, WALNUT)
    plant(0.907, 0.058, 0.666, 0.67, IVORY)


def booth():
    for x in (-0.644, 0.644):
        box(x, 0.111, 0.192, 0.444, 0.687, 0.384, WALNUT)
        box(x, 0.111, 0.422, 0.491, 0.707, 0.134, 0x763529)
        for i in range(6):
            box(x * 1.288, 0.113 * (i - 2.5) + 0.114, 0.76, 0.108, 0.116, 0.642, 0x80392D)
        box(x * 1.288, 0.111, 1.068, 0.113, 0.714, 0.043, OAK)
    box(0, 0.073, 0.387, 0.137, 0.227, 0.774, STEEL)
    box(0, 0.073, 0.771, 1.037, 0.782, 0.049, OAK)
    lamp(0.012, 0.291, 0.796)
    for x in (-0.269, 0.258):
        spindle(x, -0.028, 0.796, [(0, 0.098), (0.016, 0.152)], IVORY)
        spindle(x, 0.207, 0.796, [(0, 0.051), (0.012, 0.047), (0.103, 0.058)], CERAMIC)
    box(0.022, -0.143, 0.873, 0.109, 0.041, 0.15, BURGUNDY)


def boutique():
    tailor(0.539, 0.34, 0xC79E6A, False)
    for x, h, color in [(-0.493, 0.381, EBONY), (-0.822, 0.752, WALNUT), (-0.206, 0.992, IVORY)]:
        box(x, 0, 0.5 * h, 0.416, 0.476, h, color)
        spindle(x, -0.019, h, [(0, 0.164), (0.173, 0.161), (0.226, 0.139)], BURGUNDY, 0.512)
        tube(
            [
                (x + 0.102 * cos(a * pi / 16), -0.02, h + 0.175 + 0.206 * sin(a * pi / 16))
                for a in range(17)
            ],
            0.013,
            EBONY,
        )
        box(x, -0.105, h + 0.152, 0.044, 0.019, 0.041, BRASS)


def scents():
    colors = (0xB16D2C, 0x803129, EMERALD, CERAMIC, 0x947151, 0x594944)
    box(0, 0.058, 0.376, 1.786, 0.426, 0.752, 0xDED1BC)
    for j in range(3):
        z = 0.777 + 0.24 * j
        box(0, 0, z, 1.81, 0.443, 0.034, BRASS)
        for i in range(11):
            x = (i - 5) * 0.151
            color = colors[(j * 5 + i // 3) % 6]
            h = 0.128 + 0.026 * sin(j * 6 + i // 3)
            spindle(
                x,
                -0.082,
                z + 0.017,
                [(0, 0.047), (0.037, 0.053), (h, 0.051), (h + 0.019, 0.021)],
                color,
                n=8,
            )
            spindle(x, -0.082, z + h + 0.034, [(0, 0.023), (0.038, 0.024)], EBONY, n=12)
            box(x, -0.134, z + 0.089, 0.052, 0.008, 0.044, IVORY)
    plant(-0.428, 0, 1.279, 0.477, EMERALD, True)
    plant(0.493, 0, 1.279, 0.312, IVORY, True)


def conservatory():
    for i in range(4):
        x = -0.732 + 0.5 * i
        box(x, 0.053, 0.617, 0.04, 0.445, 1.234, EMERALD)
    for j in range(2):
        z = 0.507 + 0.698 * j
        box(0, 0.0, z, 2.018, 0.474, 0.062, OAK)
        for i in range(5):
            x = -0.822 + i * 0.418
            plant(x, 0, z + 0.031, 0.392 + 0.219 * rng.random(), rng.choice((SADDLE, IVORY, EMERALD)), True)
    for i in range(3):
        plant(-0.63 + i * 0.51, -0.329, 0, 0.415 + 0.236 * rng.random(), SADDLE, True)


def provisions():
    box(0, 0.055, 0.317, 2.007, 0.482, 0.638, WALNUT)
    for j in range(2):
        z = 0.648 + 0.461 * j
        box(0, 0.055, z, 2.084, 0.531, 0.051, OAK)
        for i in range(3):
            x = (i - 1) * 0.656
            box(x, 0.0, z + 0.103, 0.626, 0.447, 0.181, 0x8C6139)
            for a in (-1, 1):
                box(x + a * 0.282, -0.227, z + 0.112, 0.041, 0.024, 0.19, OAK)
            tint = (0xA54126, 0xD29736, 0x809042, 0x6E3230, 0xBC5A24, 0xEAC54F)[i + 3 * j]
            for k in range(15):
                px = x + (k % 5 - 2) * 0.109 + rng.uniform(-0.015, 0.015)
                py = (k // 5 - 1) * 0.115
                pz = z + rng.uniform(0.199, 0.239)
                spindle(
                    px, py, pz, [(0, 0.021), (0.043, 0.059), (0.084, 0.047), (0.103, 0.022)], tint, n=12
                )
            box(x, -0.228, z + 0.109, 0.139, 0.018, 0.061, IVORY)
    for s in (-1, 1):
        box(s * 0.983, 0.033, 0.895, 0.056, 0.291, 0.492, EBONY)


MODELS = [
    wines,
    books,
    pastry,
    florists,
    cafe,
    bar,
    espresso,
    lounge,
    window,
    rail,
    bags,
    palms,
    service,
    gateway,
    lobby,
    blossoms,
    ramen,
    library,
    cakes,
    booth,
    boutique,
    scents,
    conservatory,
    provisions,
]


def assemble():
    for (color, bevel), (verts, faces) in batches.items():
        shape = bpy.data.meshes.new("Display")
        shape.from_pydata(verts, [], faces)
        if not bevel:
            shape.polygons.foreach_set("use_smooth", [True] * len(faces))
        obj = bpy.data.objects.new("Display", shape)
        bpy.context.scene.collection.objects.link(obj)
        if bevel:
            modifier = obj.modifiers.new("Edge highlights", "BEVEL")
            modifier.width = 0.009
            modifier.segments = 3
            modifier.harden_normals = True
        mat = bpy.data.materials.new("Finish")
        if mat.node_tree is None:
            mat.use_nodes = True
        shader = mat.node_tree.nodes.get("Principled BSDF").inputs
        shader["Base Color"].default_value = tuple(
            ((color >> shift & 255) / 255) ** 2.2 for shift in (16, 8, 0)
        ) + (1.0,)
        metal = color in (BRASS, STEEL)
        shader["Metallic"].default_value = 0.82 if metal else 0.0
        gloss = metal or color in (CERAMIC, EBONY, BURGUNDY, EMERALD)
        shader["Roughness"].default_value = 0.224 if gloss else 0.507
        if color == 0xF1C375:
            shader["Emission Color"].default_value = (1.0, 0.532, 0.181, 1.0)
            shader["Emission Strength"].default_value = 1.16
        shape.materials.append(mat)


def area(at, width, power, tint):
    bpy.ops.object.light_add(type="AREA", location=at)
    light = bpy.context.object
    light.data.size = width
    light.data.energy = power
    light.data.color = tint
    light.rotation_euler = (Vector((0, 0, 0.93)) - light.location).to_track_quat("-Z", "Y").to_euler()


def render(index, model):
    rng.seed(1127 + index)
    batches.clear()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.world = bpy.data.worlds.new("Fill")
    scene.world.color = (0.137, 0.152, 0.163)
    model()
    assemble()
    area((-1.4, -1.53, 3.04), 1.258, 108, (1, 0.87, 0.694))
    area((1.89, -0.7, 2.122), 1.811, 63, (0.768, 0.896, 1))
    area((0.234, 1.38, 2.91), 0.738, 132, (1, 0.814, 0.591))
    # The sample bowls and produce lean toward the viewer to show
    # their contents in a shallow case.
    elevation = 3.85 if model in (ramen, provisions) else 2.59
    bpy.ops.object.camera_add(location=(0, -8, elevation))
    scene.camera = camera = bpy.context.object
    camera.rotation_euler = (Vector((0, 0, 1.166)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 2.5
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 18
    scene.cycles.max_bounces = 3
    scene.cycles.use_denoising = True
    scene.render.resolution_x = scene.render.resolution_y = 768
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_depth = "16"
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = str(DEST / f"{index:02d}.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    DEST.mkdir(parents=True, exist_ok=True)
    names = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    if missing := set(names) - {m.__name__ for m in MODELS}:
        raise ValueError(f"Unknown display {sorted(missing)}")
    for i, fn in enumerate(MODELS):
        if not names or fn.__name__ in names:
            render(i, fn)
