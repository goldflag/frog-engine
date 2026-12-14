#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "scipy>=1.15,<2", "Pillow>=11,<14"]
# ///
"""Bake tree and bough silhouettes, shading and close detail for the foliage atlas."""

import argparse
import hashlib
import subprocess
from math import cos, sin, tau
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

ROOT = Path(__file__).resolve().parents[1]
SIDE = 512
GOLDEN = 2.3999632
# Crown base, number of main boughs, bias, width and vertical depth of a tuft.
# Keep the base heights in step with the near boughs in branches.glsl.
BROADLEAF = [
    (0.25, 13, 0.031, 0.35, 1.00),
    (0.39, 10, -0.078, 0.32, 0.89),
    (0.20, 12, 0.017, 0.36, 1.04),
    (0.53, 11, 0.050, 0.37, 0.62),
    (0.38, 11, -0.055, 0.29, 1.12),
    (0.24, 12, 0.068, 0.33, 0.86),
    (0.30, 12, -0.048, 0.345, 0.80),
    (0.44, 11, 0.072, 0.34, 0.75),
]
# Crown base, whorls of branches, taper exponent, vertical drift at the tip.
CONIFER = [
    (0.14, 15, 0.83, -0.12),
    (0.28, 16, 0.56, 0.03),
    (0.11, 16, 0.91, -0.09),
    (0.34, 13, 0.48, -0.05),
]
UP = np.array([0.0, 1.0, 0.0])
ROOT_POINT = np.array([0.5, 0.0, 0.0])


def radial(angle):
    return np.array([cos(angle), 0.0, sin(angle)])


def bark_texture():
    """Pack normal, relative luminance and lichen tint from two CC0 scans."""
    cache = ROOT / ".build" / "materials"
    cache.mkdir(parents=True, exist_ok=True)
    hashes = Path(__file__).with_name("foliage.sha256")
    digests = {
        name: digest
        for digest, name in (line.split() for line in hashes.read_text().splitlines())
    }

    def read(name, channel):
        file = f"{name}_{channel}_1k.jpg"
        source = cache / file
        if not source.is_file():
            url = (
                f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/{name}/{file}"
            )
            tmp = source.with_suffix(".part")
            subprocess.run(
                [
                    "curl",
                    "--fail",
                    "--show-error",
                    "--silent",
                    "--location",
                    "--connect-timeout",
                    "7",
                    "--max-time",
                    "35",
                    "--max-filesize",
                    "4000000",
                    "--user-agent",
                    "FrogEngine/0.5 asset preparation",
                    url,
                    "--output",
                    tmp,
                ],
                check=True,
            )
            if hashlib.sha256(tmp.read_bytes()).hexdigest() != digests[file]:
                raise ValueError(f"Unexpected download {file}")
            tmp.replace(source)
        if hashlib.sha256(source.read_bytes()).hexdigest() != digests[file]:
            raise ValueError(f"Check the cached bark map {source}")
        with Image.open(source) as img:
            if img.size != (1024, 1024):
                raise ValueError(f"Unexpected dimensions for {source}")
            return np.asarray(img.convert("RGB"), dtype="f")[::-1] / 255.0

    def scan(name):
        srgb = read(name, "diff")
        normal = read(name, "nor_gl")
        linear = np.where(srgb < 0.04045, srgb / 12.92, ((srgb + 0.055) / 1.055) ** 2.4)
        lum = linear @ np.array([0.2126, 0.7152, 0.0722])
        hue = srgb[:, :, 0] - srgb[:, :, 1]
        values = np.dstack(
            [normal[:, :, :2], 0.44 * lum / lum.mean(), 0.5 + 3.0 * (hue - hue.mean())]
        )
        # Each 256 by 512 map occupies half a tile. Box-filter linear values,
        # preserving the mean luminance and tangent slope at a distance.
        reduced = values.reshape(SIDE, 2, SIDE // 2, 4, 4).mean((1, 3))
        return np.uint8(np.rint(255 * np.clip(reduced, 0, 1)))

    return np.hstack([scan("bark_brown_02"), scan("pine_bark")])


class Tree:
    def __init__(self, index, side, variant, elevation=0):
        self.side = side
        self.elevation = elevation
        self.rng = np.random.default_rng(18907 + 359 * index + 5419 * variant)
        self._sprays = []
        self.variant = variant
        self.shoot = index in (12, 14)
        self.depth = np.full((self.side, self.side), -1.0, "f")
        self.material = np.zeros_like(self.depth)
        self.bark_normal = np.zeros((3, self.side, self.side), "f")
        self.opacity = np.zeros_like(self.depth)

    def project(self, p):
        """Project the same stems and leaves at each canonical inclination."""
        if not self.elevation:
            return p
        c, s = cos(self.elevation), sin(self.elevation)
        up = p[..., 1] - 0.5
        front = p[..., 2]
        return np.stack([p[..., 0], 0.5 + c * up - s * front, s * up + c * front], -1)

    def branch(self, a, b, radius, tip):
        """Project a tapered limb. Track its rounded face for bark lighting."""
        p, q = self.project(a) * self.side, self.project(b) * self.side
        pad = 1 + radius * self.side
        margin = 2 if self.elevation else 0
        lo = np.floor(np.minimum(p, q) - pad).astype(int).clip(margin, self.side - margin)
        hi = np.ceil(np.maximum(p, q) + pad).astype(int).clip(margin, self.side - margin)
        y, x = np.ogrid[lo[1] : hi[1], lo[0] : hi[0]]
        dx, dy, dz = q - p
        u, v = x + 0.5 - p[0], y + 0.5 - p[1]
        t = np.clip((u * dx + v * dy) / max(1e-6, dx * dx + dy * dy), 0, 1)
        w = np.maximum(0.58, (radius + (tip - radius) * t) * self.side)
        d = ((u - dx * t) ** 2 + (v - dy * t) ** 2) / (w * w)
        face = np.sqrt(np.maximum(0, 1 - d))
        depth = (p[2] + dz * t + face * w) / self.side
        old = self.depth[y, x]
        edge = np.clip(0.50 + w * (1 - np.sqrt(d)), 0, 1)
        self.opacity[y, x] = np.maximum(self.opacity[y, x], edge)
        hit = (edge > 0) & (depth > old)
        self.depth[y, x] = np.where(hit, depth, old)
        normal = np.stack([(u - dx * t) / w, (v - dy * t) / w, face])
        self.bark_normal[:, y, x] = np.where(hit, normal, self.bark_normal[:, y, x])

    def limb(self, a, b, w, sag):
        elbow = (a + b) * 0.5 + sag * UP
        elbow[0] += self.rng.uniform(-0.035, 0.035) * np.linalg.norm(b - a)
        self.branch(a, elbow, w, w * 0.67)
        self.branch(elbow, b, w * 0.67, w * 0.32)
        return elbow

    def buds(self, centers, size, count):
        """Grow leaf packets on short stems with a shared habit and varying tilt."""
        r = self.rng
        centers = np.atleast_2d(centers)
        size = np.broadcast_to(size, centers.shape)[:, None, None, :]
        # Clusters of shoots share attachment and orientation. Keep
        # pockets of sky between them, even inside a sunlit crown.
        anchors = r.normal(size=(len(centers), 7, 1, 3)) * 0.38
        tuft = anchors[:, np.arange(count) % 7] + r.normal(size=(len(centers), count, 1, 3)) * 0.36
        stems = r.normal(size=tuft.shape) * 0.32
        tips = r.random(size=(len(centers), count, 28, 1))
        leaves = r.normal(size=tips.shape[:-1] + (3,)) * 0.107
        pos = centers[:, None, None, :] + size * (tuft + stems * tips + leaves)
        # Leaves on the same short stem catch similar light. Exposed tips
        # are younger and brighter than the shaded inner growth.
        value = (
            0.53
            + 0.16 * tuft[..., 1]
            + 0.13 * tips[..., 0]
            + r.normal(scale=0.14, size=tips.shape[:-1])
            + r.normal(scale=0.116, size=tuft.shape[:-1])
            + r.uniform(-0.072, 0.072, size=(len(centers), 1, 1))
        )
        self._sprays.append((pos.reshape(-1, 3), value.ravel()))

    def broadleaf(self, index):
        r = self.rng
        bottom, n, bias, width, profile = BROADLEAF[index]
        phase = r.uniform(0, tau)
        # Establish a flared foot and a crooked leader. Every fork starts
        # on a real joint, including when the main stem leans to one side.
        heel = ROOT_POINT + UP * 0.102
        base = ROOT_POINT + UP * 0.064
        self.branch(ROOT_POINT, base, 0.037, 0.021)
        self.branch(base, heel, 0.021, 0.016)
        root = heel
        centers, sizes = [], []
        for i in range(n):
            t = i / (n - 1)
            h = 0.60 * bottom + (0.79 - 0.60 * bottom) * t
            joint = ROOT_POINT + UP * h
            joint[0] += 0.008 * sin(i * 1.4 + phase)
            w = 0.016 * (1 - t) ** 0.74 + 0.002
            self.branch(root, joint, w, w * 0.90)
            root = joint
            angle = GOLDEN * i + phase + r.uniform(-0.30, 0.30)
            aim, side = radial(angle), radial(angle + tau * 0.25)
            span = (
                width
                * r.uniform(0.72, 1.09)
                * np.sqrt(1 - max(0, t - 0.37) ** 2 * 2.44)
            )
            y = bottom + t * (0.913 - bottom) + r.uniform(-0.048, 0.035)
            # Pull the lowest tips into the skirt of the crown so they
            # still join the outline when distant mips lose the fine limbs.
            skirt = max(0, 1 - t / 0.28) * (1.5 - 2.2 * bottom)
            span *= 1.0 - 0.14 * skirt
            y += 0.041 * skirt
            if index in (3, 7):
                # Umbrella-like leaders divide higher, then turn outward
                # across a broad, nearly flat sunlit layer.
                y += (1 - t) * 0.046
                span *= 1 - 0.72 * max(0.0, (t - 0.76) / 0.24)
            if index == 3:
                y += 0.028 * sin(5 * angle) - 0.09 * max(0.0, 0.32 - t)
            elif index in (1, 4, 7):
                y += 0.082 * (1.0 - t) * aim[0]
            else:
                span *= 1.0 + 0.12 * sin(3 * angle + phase)
            tip = np.array([0.5 + bias * t, y + bias * aim[0] * 0.55, 0.0]) + aim * span
            fork = joint + (tip - joint) * 0.59 + side * r.uniform(-0.036, 0.036)
            fork[1] += (0.04 if index in (3, 7) else 0) - r.uniform(0, 0.026)
            self.limb(joint, fork, w * 0.59, r.uniform(-0.023, 0.019))
            for j in (-1, 0, 1):
                end = tip + side * j * r.uniform(0.06, 0.13)
                end -= aim * abs(j) * r.uniform(0.025, 0.11)
                end[1] += r.uniform(-0.042, 0.038)
                end[0] = np.clip(end[0], 0.105, 0.895)
                end[1] = min(end[1], 0.91)
                mid = self.limb(fork, end, w * 0.27, -0.017)
                top = (
                    mid + r.uniform(0.031, 0.078) * UP + side * r.uniform(-0.051, 0.051)
                )
                self.branch(mid, top, 0.0021, 0.0009)
                for p in (end, top):
                    scale = r.uniform(0.055, 0.091)
                    centers.append(p)
                    sizes.append((scale, scale * profile, scale))
                if index == 2 and j != 0 and t < 0.71:
                    # Pendulous whips on the outer branches of a willow.
                    drop = min(end[1] - 0.12, r.uniform(0.13, 0.26))
                    tail = end + 0.031 * aim - drop * UP
                    self.limb(end, tail, 0.0019, -0.013)
                    centers.append(0.5 * (end + tail))
                    sizes.append((0.025, 0.74 * drop, 0.03))
        self.buds(centers, sizes, 53)

    def conifer(self, index):
        r = self.rng
        bottom, n, taper, drift = CONIFER[index]
        phase = r.uniform(0, tau)
        foot = ROOT_POINT + 0.094 * UP
        self.branch(ROOT_POINT, foot, 0.027, 0.018)
        self.branch(foot, ROOT_POINT + 0.981 * UP, 0.018, 0.0012)
        # Retain a few bare stubs beneath the first living whorl.
        for i in range(6):
            joint = ROOT_POINT + bottom * (0.42 + 0.085 * i) * UP
            self.limb(
                joint, joint + 0.068 * radial(i * GOLDEN) - 0.011 * UP, 0.004, -0.006
            )
        centers, sizes = [], []
        for i in range(n):
            t = (i + r.uniform(-0.24, 0.24)) / n
            h = bottom + (0.968 - bottom) * t
            count = r.integers(4, 7)
            length = r.uniform(0.36, 0.47) * (1 - t) ** taper
            for j in range(count):
                angle = phase + GOLDEN * i + tau * j / count + r.uniform(-0.22, 0.22)
                aim = radial(angle)
                span = length * r.uniform(0.65, 1.04)
                joint = ROOT_POINT + UP * (h + r.uniform(-0.009, 0.009))
                tip = joint + span * (
                    aim + UP * (drift + 0.19 * t + r.uniform(-0.05, 0.05))
                )
                mid = self.limb(joint, tip, 0.005 * (1 - t) + 0.001, -0.069 * span)
                for k in range(1, 8):
                    # Opposite ranks of twigs along a sagging lateral branch.
                    f = k / 7
                    p = (
                        (mid - joint) * (2 * f) + joint
                        if f < 0.5
                        else mid + (tip - mid) * (2 * f - 1)
                    )
                    scale = 0.015 + (1 - t) * (0.040 - 0.019 * f)
                    centers.append(p)
                    sizes.append((1.12 * scale, 0.43 * scale, 1.12 * scale))
                    if k < 7:
                        direction = radial(angle + (0.98 if k % 2 else -0.98))
                        end = p + scale * (
                            direction * 1.26 - UP * r.uniform(0.04, 0.75)
                        )
                        self.branch(p, end, 0.0018, 0.0007)
                        centers.append(end)
                        sizes.append((0.69 * scale, 0.54 * scale, 0.69 * scale))
        self.buds(centers, sizes, 9)
        self.buds(
            ROOT_POINT + np.arange(0.924, 0.978, 0.007)[:, None] * UP,
            (0.011, 0.011, 0.01),
            12,
        )

    def blade(self, start, end, radius, light, pine):
        """Rasterize one curved blade or bundle of needles anchored on a petiole."""
        p, q = start * self.side, end * self.side
        dx, dy, dz = q - p
        length = max(0.01, (dx * dx + dy * dy) ** 0.5)
        pad = 2.0 + radius * self.side
        lo = np.maximum(np.floor(np.minimum(p, q) - pad).astype(int), 2)
        hi = np.minimum(np.ceil(np.maximum(p, q) + pad).astype(int), self.side - 2)
        y, x = np.ogrid[lo[1] : hi[1], lo[0] : hi[0]]
        u, v = x + 0.5 - p[0], y + 0.5 - p[1]
        t = (u * dx + v * dy) / (length * length)
        half = radius * self.side
        across = ((v * dx - u * dy) / length) / half
        midrib = 4 * t * (1 - t)
        if pine:
            width = 1.0 - 0.71 * t
        else:
            # Elliptic, lobed, lanceolate and palmate blades, with a
            # slight bend off the petiole and an asymmetric toothed edge.
            across += (0.11 + 0.05 * self.variant) * midrib
            u = np.maximum(0, midrib)
            if self.variant == 1:
                width = u ** 0.54 * (0.92 + 0.23 * t + 0.22 * np.cos(7.3 * np.pi * t + 0.32 * across))
            elif self.variant == 3:
                width = u ** 0.64 * (1.21 - 0.67 * t)
                width *= 1.0 + 0.30 * np.cos(4.8 * np.pi * t + 0.14 * across)
            else:
                width = u ** (0.97 if self.variant == 2 else 0.73) * (1.12 - 0.29 * t)
            width *= 1 + 0.057 * np.cos(13 * np.pi * t)
        edge = np.minimum(
            (width - np.abs(across)) * half, length * np.minimum(t, 1 - t)
        )
        cover = np.clip(edge + 0.5, 0, 1)
        depth = (p[2] + dz * t + half * (midrib - 0.39 * np.abs(across))) / self.side
        hit = (cover > 0) & (depth > self.depth[y, x])
        self.opacity[y, x] = np.maximum(self.opacity[y, x], cover)
        self.depth[y, x] = np.where(hit, depth, self.depth[y, x])
        # Curl and dihedral along the midrib give each blade a normal.
        # Store it in the same workspace as the woody cylindrical normals.
        rib = np.maximum(0, 1 - 5 * np.abs(across))
        curl = 0.51 * across + 0.26 * np.sign(across) * (1 - rib)
        pitch = 0.66 * (2 * t - 1.0) - dz / length
        nx = (dx * pitch - dy * curl) / length
        ny = (dy * pitch + dx * curl) / length
        self.bark_normal[0, y, x] = np.where(hit, nx, self.bark_normal[0, y, x])
        self.bark_normal[1, y, x] = np.where(hit, ny, self.bark_normal[1, y, x])
        color = light + 0.074 * t + 0.094 * rib
        if not pine:
            vein = np.cos(10 * np.pi * t - 3.1 * np.abs(across))
            color += 0.048 * np.maximum(0, vein) ** 3 * midrib
        self.material[y, x] = np.where(hit, np.clip(color, 0.14, 0.95), self.material[y, x])

    def spray(self, pine, variant):
        """Build a shoot, opposite laterals and ranks of individual leaves."""
        r = self.rng
        n = [10, 11, 10, 9][variant] if pine else [6, 6, 8, 6][variant]
        phase = r.uniform(0, tau)
        root = ROOT_POINT
        sprigs = []
        for i in range(n):
            t = i / (n - 1)
            sweep = 0.067 * sin(5 * t + phase) + 0.052 * sin(phase) * t
            joint = np.array([0.5 + sweep, 0.096 + 0.735 * t, 0.0])
            w = (0.010 if pine else 0.013) * (1 - 0.86 * t)
            self.branch(root, joint, w, w * 0.86)
            root = joint
            for side in (-1, 1):
                profile = (1.0 - t) ** (0.61 if pine else 0.53)
                span = (0.079 + 0.28 * profile) * (1.12 if variant in (0, 3) else 0.90)
                target = joint + np.array(
                    [side * span, 0.07 + 0.15 * (1 - t), r.uniform(-0.09, 0.09)]
                ) * r.uniform(0.71, 1.11)
                target[:2] = np.clip(target[:2], 0.097, 0.89)
                mid = self.limb(joint, target, w * 0.63, r.uniform(-0.031, 0.019))
                count = 6 if pine else 4
                for j in range(count):
                    f = 2 * (j + 0.44) / count
                    stem = (
                        joint + (mid - joint) * f
                        if f < 1
                        else mid + (target - mid) * (f - 1)
                    )
                    sign = (-1) ** j
                    u = side * r.uniform(0.025, 0.088)
                    v = (0.015 + 0.082 * sign) * r.uniform(0.68, 1.33)
                    tip = stem + np.array([u, v, r.uniform(-0.051, 0.051)])
                    tip[:2] = np.clip(tip[:2], 0.079, 0.921)
                    self.branch(stem, tip, 0.0032, 0.0012)
                    sprigs.append((stem, tip))
        sprigs.append((root, root + 0.082 * UP))
        for stem, tip in sprigs:
            angle = np.arctan2(tip[1] - stem[1], tip[0] - stem[0])
            count = [21, 23, 21, 19][variant] if pine else [7, 7, 8, 7][variant]
            shade = r.uniform(0.34, 0.77) + 0.79 * tip[2] + (0.065 if pine else 0.0)
            for i in range(count):
                t = (i + 1) / count
                at = stem + t * (tip - stem)
                a = angle + (-1) ** i * r.uniform(0.59, 1.35) * (1 - 0.54 * t)
                if pine:
                    length = r.uniform(0.018, 0.052)
                    width = r.uniform(0.0022, 0.0048)
                else:
                    length = r.uniform(0.038, 0.078) * (1.12 if variant == 2 else 1.0)
                    width = length * [0.28, 0.33, 0.142, 0.354][variant] * r.uniform(0.64, 1.09)
                direction = np.array([cos(a), sin(a), r.uniform(-0.41, 0.41)])
                end = at + length * direction
                if not 0.02 < end[0] < 0.98 or not 0.02 < end[1] < 0.98:
                    continue
                self.blade(at, end, width, shade + r.uniform(-0.17, 0.17), pine)

    def overhead(self, variant):
        """Overhead broad crowns have open bays between leaders. Conifers
        show the diminishing radius and deeper shade of their lower whorls."""
        r = self.rng
        center = np.array([0.5, 0.5, 0.0])
        centers, scales = [], []
        if variant < 2:
            for i in range(9):
                a = GOLDEN * i + r.uniform(-0.17, 0.17)
                across = np.array([cos(a), sin(a), 0.0])
                side = np.array([-sin(a), cos(a), 0.0])
                span = r.uniform(0.27, 0.39)
                peak = r.uniform(0.04, 0.14)
                for j in range(10):
                    f = r.uniform(0.31, 1.04)
                    p = center + span * f * across + side * r.uniform(-0.092, 0.092)
                    p[2] = peak + 0.074 * (1 - f)
                    centers.append(p)
                    scales.append((0.069, 0.069, 0.078))
        else:
            for i in range(13):
                t = i / 13
                for j in range(5):
                    a = i * GOLDEN + j * tau / 5 + r.uniform(-0.19, 0.19)
                    direction = np.array([cos(a), sin(a), 0.0])
                    span = (1 - t) ** 0.71 * r.uniform(0.31, 0.45)
                    for k in range(6):
                        p = center + direction * (span * (k + 1) / 6)
                        p[2] = 0.61 * t
                        centers.append(p)
                        width = 0.032 + 0.022 * (1 - t)
                        scales.append((width, width, 0.022))
        self.buds(centers, scales, 18 if variant >= 2 else 42)

    def render(self, index, variant=0):
        if index < 8:
            self.broadleaf(index)
        elif index < 12:
            self.conifer(index - 8)
        elif index == 13:
            return bark_texture()
        elif index < 15:
            self.spray(index == 14, variant)
        else:
            self.overhead(variant)
        if self._sprays:
            self.project_leaves()
        return self.encode()

    def project_leaves(self):
        pos, value = [np.concatenate(group) for group in zip(*self._sprays)]
        pos = self.project(pos)
        x, y = (pos[:, :2] * self.side).astype(int).T
        z = pos[:, 2].astype("f")
        mask = (x > 3) & (y > 2) & (x < self.side - 5) & (y < self.side - 5)
        x, y, z, value = x[mask], y[mask], z[mask], value[mask]
        # One leaf spans a few texels. Offset on one axis or the other
        # to avoid aligned square points along the outer silhouette.
        samples = [(0, 0, 1), (1, 0, 1), (0, 1, 2), (1, -1, 3), (2, 0, 5)]
        if self.elevation:
            samples = [(0, 0, 1), (1, 0, 3), (0, 1, 5)]
        for dx, dy, every in samples:
            ix, iy = x[::every] + dx, y[::every] + dy
            depth = z[::every]
            np.maximum.at(self.depth, (iy, ix), depth)
            winner = self.depth[iy, ix] == depth
            self.material[iy[winner], ix[winner]] = value[::every][winner]
            self.opacity[iy, ix] = 1

    def encode(self):
        """Combine surface relief at twig, bough and crown scales."""
        keep = self.opacity
        d = self.depth * keep
        nx, ny = np.zeros_like(d), np.zeros_like(d)
        for radius, weight in [(2, 0.31), (8, 0.37), (27, 0.30)]:
            sigma = radius * self.side / SIDE
            mass = gaussian_filter(keep, sigma)
            relief = gaussian_filter(d, sigma) / np.maximum(0.0001, mass)
            gy, gx = np.gradient(relief)
            factor = -weight / np.sqrt(gx * gx + gy * gy + 0.000002)
            nx += factor * gx
            ny += factor * gy
            if radius == 8:
                shade = np.clip(0.94 + (d - relief) * 3.8 - 0.16 * mass, 0.33, 1.32)
        # Reserve a disjoint luminance band for wood. Long, narrow noise
        # streaks run up the trunk, under the highlights on the rounded face.
        grain = gaussian_filter(self.rng.normal(size=d.shape), (5, 0.64)) * 0.13
        bark = np.clip(0.027 + 0.070 * self.bark_normal[2] + grain, 0.016, 0.128)
        leaf = np.clip(0.12 + self.material * shade, 0.23, 1.0)
        wood = self.material == 0
        nx = np.where(wood, 0.66 * self.bark_normal[0] + 0.28 * nx, nx).clip(-1, 1)
        ny = np.where(wood, 0.66 * self.bark_normal[1] + 0.28 * ny, ny).clip(-1, 1)
        if self.shoot:
            nx = np.where(wood, nx, 0.42 * self.bark_normal[0] + 0.66 * nx).clip(-1, 1)
            ny = np.where(wood, ny, 0.42 * self.bark_normal[1] + 0.66 * ny).clip(-1, 1)
        luminance = np.where(wood, bark, leaf)
        values = np.stack(
            [0.5 + 0.5 * nx, 0.5 + 0.5 * ny, luminance, np.ones_like(d)], 2
        )
        return np.uint8(np.rint(values * keep[:, :, None] * 255.0))


def check_tile(index, tile, variant):
    alpha = tile[:, :, 3]
    if index == 13:
        for patch in np.hsplit(tile, 2):
            if (
                patch.std(axis=(0, 1)).min() < 6
                or abs(patch[:, :, 2].mean() - 112) > 14
            ):
                raise ValueError("Expected two textured bark scans in tile 13")
        print("Tile 13: diffuse and normal maps for bark", flush=True)
        return
    coverage = np.mean(alpha) / 255
    if not 0.20 < coverage < 0.60:
        raise ValueError(f"Bad coverage in tile {index}")
    if np.any(tile[:, :, :3] > alpha[:, :, None]):
        raise ValueError(f"Unmasked color in tile {index}")
    if np.any(alpha[-1]) or np.any(alpha[:, [0, -1]]):
        raise ValueError(f"Atlas edge bleed in tile {index}")
    if index != 15 and not alpha[0, alpha.shape[1] // 2]:
        raise ValueError(f"No stem at the base of tile {index}")
    name = f"{index}.{variant}" if index in (12, 14, 15) else str(index)
    print(f"Tile {name:>4}: {coverage:.1%} coverage", flush=True)


def oblique(result, verify):
    # The right half of the atlas stores four 256-square projections
    # of each crown, including its own plan view. The point cloud and
    # branch joints are identical to the upright 512-square portrait.
    side = SIDE // 2
    for i in range(12):
        coverage = []
        for k in range(4):
            col = (4 + i % 4) * SIDE + (k % 2) * side
            row = (i // 4) * SIDE + (k // 2) * side
            patch = result[row : row + side, col : col + side]
            if not verify:
                patch[:] = Tree(i, side, 0, (k + 1) * tau / 16).render(i)
            alpha = patch[:, :, 3]
            cover = np.mean(alpha) / 255
            if not 0.125 < cover < 0.75 or np.any(patch[:, :, :3] > alpha[:, :, None]):
                raise ValueError(f"Invalid oblique crown {i}.{k} ({cover:.2%})")
            if np.any(alpha[[0, -1]]) or np.any(alpha[:, [0, -1]]):
                raise ValueError(f"Atlas edge bleed in oblique crown {i}.{k}")
            coverage.append(f"{cover:.1%}")
        print(f"Oblique {i:>2}: " + " ".join(coverage), flush=True)

    # The fourth row is reserved for street-scale broadleaf shoots.
    # They use the same seed and silhouette as their smaller siblings
    # on the left, but retain the veins and serrations at arm's length.
    for k in range(4):
        col = (4 + k) * SIDE
        patch = result[3 * SIDE :, col : col + SIDE]
        if not verify:
            patch[:] = Tree(12, SIDE, k).render(12, k)
        check_tile(12, patch, k)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--verify", action="store_true", help="Check an existing atlas without baking"
    )
    args = parser.parse_args()
    file = ROOT / "data/foliage.rgba.bin"
    shape = (SIDE * 4, SIDE * 8, 4)
    if args.verify and file.stat().st_size == (4 * SIDE) ** 2 * 4:
        shape = (SIDE * 4, SIDE * 4, 4)
    result = np.fromfile(file, "u1").reshape(shape) if args.verify else np.zeros(shape, "u1")
    for i in range(16):
        col, row = (i % 4) * SIDE, (i // 4) * SIDE
        tile = result[row : row + SIDE, col : col + SIDE]
        count = 4 if i in (12, 14, 15) else 1
        side = SIDE // 2 if count == 4 else SIDE
        for k in range(count):
            x, y = (k % 2) * side, (k // 2) * side
            patch = tile[y : y + side, x : x + side]
            if not args.verify:
                patch[:] = Tree(i, side, k).render(i, k)
            check_tile(i, patch, k)
    if result.shape[1] == 8 * SIDE:
        oblique(result, args.verify)
    if not args.verify:
        file.parent.mkdir(parents=True, exist_ok=True)
        tmp = file.with_suffix(".tmp")
        result.tofile(tmp)
        tmp.replace(file)
    print(f"{file.name} SHA-256 {hashlib.sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()
