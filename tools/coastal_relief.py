#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "rasterio>=1.4,<2", "pillow>=11,<14", "scipy>=1.15,<2"]
# ///
"""Reproject a NOAA topographic and bathymetric survey onto the streaming grid."""

import argparse
import hashlib
import math
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

import coastal_reflectance as surface
import numpy as np
import rasterio
import starter
from rasterio.transform import from_bounds
from rasterio.warp import Resampling, reproject, transform_bounds

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "data" / "coastal-relief.bin"
URL = (
    "https://chs.coast.noaa.gov/htdata/raster2/elevation/"
    "NCEI_ninth_Topobathy_Hawaii_9428/tiles/ncei19_n22x25_w159x75_2021v1.tif"
)
CACHE = ROOT / ".build" / "kauai" / "kauai.tif"
CHECKSUM = "1c73d38004fa26eeba80b0a9e1bdd317b097eb007cebe53bcf76f39149e0bcec"
HEAD = struct.Struct("<4sIII")
ENTRY = struct.Struct("<IIIIII")
# 2048 is the waterline. Preserve the land and coast in the same
# sixth-metre increments as TilePixels. Clamp only the deep ocean.
ZERO = 2048
SIDE = 256
PIXELS = SIDE * SIDE
WORLD = 6378137 * math.tau


def matches(p):
    if not p.is_file():
        return False
    with p.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest() == CHECKSUM


def source(offline):
    if matches(CACHE):
        return CACHE
    if offline:
        raise ValueError(f"Missing or invalid NOAA survey {CACHE}")
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=CACHE.parent) as d:
        tmp = Path(d) / CACHE.name
        subprocess.run(
            [
                "curl",
                "-fLsS",
                "--max-time",
                "720",
                "--retry",
                "2",
                "--max-filesize",
                "200000000",
                "--output",
                str(tmp),
                URL,
            ],
            check=True,
        )
        if not matches(tmp):
            raise ValueError("NOAA source revision differs from the pinned survey")
        tmp.replace(CACHE)
    return CACHE


def web(lat, lon):
    x, y = starter.xy(lat, lon, 0)
    return WORLD * (x - 0.5), WORLD * (0.5 - y)


def observation_pixels(planes):
    # The summer tile shader expands the standard lowland photograph into
    # diffuse albedo (.54*x + .35*sqrt(x) + black). Invert that curve once
    # here so both survey and unsurveyed ground use the same shading path.
    alpha = np.clip(planes[3], 0, 1.0)
    albedo = planes[:3] / np.maximum(0.0001, alpha)
    black = np.array([0.008, 0.012, 0.004], dtype="f4")[:, None, None]
    power = np.maximum(0.001, albedo * 1.27 - black)
    linear = ((np.sqrt(0.35**2 + 4 * 0.54 * power) - 0.35) / (2 * 0.54)) ** 2
    encoded = np.where(
        linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055
    )
    return np.rint(
        255 * np.clip(np.concatenate((encoded, alpha[None, :, :])), 0.0, 1.0)
    ).astype("u1")


def grid(
    src,
    z,
    mosaic,
    *,
    crs="EPSG:4326",
    image_crs=surface.CRS,
    image_transform=surface.TRANSFORM,
    shallow=False,
):
    # Use the raster's horizontal WGS84 CRS, keeping heights relative to
    # the survey's local mean sea level without a vertical datum conversion.
    west, south, east, north = transform_bounds(crs, "EPSG:4326", *src.bounds)
    x0, y0 = map(math.floor, starter.xy(north, west, z))
    x1, y1 = map(math.ceil, starter.xy(south, east, z))
    span = WORLD / (1 << z)
    cell = span / SIDE
    origin = (x0 * span - WORLD / 2, WORLD / 2 - y0 * span)
    dest = np.empty(((y1 - y0) * SIDE, (x1 - x0) * SIDE), dtype="f4")
    transform = from_bounds(
        origin[0],
        WORLD / 2 - y1 * span,
        x1 * span - WORLD / 2,
        origin[1],
        dest.shape[1],
        dest.shape[0],
    )
    reproject(
        source=rasterio.band(src, 1),
        destination=dest,
        src_crs=crs,
        src_transform=src.transform,
        dst_crs="EPSG:3857",
        dst_transform=transform,
        src_nodata=src.nodata,
        dst_nodata=-9999.0,
        resampling=Resampling.bilinear,
        num_threads=4,
        warp_mem_limit=150,
    )
    optical = surface.project(mosaic, transform, dest.shape, image_crs, image_transform)
    left, bottom = web(south, west)
    right, top = web(north, east)
    # Feather over a kilometre before the source stops. All pages, even
    # those arriving at different times, agree on shared edge weights.
    for y in range(y1 - y0):
        v = origin[1] - (y * SIDE + np.arange(SIDE) + 0.5) * cell
        for x in range(x1 - x0):
            u = origin[0] + (x * SIDE + np.arange(SIDE) + 0.5) * cell
            edge = np.minimum(
                np.minimum(v - bottom, top - v)[:, None],
                np.minimum(u - left, right - u),
            )
            weight = np.clip(edge / 1200.0, 0.0, 1.0)
            weight = weight * weight * (3.0 - 2.0 * weight)
            if z == 10:
                weight *= 0.63
            block = dest[y * SIDE : y * SIDE + SIDE, x * SIDE : x * SIDE + SIDE]
            weight[block <= -9000.0] = 0.0
            if weight.max() < 0.003:
                continue
            level = 6 * block
            if shallow:
                # FCB3. More precision where a visible sandy bed would
                # otherwise show 16.7 cm contours. Land retains its scale.
                level = np.where(block >= 0, level,
                                 np.maximum(block * 128, -1024 + (block + 8) * 16))
            raw = np.rint(np.clip(ZERO + level, 1, 65535)).astype("<u2")
            raw[weight == 0.0] = ZERO
            # Separate the two byte planes of the horizontal differences
            # from coverage. Flat offshore tiles compress into a few bytes.
            delta = np.diff(raw, axis=1, prepend=np.zeros((SIDE, 1), "<u2"))
            planes = np.stack((delta & 255, delta >> 8, np.rint(weight * 255))).astype(
                "u1"
            )
            rgb = observation_pixels(
                optical[:, y * SIDE : y * SIDE + SIDE, x * SIDE : x * SIDE + SIDE]
            )
            rgb[:3, rgb[3] == 0] = 0
            yield (z, x0 + x, y0 + y), zlib.compress(np.concatenate((planes, rgb)), 5)


def bake(path, offline):
    pages = []
    with rasterio.open(source(offline)) as src:
        if src.shape != (8112, 8112) or abs(src.bounds.top - 22.25) > 0.001:
            raise ValueError("Invalid NOAA chart footprint")
        mosaic = surface.mosaic(src, offline)
        for z in range(10, 16):
            pages.extend(grid(src, z, mosaic))
            print(f"Level {z} complete, {len(pages)} cumulative pages", flush=True)
    write_pages(path, pages)


def write_pages(path, pages, *, shallow=False):
    offset = HEAD.size + ENTRY.size * len(pages)
    directory = bytearray()
    for key, data in pages:
        directory += ENTRY.pack(*key, offset, len(data), zlib.crc32(data))
        offset += len(data)
    with path.open("wb") as out:
        out.write(HEAD.pack(b"FCB3" if shallow else b"FCB2", len(pages), offset, zlib.crc32(directory)))
        out.write(directory)
        for _, data in pages:
            out.write(data)


def verify(path):
    # Depth range and expected RGBA. Deep water must leave colour
    # entirely to the renderer, even beside cliffs or under cloud gaps.
    probes = {
        (22.1753278, -159.6628722): (-25.0, -12.0, (0, 0, 0, 0)),
        (22.2178817, -159.5869267): (100.0, 150.0, (72, 78, 48, 255)),
        (22.20, -159.72): (-140.0, -91.0, (0, 0, 0, 0)),
        (22.12, -159.598): (1100.0, 1175.0, (20, 39, 14, 255)),
        (22.17, -159.66): (145.0, 170.0, (95, 69, 50, 255)),
    }
    verify_pages(path, probes)


def verify_pages(path, probes, *, shallow=False):
    keys = set()
    hits = 0
    with path.open("rb") as f:
        magic, count, end, crc = HEAD.unpack(f.read(HEAD.size))
        if magic != (b"FCB3" if shallow else b"FCB2") or not 0 < count <= 4096 or end != path.stat().st_size:
            raise ValueError("Invalid survey header")
        directory = f.read(ENTRY.size * count)
        if len(directory) != ENTRY.size * count or crc != zlib.crc32(directory):
            raise ValueError("Invalid survey index")
        for z, x, y, offset, length, crc in ENTRY.iter_unpack(directory):
            if (
                not 10 <= z <= 15
                or not (0 <= x < 1 << z and 0 <= y < 1 << z)
                or (z, x, y) in keys
            ):
                raise ValueError(f"Invalid survey key {(z, x, y)}")
            keys.add((z, x, y))
            if offset != f.tell() or not 0 < length <= 8 * PIXELS:
                raise ValueError("Invalid page offset")
            data = f.read(length)
            if len(data) != length or zlib.crc32(data) != crc:
                raise ValueError(f"Damaged survey page {(z, x, y)}")
            planes = np.frombuffer(zlib.decompress(data), "u1").reshape(7, SIDE, SIDE)
            if z != 15:
                continue
            for (lat, lon), (low, high, rgba) in probes.items():
                u, v = starter.xy(lat, lon, z)
                if (int(u), int(v)) != (x, y):
                    continue
                delta = planes[0].astype("u2") + 256 * planes[1].astype("u2")
                actual = delta.cumsum(axis=1, dtype="u2").astype("i4")
                a, b = int((v - y) * SIDE), int((u - x) * SIDE)
                code = int(actual[a, b]) - ZERO
                level = code / 6
                if shallow and code < 0:
                    level = min(code / 128, -8 + (code + 1024) / 16)
                if not low < level < high or planes[2, a, b] != 255:
                    raise ValueError(
                        f"Failed shoreline probe {lat},{lon} at {level:.1f}m"
                    )
                observed = planes[3:, a, b].astype("i4")
                if np.any(np.abs(observed - rgba) > [9, 9, 9, 0]):
                    raise ValueError(f"Failed surface probe {lat},{lon} at {observed}")
                hits += 1
        if (
            hits != len(probes)
            or f.read(1)
            or {z for z, _, _ in keys} != set(range(10, 16))
        ):
            raise ValueError("Incomplete survey")
    print(
        f"Verified {count} survey pages and {hits} height and reflectance probes, {end / 2**20:.2f} MiB"
    )


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--offline", action="store_true")
    cli.add_argument("--verify", action="store_true")
    args = cli.parse_args()
    if args.verify:
        verify(PACK)
        return
    PACK.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=PACK.parent) as work:
        tmp = Path(work) / PACK.name
        bake(tmp, args.offline)
        verify(tmp)
        tmp.replace(PACK)


if __name__ == "__main__":
    main()
