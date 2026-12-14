#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "scipy>=1.15,<2"]
# ///
"""Reconcile NOAA coastal depths with the Bay mask and estimate Pacific exposure."""

import argparse
import math
import struct
import subprocess
from hashlib import sha256
from pathlib import Path

import numpy as np
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
SOURCE = ROOT / ".build/bathymetry/sf.dods"
OUT = DATA / "bay.coast.bin"
SUBSET = "https://www.ngdc.noaa.gov/thredds/dodsC/regional/san_francisco_13_navd88_2010.nc.dods?Band1%5B3834:1:6400%5D%5B7740:1:10984%5D"
DIGEST = "73fec2742b96857dd48fca8378692f54791bd25ac04cd8fe1d443883521bd197"
SIDE = 2048
DEG = math.pi * 6371000.0 / 180
LAT, LON = 37.793, -122.433
EAST = DEG * math.cos(math.radians(LAT))


def source_grid(offline):
    if not SOURCE.exists() and not offline:
        SOURCE.parent.mkdir(parents=True, exist_ok=True)
        dst = SOURCE.with_suffix(".part")
        subprocess.run(
            ["curl", "-gfsSL", "--max-time", "180", "--retry", "3", SUBSET, "-o", dst],
            check=True,
        )
        if sha256(dst.read_bytes()).hexdigest() != DIGEST:
            raise ValueError(
                "Unexpected coastal grid, check the NOAA survey before replacing the cache"
            )
        dst.replace(SOURCE)
    raw = SOURCE.read_bytes()
    if sha256(raw).hexdigest() != DIGEST:
        raise ValueError("Invalid NOAA OPeNDAP subset")
    # DAP2 arrays carry two big-endian element counts, followed by
    # the grid and both coordinate vectors, increasing south to north.
    binary = raw.split(b"\nData:\n", 1)[1]
    cursor = 0

    def grid(n, format):
        nonlocal cursor
        if struct.unpack_from(">II", binary, cursor) != (n, n):
            raise ValueError("Wrong coastal grid dimensions")
        x = np.frombuffer(binary, format, count=n, offset=cursor + 8)
        cursor += 8 + x.nbytes
        return x

    elevation = grid(2567 * 3245, ">f4").reshape(2567, 3245)
    lat = grid(2567, ">f8")
    lon = grid(3245, ">f8")
    if (
        cursor != len(binary)
        or not np.isfinite(elevation).all()
        or np.min(elevation) < -150
    ):
        raise ValueError("Unexpected elevation or trailing data")
    axis = (np.arange(SIDE) + 0.5 - SIDE / 2) * 12.0
    y = np.interp(LAT - axis / DEG, lat, np.arange(lat.size))
    x = np.interp(LON + axis / EAST, lon, np.arange(lon.size))
    return nd.map_coordinates(elevation, np.meshgrid(y, x, indexing="ij"), order=1)


def exposure(wet):
    # Trace westward to the chart edge, fanning out across the Pacific.
    # A coastal headland can cast a long swell shadow. Use a 24 m working
    # grid and soften the penumbra to avoid sharp lines across the sea.
    coarse = wet.reshape(1024, 2, 1024, 2).mean((1, 3)) >= 0.5
    span = 1024
    energy = np.zeros_like(coarse, dtype=float)
    total = 0.0
    for angle in np.linspace(-69.0, 69.0, 35):
        slope = math.tan(math.radians(angle))
        weight = math.cos(math.radians(angle))
        total += weight
        # Each westward ray is a line of constant row minus slope*x.
        # Project all occupied cells to that line's index. A water texel
        # receives swell only if it precedes the first obstruction.
        z, x = np.nonzero(~coarse)
        start = math.ceil(span * abs(slope)) + 1
        shifts = np.rint(slope * np.arange(span)).astype(int)
        horizon = np.full(2 * start + span, span, dtype=int)
        np.minimum.at(horizon, z + start - shifts[x], x)
        distance = horizon[np.arange(span)[:, None] + start - shifts[None, :]]
        energy += weight * (np.arange(span)[None, :] < distance)
    e = nd.gaussian_filter(energy / total, 1.8)
    e = nd.zoom(e, 2.0, order=1, grid_mode=True, mode="nearest")
    return np.clip(e, 0.0, 1.0)


def bake(offline):
    elevation = source_grid(offline)
    raw = np.fromfile(DATA / "bay.water.bin", "u1").reshape(2 * SIDE, 2 * SIDE)
    water = raw.reshape(SIDE, 2, SIDE, 2).mean((1, 3)) >= 128.0
    wet = nd.distance_transform_edt(water)
    land, nearest = nd.distance_transform_edt(~water, return_indices=True)
    distance = (wet - land - 0.5 * np.where(water, 1.0, -1.0)) * 12.0
    # Round off the blocky 6 m coverage edge for use as a phase field.
    # At a quay retain the chart's local mask for the actual waterline.
    gradual = nd.gaussian_filter(distance, 1.21)
    distance = nd.gaussian_filter(distance, 0.66)
    distance += np.clip(wet / 14.0, 0, 1) * (gradual - distance)
    distance = np.clip(distance, -128, 895.98)
    field = exposure(water)
    field = np.where(water, field, field[tuple(nearest)])
    # Evaluate exposure slightly offshore. A narrow shelter behind
    # a headland should not inherit fully open coast on the landward side.
    field = nd.gaussian_filter(nd.maximum_filter(field, 5), 1.56)
    depth = nd.gaussian_filter(np.maximum(0.0, -elevation), 0.71)
    # Reconcile possible datum/shoreline offsets in the first 60 m.
    proxy = np.minimum(1.48, np.maximum(distance, 0.0) * 0.029)
    depth = np.maximum(proxy, depth * np.clip(distance / 60.0, 0.0, 1.0))
    depth = np.minimum(64.0, depth)
    rgba = np.empty((SIDE, SIDE, 4), dtype="u1")
    fixed = np.rint((distance + 128.0) * 64.0).astype("u2")
    rgba[:, :, 0] = fixed >> 8
    rgba[:, :, 1] = fixed & 255
    rgba[:, :, 2] = np.rint(255.0 * np.sqrt(depth / 64.0)).astype("u1")
    rgba[:, :, 3] = np.rint(255.0 * field).astype("u1")
    return rgba


def verify(layer):
    def at(lat, lon):
        y, x = (
            round((LAT - lat) * DEG / 12 + 1023.5),
            round((lon - LON) * EAST / 12 + 1023.5),
        )
        hi, lo, depth, energy = layer[y, x].astype(float)
        return ((256 * hi + lo) / 64 - 128, 64 * (depth / 255) ** 2, energy / 255)

    if layer.shape != (SIDE, SIDE, 4):
        raise ValueError("Invalid coast texture")
    for name, lat, lon in [
        ("Pacific", 37.764, -122.52),
        ("beach", 37.765, -122.513),
        ("sand", 37.76, -122.5115),
        ("gate", 37.819, -122.478),
        ("bay", 37.82, -122.413),
        ("harbor", 37.796, -122.391),
        ("pond", 37.76996, -122.47677),
    ]:
        d, h, e = at(lat, lon)
        print(
            f"{name}: {d:.1f} m from shore, {h:.2f} m effective depth, Pacific exposure {e:.3f}"
        )
    d, h, e = at(37.764, -122.52)
    if (
        d < 450
        or not 6 < h < 16
        or e < 0.9
        or at(37.796, -122.391)[2] > 0.15
        or at(37.76, -122.5115)[0] >= 0
    ):
        raise ValueError("Coastal control points out of range")
    print("Coast SHA256", sha256(layer.tobytes()).hexdigest())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--offline", action="store_true")
    p.add_argument(
        "--verify",
        action="store_true",
        help="Verify the packed coast without contacting NOAA",
    )
    args = p.parse_args()
    if args.verify:
        return verify(np.fromfile(OUT, "u1").reshape(SIDE, SIDE, 4))
    coast = bake(args.offline)
    verify(coast)
    t = OUT.with_suffix(".tmp")
    coast.tofile(t)
    t.replace(OUT)


if __name__ == "__main__":
    main()
