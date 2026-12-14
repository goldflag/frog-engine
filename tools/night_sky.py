#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "openexr==3.4.4", "pillow>=11,<14", "scipy>=1.14,<2"]
# ///
"""Prepare the lunar surface, unresolved stars and discrete stellar point sources."""

import argparse
import hashlib
import subprocess
import tempfile
from pathlib import Path

import numpy as np
import OpenEXR
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build" / "sky"
OUTPUT = ROOT / "data" / "sky.rgba.bin"
STARS = (
    "a004800/a004851/starmap_2020_4k.exr",
    "69b841cd048c2ef35543eb1c5819b322530e78aa4b0cab97ec1de3ef56a4ddcd",
)
MOON = (
    "a004700/a004720/lroc_color_2k.jpg",
    "f7130a1822681fa7512d7dcfd40db8c10b9ba4f06777910348698260ed7a2170",
)
SIDE = 256
SCALE = 126.0  # two cells of overlap at each edge of a cube face


def source(asset, offline):
    name, checksum = asset
    path = CACHE / Path(name).name
    if not path.is_file():
        if offline:
            raise ValueError(f"Missing cached source {path}")
        CACHE.mkdir(exist_ok=True, parents=True)
        with tempfile.TemporaryDirectory(dir=CACHE) as work:
            temp = Path(work) / path.name
            url = f"https://svs.gsfc.nasa.gov/vis/a000000/{name}"
            subprocess.run(["curl", "-fLsS", "--retry", "2", "--max-time", "180", url, "-o", temp], check=True)
            if hashlib.sha256(temp.read_bytes()).hexdigest() != checksum:
                raise ValueError(f"Unexpected NASA data for {name}")
            temp.replace(path)
    elif hashlib.sha256(path.read_bytes()).hexdigest() != checksum:
        raise ValueError(f"Invalid cached data {path}")
    return path


def point_sources(rgb):
    # Integrate each connected luminous island in the NASA raster,
    # accounting for the different solid angle of each latitude row.
    # A broad local background keeps the Milky Way out of the bright set.
    height, width, _ = rgb.shape
    value = rgb @ np.float32([.2126, .7152, .0722])
    base = ndimage.uniform_filter(np.minimum(value, .16), 21, mode=("nearest", "wrap"))
    labels, n = ndimage.label(value - base > .134, structure=np.ones((3, 3)))
    # Components spanning 12 hours RA meet at the image seam.
    root = np.arange(n + 1)
    for row in np.flatnonzero(labels[:, 0]):
        for i in range(max(row - 1, 0), min(row + 2, height)):
            left, right = labels[row, 0], labels[i, -1]
            if right and root[left] != root[right]:
                root[root == root[right]] = root[left]
    y, x = np.nonzero(labels)
    ids = root[labels[y, x]]
    ra = (.5 - (x + .5) / width) * (2 * np.pi)
    dec = (.5 - (y + .5) / height) * np.pi
    cos = np.cos(dec)
    excess = value[y, x] - base[y, x]
    weights = cos * (excess - .095)
    total = np.bincount(ids, weights)
    take = total > .064

    def weighted(a):
        return np.bincount(ids, weights * a)[take] / total[take]

    unit = np.stack((weighted(cos * np.cos(ra)), weighted(cos * np.sin(ra)), weighted(np.sin(dec))), axis=1)
    color = weighted((rgb[y, x, 2] - rgb[y, x, 0]) / (excess + .1))
    return unit, total[take], color


def place_stars(points, mass, tint, atlas):
    # Gnomonic projection keeps the polling neighbourhood bounded even at
    # the celestial poles. Save the strongest source per cell, brightest
    # last, and duplicate the edge cells to prevent a seam on rotation.
    brightness = np.log1p(6. * mass) / np.log1p(6. * 18.)
    for axis in range(3):
        for row, sign in enumerate((1., -1.)):
            z = sign * points[:, axis]
            xy = points[:, [(axis + 1) % 3, (axis + 2) % 3]]
            at = SIDE * .5 + SCALE * xy / np.maximum(1.e-8, z[:, None])
            valid = (z > 0.) & (at.min(1) >= 0.) & (at.max(1) < SIDE)
            index = np.flatnonzero(valid)
            x, y = at[index].astype(int).T
            order = np.lexsort((-mass[index], x + SIDE * y))
            cells = (x + SIDE * y)[order]
            keep = order[np.r_[True, cells[1:] != cells[:-1]]]
            groups = index[keep]
            samples = np.column_stack((at[groups] % 1., brightness[groups], .5 + .52 * tint[groups]))
            atlas[row * SIDE + y[keep], axis * SIDE + x[keep]] = np.rint(np.clip(samples, 0., 1.) * 255)


def bake(offline):
    rgb = OpenEXR.File(str(source(STARS, offline))).channels()["RGB"].pixels.astype(np.float32)
    if rgb.shape != (2048, 4096, 3) or not np.isfinite(rgb).all():
        raise ValueError("Invalid celestial raster")
    atlas = np.zeros((1024, 1024, 4), dtype=np.uint8)
    # The upper half stores diffuse starlight and lunar reflectance.
    diffuse = np.minimum(rgb, .16).reshape(512, 4, 1024, 4, 3).mean(axis=(1, 3))
    atlas[:512, :, :3] = np.rint(np.sqrt(diffuse) * 600.)
    with Image.open(source(MOON, offline)) as image:
        atlas[:512, :, 3] = np.asarray(image.convert("L").resize((1024, 512), Image.Resampling.LANCZOS))
    points, mass, tint = point_sources(rgb)
    place_stars(points, mass, tint, atlas[512:])
    print(f"Resolved {len(points)} luminous sources from NASA SVS")
    return atlas


def verify(atlas):
    if atlas.shape != (1024, 1024, 4):
        raise ValueError("Expected a 1024-square RGBA8 sky pack")
    if not 154. < atlas[:512, :, 3].mean() < 210. or atlas[:512, :, 3].std() < 15.:
        raise ValueError("Implausible Moon texture")
    count = np.count_nonzero(atlas[512:, :, 2])
    if not 2000 < count < 24000:
        raise ValueError(f"Unexpected star count {count}")
    for star, ra, dec in (("Sirius", 101.287, -16.716), ("Vega", 279.235, 38.784), ("Polaris", 37.95, 89.264)):
        lon, lat = np.deg2rad((ra, dec))
        v = np.array([np.cos(lon)*np.cos(lat), np.sin(lon)*np.cos(lat), np.sin(lat)])
        axis = np.abs(v).argmax()
        i, j = (axis+1)%3, (axis+2)%3
        uv = SIDE*.5 + SCALE * v[[i,j]] / abs(v[axis])
        x, y = uv.astype(int) + [SIDE * axis, 512 + (SIDE if v[axis]<0 else 0)]
        patch = atlas[y-1:y+2, x-1:x+2]
        j, i = np.unravel_index(patch[:,:,2].argmax(),(3,3))
        pos = np.floor(uv) + [i-1,j-1] + patch[j,i,:2]/255.
        if patch[j,i,2] < 118 or np.linalg.norm(pos-uv) > .32:
            raise ValueError(f"Failed to recover {star} near its J2000 position")
    print(f"{count} populated sky cells including seams. Sirius, Vega and Polaris verified.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if args.verify:
        verify(np.fromfile(OUTPUT, dtype=np.uint8).reshape((1024, 1024, 4)))
        return
    atlas = bake(args.offline)
    verify(atlas)
    OUTPUT.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as work:
        path = Path(work) / OUTPUT.name
        atlas.tofile(path)
        path.replace(OUTPUT)
    print(f"Wrote {OUTPUT}")


if __name__ == "__main__":
    main()
