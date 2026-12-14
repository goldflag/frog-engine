#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "scipy>=1.15,<2"]
# ///
"""Bake the branch silhouettes, normals and cavity shading used by tree.vert."""

import argparse
import hashlib
from math import cos, sin, tau
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter

ROOT = Path(__file__).resolve().parents[1]
SIDE = 512
GOLDEN = 2.3999632


class Tree:
    def __init__(self, index):
        self.rng = np.random.default_rng(18907 + 359 * index)
        self._sprays = []
        self.depth = np.full((SIDE, SIDE), -1.0, "f")
        self.material = np.zeros((SIDE, SIDE), "f")

    def branch(self, a, b, radius, tip):
        """Tapered limbs in orthographic projection, Y growing upwards."""
        length = np.linalg.norm((b - a)[:2])
        t = np.linspace(0, 1, 3 + int(1.6 * length * SIDE))
        x, y, z = (a[:, None] + t * (b - a)[:, None]) * SIDE
        w = (radius + (tip - radius) * t) * SIDE
        extent = int(np.ceil(w.max()))
        m = np.arange(-extent, extent + 1)[:, None]
        if abs(b[1] - a[1]) >= abs(b[0] - a[0]):
            x, y = x + m, y + 0 * m
        else:
            x, y = x + 0 * m, y + m
        i, j = x.astype(int), y.astype(int)
        keep = (np.abs(m) <= w + 0.18) & (i >= 0) & (j >= 0) & (i < SIDE) & (j < SIDE)
        beam = np.broadcast_to(z / SIDE, x.shape)
        np.maximum.at(self.depth, (j[keep], i[keep]), beam[keep])

    def buds(self, p, size, count):
        """A terminal branch carries uneven sprays of leaves at several scales."""
        r = self.rng
        size = np.asarray(size)
        a = r.normal(size=(count, 1, 1, 3)) * 0.43
        b = r.normal(size=(count, 12, 1, 3)) * 0.21
        c = r.normal(size=(count, 12, 42, 3)) * 0.092
        pos = p + (a + b + c) * size
        x, y, z = pos.reshape(-1, 3).T
        x = (x * SIDE).astype(int)
        y = (y * SIDE).astype(int)
        value = np.clip(
            0.60 + 1.1 * c[..., 1] + 0.59 * b[..., 1] + 0.33 * a[..., 1], 0.2, 1.0
        )
        mask = (x > 3) & (y > 2) & (x < SIDE - 4) & (y < SIDE - 4)
        x, y, z = x[mask], y[mask], z[mask]
        self._sprays.append((x, y, z, value.ravel()[mask]))

    def limb(self, a, b, w, sag):
        elbow = (
            a + 0.52 * (b - a) + np.array([self.rng.uniform(-0.024, 0.024), sag, 0.0])
        )
        self.branch(a, elbow, w, w * 0.66)
        self.branch(elbow, b, w * 0.66, w * 0.31)

    def broadleaf(self, index):
        r = self.rng
        # Depth of the first crown, arm count, lean and vertical compression.
        bottom, n, lean, profile = [
            (0.25, 18, 0.02, 1.0),
            (0.39, 16, -0.09, 1.0),
            (0.20, 22, 0.01, 1.0),
            (0.53, 14, 0.055, 0.70),
            (0.38, 12, -0.065, 1.0),
            (0.24, 19, 0.05, 0.88),
            (0.30, 20, -0.045, 1.0),
            (0.44, 16, 0.10, 0.90),
        ][index]
        base = np.array([0.5, 0.0, 0.0])
        phase = r.uniform(0, tau)
        for i in range(n):
            t = i / n
            h = 0.19 + t * 0.62
            joint = np.array([0.5 + h * lean + 0.01 * sin(i * 1.5), h, 0.0])
            self.branch(base, joint, 0.016 - 0.011 * t, 0.015 - 0.011 * t)
            base = joint
            angle = GOLDEN * i + phase
            f = (i + 0.5) / n
            spread = (0.25 + 0.095 * r.random()) * (
                1.0 - max(0.0, (f - 0.48) * 1.68) ** 2
            )
            y = bottom + f * (0.87 - bottom) + r.uniform(-0.04, 0.04)
            aim = np.array([cos(angle), 0.0, sin(angle)])
            top = np.array([0.5 + y * lean, y, 0.0]) + aim * spread
            self.limb(joint, top, 0.009 * (1.0 - 0.55 * t), -0.019 + 0.011 * t)
            for j in range(3):
                reach = 0.52 + 0.22 * j
                bud = joint + reach * (top - joint)
                bud[1] += r.uniform(0.008, 0.063)
                bud += np.array([-aim[2], 0.0, aim[0]]) * r.uniform(-0.10, 0.10)
                self.limb(joint + (reach - 0.23) * (top - joint), bud, 0.0038, -0.012)
                width = r.uniform(0.068, 0.101)
                self.buds(bud, [width, 0.077 * profile, width], 9)
        self.buds(np.array([0.5 + lean * 0.89, 0.90, 0.0]), [0.11, 0.056, 0.10], 14)

    def conifer(self, index):
        r = self.rng
        bottom = [0.13, 0.24, 0.10, 0.31][index]
        phase = r.uniform(0, tau)
        root = np.array([0.5, 0.0, 0.0])
        self.branch(root, np.array([0.5, 0.968, 0.0]), 0.023, 0.004)
        for i in range(85):
            t = i / 85
            h = bottom + (0.965 - bottom) * t
            p = np.array([0.5, h, 0.0])
            a = i * GOLDEN + phase
            d = np.array([cos(a), 0.0, sin(a)])
            span = (0.32 + 0.105 * r.random()) * (1.0 - t) ** [0.78, 0.68, 0.92, 0.61][
                index
            ]
            tip = p + span * d
            tip[1] += span * [-0.19, 0.07, -0.1, -0.03][index]
            self.limb(p, tip, 0.006 * (1.0 - t) + 0.001, -0.07 * span)
            for j in range(4):
                f = 0.22 + 0.25 * j
                q = p + (tip - p) * f
                q[1] += r.uniform(-0.03, 0.014)
                width = 0.024 + 0.065 * (1.0 - t)
                self.buds(q, [width, 0.021 + 0.04 * (1.0 - t), width], 3)

    def cluster(self, index):
        r = self.rng
        count = 37 if index == 3 else 28
        for i in range(count):
            angle = GOLDEN * i
            radius = 0.36 * np.sqrt((i + 0.5) / count)
            bud = np.array(
                [
                    0.5 + radius * cos(angle),
                    0.5 + radius * sin(angle),
                    r.uniform(-0.06, 0.06),
                ]
            )
            if index == 2:
                bud[1] += 0.20 * (bud[0] - 0.5)
            self.buds(bud, [0.085, 0.07 if index == 2 else 0.10, 0.115], 14)

    def render(self, index):
        if index < 8:
            self.broadleaf(index)
        elif index < 12:
            self.conifer(index - 8)
        else:
            self.cluster(index - 12)
        x, y, z, color = [np.concatenate(group) for group in zip(*self._sprays)]
        # Two- to four-pixel leaf splats, sorted by depth within each pixel.
        for dx, dy in [(0, 0), (1, 0), (0, 1), (1, 1)]:
            select = slice(None) if not dx or not dy else slice(None, None, 2)
            ix, iy = x[select] + dx, y[select] + dy
            depth = z[select].astype("f")
            np.maximum.at(self.depth, (iy, ix), depth)
            winner = self.depth[iy, ix] == depth
            self.material[iy[winner], ix[winner]] = color[select][winner]
        # Keep the opposite end of the trunk tile clear for bilinear filtering.
        self.depth[-3:, :] = -1.0
        keep = (self.depth > -0.99).astype("f")
        d = self.depth * keep
        nx, ny = np.zeros_like(d), np.zeros_like(d)
        for radius, weight in [(3, 0.28), (13, 0.35), (39, 0.31)]:
            mass = gaussian_filter(keep, radius)
            relief = gaussian_filter(d, radius) / np.maximum(0.0001, mass)
            gy, gx = np.gradient(relief)
            factor = -weight / np.sqrt(gx * gx + gy * gy + 0.000003)
            nx += factor * gx
            ny += factor * gy
            if radius == 13:
                shade = np.clip(0.88 + (d - relief) * 3.4 - 0.12 * mass, 0.45, 1.2)
        wood = self.material == 0
        luminance = np.where(
            wood, 0.07, np.clip(0.15 + self.material * shade, 0.22, 1.0)
        )
        values = np.stack(
            [0.5 + 0.5 * nx, 0.5 + 0.5 * ny, luminance, np.ones_like(d)], 2
        )
        return np.uint8(np.rint(values * keep[:, :, None] * 255.0))


def check_tile(index, tile):
    alpha = tile[:, :, 3]
    coverage = np.mean(alpha > 0)
    if not 0.22 < coverage < 0.62 or np.any((alpha != 0) & (alpha != 255)):
        raise ValueError(f"Bad coverage in tile {index}")
    if np.any(tile[alpha == 0]):
        raise ValueError(f"Unmasked color in tile {index}")
    if index < 12 and not alpha[0, SIDE // 2]:
        raise ValueError(f"No trunk at the base of tile {index}")
    print(f"Tile {index:2}: {coverage:.1%} coverage", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--verify", action="store_true", help="Check an existing atlas without baking"
    )
    args = parser.parse_args()
    file = ROOT / "data/foliage.rgba.bin"
    shape = (SIDE * 4, SIDE * 4, 4)
    result = (
        np.fromfile(file, "u1").reshape(shape) if args.verify else np.empty(shape, "u1")
    )
    for i in range(16):
        col, row = (i % 4) * SIDE, (i // 4) * SIDE
        tile = result[row : row + SIDE, col : col + SIDE]
        if not args.verify:
            tile[:] = Tree(i).render(i)
        check_tile(i, tile)
    if not args.verify:
        file.parent.mkdir(parents=True, exist_ok=True)
        tmp = file.with_suffix(".tmp")
        result.tofile(tmp)
        tmp.replace(file)
    print(f"{file.name} SHA-256 {hashlib.sha256(result).hexdigest()}")


if __name__ == "__main__":
    main()
