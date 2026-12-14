#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "pillow>=11,<14"]
# ///
"""Prepare the two north-up Swiss Alps rasters. See alps.md for provenance and use."""

import argparse
import math
import shutil
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build" / "alps"
OUTPUT = ROOT / "data"
N = 4096
EXTENT = 128_000.0
EARTH = 6_371_000.0
LAT, LON = 46.55, 8.0
LAT_HALF = math.degrees(EXTENT / 2 / EARTH)
LON_HALF = LAT_HALF / math.cos(math.radians(LAT))
WEST, EAST = LON - LON_HALF, LON + LON_HALF
NORTH, SOUTH = LAT + LAT_HALF, LAT - LAT_HALF
ZOOM = 13
TILE = 256
WORLD = TILE * 2**ZOOM
EOX = "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless_3857/default/g"


def fetch(url, path, size, seed=None, offline=False):
    """Only publish cache entries after a successful decode and size check."""
    path.parent.mkdir(parents=True, exist_ok=True)
    for candidate in [path, seed]:
        if candidate is None or not candidate.is_file():
            continue
        try:
            with Image.open(candidate) as image:
                if image.size != size:
                    continue
                image.load()
        except OSError:
            continue
        if candidate != path:
            shutil.copyfile(candidate, path)
        return path

    if offline:
        raise RuntimeError(f"Missing or damaged cache file in offline mode: {path}")
    for attempt in range(4):
        try:
            raw = subprocess.check_output(
                [
                    "curl",
                    "--fail",
                    "--silent",
                    "--show-error",
                    "--location",
                    "--connect-timeout",
                    "10",
                    "--max-time",
                    "180" if size[0] > TILE else "15",
                    "--user-agent",
                    "FrogEngineAlps/1.0",
                    url,
                ]
            )
            with Image.open(BytesIO(raw)) as image:
                if image.size != size:
                    raise OSError(f"expected {size}, received {image.size}")
                image.load()
            with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as temp:
                temp.write(raw)
            Path(temp.name).replace(path)
            return path
        except (ValueError, OSError, EOFError, subprocess.CalledProcessError) as error:
            if attempt == 3:
                raise RuntimeError(f"Could not obtain {url}: {error}") from error
            time.sleep(2**attempt)


def mercator_y(latitude):
    return (0.5 - math.asinh(math.tan(math.radians(latitude))) / (2 * math.pi)) * WORLD


def imagery_tiles(seed=None, offline=False):
    # Keep a margin for the Lanczos reconstruction filter.
    left, right = ((0.5 + lon / 360) * WORLD for lon in (WEST, EAST))
    top, bottom = mercator_y(NORTH), mercator_y(SOUTH)
    xs = range(math.floor((left - 8) / TILE), math.ceil((right + 8) / TILE))
    ys = range(math.floor((top - 8) / TILE), math.ceil((bottom + 8) / TILE))

    def acquire(pair):
        x, y = pair
        name = Path(f"{ZOOM}/{x}/{y}.jpg")
        local = seed / name if seed else None
        path = fetch(
            f"{EOX}/{ZOOM}/{y}/{x}.jpg",
            CACHE / "eox2016" / name,
            (TILE, TILE),
            local,
            offline,
        )
        return x, y, path

    total = len(xs) * len(ys)
    print(f"Reading {total} EOxCloudless 2016 tiles", flush=True)
    with ThreadPoolExecutor(max_workers=2) as pool:
        jobs = pool.map(acquire, ((x, y) for y in ys for x in xs))
        tiles = []
        for i, tile in enumerate(jobs, 1):
            tiles.append(tile)
            if i % 200 == 0 or i == total:
                print(f"  {i}/{total}", flush=True)
    return xs, ys, tiles


def elevation(offline):
    """Copernicus global DEM posts are points. Logical pixel edges sit half a post out."""
    scale = 3600
    west, north = math.floor(WEST), math.ceil(NORTH)
    columns, rows = math.ceil(EAST) - west, north - math.floor(SOUTH)
    grid = Image.new("F", (columns * scale, rows * scale))
    for row in range(rows):
        for col in range(columns):
            lon, lat = west + col, north - row - 1
            name = f"Copernicus_DSM_COG_10_N{lat:02}_00_E{lon:03}_00_DEM"
            url = f"https://copernicus-dem-30m.s3.amazonaws.com/{name}/{name}.tif"
            path = fetch(
                url,
                CACHE / "copernicus" / f"{name}.tif",
                (scale, scale),
                offline=offline,
            )
            with Image.open(path) as tile:
                if tile.mode != "F" or tile.tag_v2[33922][3:5] != (lon, lat + 1):
                    raise ValueError(f"Unexpected GeoTIFF grid for {name}")
                grid.paste(tile, (col * scale, row * scale))
    box = (
        (WEST - west) * scale + 0.5,
        (north - NORTH) * scale + 0.5,
        (EAST - west) * scale + 0.5,
        (north - SOUTH) * scale + 0.5,
    )
    h = np.asarray(grid.resize((N, N), Image.Resampling.BICUBIC, box=box))
    if not np.all(np.isfinite(h)) or h.min() <= 0 or not 4200 < h.max() < 4700:
        raise ValueError(f"Unexpected DEM range {h.min()} to {h.max()} m")
    return np.rint(h).astype("<u2")


def imagery(seed, offline):
    """Resample the whole mosaic together to preserve filtering across tile borders."""
    xs, ys, tiles = imagery_tiles(seed, offline)
    grid = Image.new("RGB", (len(xs) * TILE, len(ys) * TILE))
    for x, y, path in tiles:
        with Image.open(path) as tile:
            grid.paste(tile, ((x - xs.start) * TILE, (y - ys.start) * TILE))
    left, right = ((0.5 + lon / 360) * WORLD - xs.start * TILE for lon in (WEST, EAST))

    def edge(row):
        lat = NORTH - (NORTH - SOUTH) * row / N
        return mercator_y(lat) - ys.start * TILE

    result = Image.new("RGB", (N, N))
    # Web Mercator spacing changes with latitude. At 32 rows the piecewise
    # linear approximation to the exact projection errs by <0.002 source px.
    for y in range(0, N, 32):
        box = (left, edge(y), right, edge(y + 32))
        strip = grid.resize((N, 32), Image.Resampling.LANCZOS, box=box)
        result.paste(strip, (0, y))
    return np.asarray(result.convert("RGBA"))


def write(name, grid):
    OUTPUT.mkdir(exist_ok=True)
    path = OUTPUT / f"alps.{name}.bin"
    with tempfile.NamedTemporaryFile(dir=OUTPUT, suffix=".tmp", delete=False) as temp:
        grid.tofile(temp)
    Path(temp.name).replace(path)
    print(
        f"{path.name}  {path.stat().st_size} bytes  {sha256(grid).hexdigest()}",
        flush=True,
    )


def verify():
    """Check independent landmarks, orientation and colour without touching the cache."""

    def read(name, dtype, shape):
        path = OUTPUT / f"alps.{name}.bin"
        if path.stat().st_size != np.prod(shape) * np.dtype(dtype).itemsize:
            raise ValueError(f"Incorrect byte count: {path}")
        return np.memmap(path, dtype=dtype, mode="r", shape=shape)

    heights = read("h16", "<u2", (N, N))
    colour = read("rgba", np.uint8, (N, N, 4))
    if not np.all(colour[..., 3] == 255) or not 4200 < heights.max() < 4700:
        raise ValueError("Unexpected alpha or elevation range")
    for name, x, z, low, high in [
        ("Lake Thun", -21412, -15567, 554, 562),
        ("Lake Brienz", -3059, -19126, 562, 570),
        ("Eiger", 405, -3058, 3840, 4020),
        ("Jungfrau", -2868, 1457, 3970, 4180),
        ("Konkordiaplatz", 3824, 5560, 2625, 2745),
    ]:
        i, j = (math.floor(N * (v / EXTENT + 0.5)) for v in (x, z))
        h = heights[j, i]
        r, g, b = map(int, colour[j, i, :3])
        if not low <= h <= high or (name.startswith("Lake") and not r < g < b):
            raise ValueError(f"{name} mismatch at ({x}, {z}): {h} m, RGB {r} {g} {b}")
        print(f"  {name}  {h} m  RGB {r} {g} {b}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--seed",
        type=Path,
        help="Optional read-only EOxCloudless 2016 cache with z/x/y.jpg",
    )
    parser.add_argument(
        "--offline", action="store_true", help="Reject any network access"
    )
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Only check existing rasters and landmarks",
    )
    args = parser.parse_args()
    if args.verify:
        verify()
        return
    print("Preparing Copernicus GLO-30 elevation", flush=True)
    write("h16", elevation(args.offline))
    write("rgba", imagery(args.seed, args.offline))
    verify()


if __name__ == "__main__":
    main()
